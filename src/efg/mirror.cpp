// Mirror prox on treeplexes with the dilated entropy distance.
#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "efg/solvers.hpp"

namespace fw {
namespace {

using V = std::vector<double>;

struct Tree {                      // one player's treeplex
  std::vector<int> first, size;    // per infoset, in top-down order
  std::vector<int> parent;         // parent sequence
  std::vector<double> weight;      // dilation weight per infoset
  size_t seqs = 1;
};

struct Saddle {
  Tree t[2];
  struct E {
    int s0, s1;
    double w;
  };
  std::vector<E> e;
};

Saddle build(const Game& g, const SequenceForm& f, std::vector<int> order[2]) {
  Saddle s;
  for (int p = 0; p < 2; ++p) {
    // Top-down order: an infoset follows the infoset of its parent sequence.
    std::vector<int> depth(g.infos.size(), -1);
    auto dep = [&](auto&& self, int i) -> int {
      int& d = depth[size_t(i)];
      if (d < 0) {
        int ps = f.parent_seq[size_t(i)];
        d = ps == 0 ? 0 : 1 + self(self, f.seqs[p][size_t(ps)].info);
      }
      return d;
    };
    order[p] = f.infos[p];
    for (int i : order[p]) dep(dep, i);
    std::stable_sort(order[p].begin(), order[p].end(), [&](int a, int b) { return depth[size_t(a)] < depth[size_t(b)]; });
    Tree& t = s.t[p];
    t.seqs = f.seqs[p].size();
    for (int i : order[p]) {
      t.first.push_back(f.first_seq[size_t(i)]);
      t.size.push_back(g.infos[size_t(i)].size());
      t.parent.push_back(f.parent_seq[size_t(i)]);
    }
    // Weight 1 + 2 * (heaviest continuation) keeps the dilated entropy
    // strongly convex (Kroer et al.).
    t.weight.assign(order[p].size(), 1);
    std::vector<double> below(t.seqs, 0);
    for (size_t k = order[p].size(); k-- > 0;) {
      double m = 0;
      for (int a = 0; a < t.size[k]; ++a) m = std::max(m, below[size_t(t.first[k] + a)]);
      t.weight[k] = 1 + 2 * m;
      below[size_t(t.parent[k])] += t.weight[k];
    }
  }
  for (const auto& x : f.entries) s.e.push_back({x.s0, x.s1, x.w.to_double()});
  return s;
}

V uniform(const Tree& t) {
  V x(t.seqs, 0);
  x[0] = 1;
  for (size_t k = 0; k < t.first.size(); ++k)
    for (int a = 0; a < t.size[k]; ++a) x[size_t(t.first[k] + a)] = x[size_t(t.parent[k])] / t.size[k];
  return x;
}
// argmin over the treeplex of <grad, x> + D(x, z).
V prox(const Tree& t, const V& z, V grad) {
  V x(t.seqs, 0), local(t.seqs, 0);
  for (size_t k = t.first.size(); k-- > 0;) {
    double w = t.weight[k], zp = 0, lo = 1e300;
    size_t f = size_t(t.first[k]);
    for (int a = 0; a < t.size[k]; ++a) {
      zp += z[f + size_t(a)];
      lo = std::min(lo, grad[f + size_t(a)]);
    }
    double tot = 0;
    for (int a = 0; a < t.size[k]; ++a) {
      double b = zp > 0 ? z[f + size_t(a)] / zp : 1.0 / t.size[k];
      tot += local[f + size_t(a)] = b * std::exp(-(grad[f + size_t(a)] - lo) / w);
    }
    for (int a = 0; a < t.size[k]; ++a) local[f + size_t(a)] /= tot;
    grad[size_t(t.parent[k])] += lo - w * std::log(tot);
  }
  x[0] = 1;
  for (size_t k = 0; k < t.first.size(); ++k)
    for (int a = 0; a < t.size[k]; ++a) {
      size_t s = size_t(t.first[k] + a);
      x[s] = std::max(1e-300, x[size_t(t.parent[k])] * local[s]);
    }
  return x;
}
double bregman(const Tree& t, const V& x, const V& z) {
  double d = 0;
  for (size_t k = 0; k < t.first.size(); ++k) {
    double xp = x[size_t(t.parent[k])], zp = z[size_t(t.parent[k])];
    for (int a = 0; a < t.size[k]; ++a) {
      double u = x[size_t(t.first[k] + a)], v = z[size_t(t.first[k] + a)];
      if (u > 0 && xp > 0) d += t.weight[k] * u * std::log((u / xp) / (v / zp));
    }
  }
  return d;
}
double max_bregman_uniform(const Tree& t) {  // maximum over x of D(x, uniform)
  V best(t.seqs, 0);
  for (size_t k = t.first.size(); k-- > 0;) {
    double m = 0;
    for (int a = 0; a < t.size[k]; ++a) m = std::max(m, best[size_t(t.first[k] + a)]);
    best[size_t(t.parent[k])] += t.weight[k] * std::log(double(t.size[k])) + m;
  }
  return best[0];
}
double dotp(const V& a, const V& b, const V& c) {  // <a, b - c>
  double s = 0;
  for (size_t i = 0; i < a.size(); ++i) s += a[i] * (b[i] - c[i]);
  return s;
}

}  // namespace

MirrorResult mirror_prox(const Game& g, int iterations) {
  if (!g.zero_sum()) throw std::runtime_error("mirror prox needs a two-player zero-sum game");
  SequenceForm f = sequence_form(g);
  std::vector<int> order[2];
  Saddle s = build(g, f, order);
  V x = uniform(s.t[0]), y = uniform(s.t[1]), ax(x.size(), 0), ay(y.size(), 0);
  auto field = [&](const V& u, const V& v, V& gx, V& gy) {  // player 0 maximises u'Av
    gx.assign(u.size(), 0);
    gy.assign(v.size(), 0);
    for (const auto& e : s.e) {
      gx[size_t(e.s0)] -= e.w * v[size_t(e.s1)];
      gy[size_t(e.s1)] += e.w * u[size_t(e.s0)];
    }
  };
  auto scale = [](V v, double k) {
    for (auto& q : v) q *= k;
    return v;
  };
  double eta = 1, total = 0, slack = 0;
  MirrorResult r;
  for (int it = 0; it < iterations; ++it) {
    V gx, gy, hx, hy, wx, wy, nx, ny;
    field(x, y, gx, gy);
    while (true) {
      wx = prox(s.t[0], x, scale(gx, eta));
      wy = prox(s.t[1], y, scale(gy, eta));
      field(wx, wy, hx, hy);
      nx = prox(s.t[0], x, scale(hx, eta));
      ny = prox(s.t[1], y, scale(hy, eta));
      // The step is valid when this error term is not positive; the regret
      // telescopes and the gap is at most (max distance) / (sum of steps).
      V dx(hx.size()), dy(hy.size());
      for (size_t i = 0; i < dx.size(); ++i) dx[i] = hx[i] - gx[i];
      for (size_t i = 0; i < dy.size(); ++i) dy[i] = hy[i] - gy[i];
      double err = eta * (dotp(dx, wx, nx) + dotp(dy, wy, ny)) - bregman(s.t[0], wx, x) - bregman(s.t[0], nx, wx) -
                   bregman(s.t[1], wy, y) - bregman(s.t[1], ny, wy);
      if (err <= 1e-13 || eta < 1e-9) {
        slack += std::max(0.0, err);
        break;
      }
      eta *= 0.7;
    }
    for (size_t i = 0; i < ax.size(); ++i) ax[i] += eta * wx[i];
    for (size_t i = 0; i < ay.size(); ++i) ay[i] += eta * wy[i];
    total += eta;
    x = std::move(nx);
    y = std::move(ny);
    eta *= 1.1;
  }
  r.iterations = iterations;
  r.bound = (max_bregman_uniform(s.t[0]) + max_bregman_uniform(s.t[1]) + slack) / total;
  r.strategy = uniform_strategy(g);
  for (int p = 0; p < 2; ++p) {
    const V& a = p ? ay : ax;
    for (int i : order[p]) {
      const auto& is = g.infos[size_t(i)];
      double t = 0;
      for (int k = 0; k < is.size(); ++k) t += a[size_t(f.first_seq[size_t(i)] + k)];
      for (int k = 0; k < is.size() && t > 0; ++k) r.strategy[size_t(is.offset + k)] = a[size_t(f.first_seq[size_t(i)] + k)] / t;
    }
  }
  r.gap = nash_conv(g, r.strategy);
  return r;
}

}  // namespace fw
