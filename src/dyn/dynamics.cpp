#include "dyn/dynamics.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>

#include "efg/solvers.hpp"

namespace fw {

using V = std::vector<double>;

Orbit replicator(const Bimatrix& g, V x, V y, double dt, int steps, int every) {
  size_t m = g.m(), n = g.n();
  std::vector<V> a(m, V(n)), b(m, V(n));
  for (size_t i = 0; i < m; ++i)
    for (size_t j = 0; j < n; ++j) {
      a[i][j] = g.a[i][j].to_double();
      b[i][j] = g.b[i][j].to_double();
    }
  auto deriv = [&](const V& p, const V& q, V& dp, V& dq) {
    V f(m, 0), h(n, 0);
    double af = 0, ah = 0;
    for (size_t i = 0; i < m; ++i)
      for (size_t j = 0; j < n; ++j) {
        f[i] += a[i][j] * q[j];
        h[j] += b[i][j] * p[i];
      }
    for (size_t i = 0; i < m; ++i) af += p[i] * f[i];
    for (size_t j = 0; j < n; ++j) ah += q[j] * h[j];
    dp.resize(m);
    dq.resize(n);
    for (size_t i = 0; i < m; ++i) dp[i] = p[i] * (f[i] - af);
    for (size_t j = 0; j < n; ++j) dq[j] = q[j] * (h[j] - ah);
  };
  auto step = [](const V& p, const V& d, double h) {
    V r = p;
    for (size_t i = 0; i < r.size(); ++i) r[i] += h * d[i];
    return r;
  };
  Orbit o;
  for (int t = 0; t <= steps; ++t) {
    if (t % every == 0) {
      o.x.push_back(x);
      o.y.push_back(y);
    }
    V k1, l1, k2, l2, k3, l3, k4, l4;
    deriv(x, y, k1, l1);
    deriv(step(x, k1, dt / 2), step(y, l1, dt / 2), k2, l2);
    deriv(step(x, k2, dt / 2), step(y, l2, dt / 2), k3, l3);
    deriv(step(x, k3, dt), step(y, l3, dt), k4, l4);
    for (size_t i = 0; i < m; ++i) x[i] += dt / 6 * (k1[i] + 2 * k2[i] + 2 * k3[i] + k4[i]);
    for (size_t j = 0; j < n; ++j) y[j] += dt / 6 * (l1[j] + 2 * l2[j] + 2 * l3[j] + l4[j]);
  }
  return o;
}

ResponseGraph best_response_graph(const NormalForm& g) {
  size_t n = g.cells();
  ResponseGraph r;
  r.edges.resize(n);
  for (size_t c = 0; c < n; ++c) {
    auto prof = g.profile(c);
    for (size_t p = 0; p < g.sizes.size(); ++p) {
      auto q = prof;
      Rat best = g.pay[p][c];
      for (q[p] = 0; q[p] < g.sizes[p]; ++q[p]) best = std::max(best, g.pay[p][g.index(q)]);
      if (best == g.pay[p][c]) continue;
      for (q[p] = 0; q[p] < g.sizes[p]; ++q[p])
        if (g.pay[p][g.index(q)] == best) r.edges[c].push_back(int(g.index(q)));
    }
  }
  // Tarjan's algorithm; components are completed sinks-first.
  std::vector<int> idx(n, -1), low(n, 0), comp(n, -1), st;
  int counter = 0, comps = 0;
  std::function<void(int)> visit = [&](int v) {
    idx[size_t(v)] = low[size_t(v)] = counter++;
    st.push_back(v);
    for (int w : r.edges[size_t(v)]) {
      if (idx[size_t(w)] < 0) {
        visit(w);
        low[size_t(v)] = std::min(low[size_t(v)], low[size_t(w)]);
      } else if (comp[size_t(w)] < 0) {
        low[size_t(v)] = std::min(low[size_t(v)], idx[size_t(w)]);
      }
    }
    if (low[size_t(v)] != idx[size_t(v)]) return;
    std::vector<int> members;
    int w;
    do {
      w = st.back();
      st.pop_back();
      comp[size_t(w)] = comps;
      members.push_back(w);
    } while (w != v);
    ++comps;
    for (int u : members)
      for (int e : r.edges[size_t(u)])
        if (comp[size_t(e)] != comp[size_t(u)]) return;
    std::sort(members.begin(), members.end());
    r.sinks.push_back(std::move(members));
  };
  for (size_t v = 0; v < n; ++v)
    if (idx[v] < 0) visit(int(v));
  return r;
}

std::vector<double> alpha_rank(const NormalForm& g, double alpha, int m) {
  size_t n = g.cells();
  if (n > 400) throw std::runtime_error("alpha-rank is limited to 400 profiles");
  double moves = 0;
  for (int s : g.sizes) moves += s - 1;
  if (moves == 0) return {1};
  std::vector<V> c(n, V(n, 0));
  for (size_t i = 0; i < n; ++i) {
    auto prof = g.profile(i);
    double out = 0;
    for (size_t p = 0; p < g.sizes.size(); ++p) {
      auto q = prof;
      for (q[p] = 0; q[p] < g.sizes[p]; ++q[p]) {
        if (q[p] == prof[p]) continue;
        size_t j = g.index(q);
        double d = alpha * (g.pay[p][j] - g.pay[p][i]).to_double();
        // Fixation probability of a mutant strategy in the limit of rare
        // mutations; stable for both signs of d.
        double rho;
        if (std::fabs(d) < 1e-12) rho = 1.0 / m;
        else if (d > 0) rho = -std::expm1(-d) / -std::expm1(-m * d);
        else rho = m * -d > 700 ? 0.0 : std::expm1(-d) / std::expm1(-m * d);
        c[i][j] = rho / moves;
        out += c[i][j];
      }
    }
    c[i][i] = 1 - out;
  }
  // Stationary distribution by the subtraction-free GTH elimination, accurate
  // even when some transition probabilities are tiny.
  std::vector<V> a = c;
  for (auto& row : a)
    for (auto& x : row) x = std::max(x, 0.0);
  const double floor = 1e-300;
  V pi(n, 0);
  for (size_t k = n - 1; k > 0; --k) {
    double s = 0;
    for (size_t j = 0; j < k; ++j) s += a[k][j] = std::max(a[k][j], floor);
    for (size_t i = 0; i < k; ++i) a[i][k] /= s;
    for (size_t i = 0; i < k; ++i)
      for (size_t j = 0; j < k; ++j) a[i][j] += a[i][k] * a[k][j];
  }
  pi[0] = 1;
  double tot = 1;
  for (size_t k = 1; k < n; ++k) {
    for (size_t i = 0; i < k; ++i) pi[k] += pi[i] * a[i][k];
    tot += pi[k];
    if (tot > 1e250) {
      for (size_t i = 0; i <= k; ++i) pi[i] /= tot;
      tot = 1;
    }
  }
  for (auto& x : pi) x /= tot;
  return pi;
}

RegretRun regret_matching(const NormalForm& g, RegretRule rule, int rounds) {
  size_t np = g.sizes.size(), cells = g.cells();
  std::vector<V> pay(np, V(cells));
  double range = 0;
  for (size_t p = 0; p < np; ++p) {
    double lo = 1e300, hi = -1e300;
    for (size_t c = 0; c < cells; ++c) {
      pay[p][c] = g.pay[p][c].to_double();
      lo = std::min(lo, pay[p][c]);
      hi = std::max(hi, pay[p][c]);
    }
    range = std::max(range, hi - lo);
  }
  std::vector<std::vector<int>> prof(cells);
  for (size_t c = 0; c < cells; ++c) prof[c] = g.profile(c);
  std::vector<V> reg(np), mix(np);
  std::vector<V> internal(np);
  size_t kmax = 1;
  for (size_t p = 0; p < np; ++p) {
    size_t k = size_t(g.sizes[p]);
    kmax = std::max(kmax, k);
    reg[p].assign(k, 0);
    mix[p].assign(k, 1.0 / double(k));
    internal[p].assign(k * k, 0);
  }
  RegretRun r;
  r.joint.assign(cells, 0);
  double eta = std::sqrt(8 * std::log(double(kmax)) / rounds) / std::max(range, 1e-12);
  for (int t = 0; t < rounds; ++t) {
    std::vector<V> u(np);
    for (size_t p = 0; p < np; ++p) u[p].assign(reg[p].size(), 0);
    for (size_t c = 0; c < cells; ++c) {
      double w = 1;
      for (size_t p = 0; p < np; ++p) w *= mix[p][size_t(prof[c][p])];
      r.joint[c] += w;
      for (size_t p = 0; p < np; ++p) {
        double o = 1;
        for (size_t q = 0; q < np; ++q)
          if (q != p) o *= mix[q][size_t(prof[c][q])];
        u[p][size_t(prof[c][p])] += o * pay[p][c];
      }
    }
    for (size_t p = 0; p < np; ++p) {
      size_t k = reg[p].size();
      double ev = 0;
      for (size_t a = 0; a < k; ++a) ev += mix[p][a] * u[p][a];
      for (size_t a = 0; a < k; ++a) {
        reg[p][a] += u[p][a] - ev;
        for (size_t b = 0; b < k; ++b) internal[p][a * k + b] += mix[p][a] * (u[p][b] - u[p][a]);
      }
      V next(k, 0);
      if (rule == RegretRule::Hedge) {
        double mx = *std::max_element(reg[p].begin(), reg[p].end()), s = 0;
        for (size_t a = 0; a < k; ++a) s += next[a] = std::exp(eta * (reg[p][a] - mx));
        for (auto& x : next) x /= s;
      } else if (rule == RegretRule::External) {
        double s = 0;
        for (size_t a = 0; a < k; ++a) s += next[a] = std::max(0.0, reg[p][a]);
        for (auto& x : next) x = s > 0 ? x / s : 1.0 / double(k);
      } else {
        // Stationary distribution of the positive internal-regret flow.
        double big = 1e-12;
        for (size_t a = 0; a < k; ++a) {
          double s = 0;
          for (size_t b = 0; b < k; ++b) s += std::max(0.0, internal[p][a * k + b]);
          big = std::max(big, s);
        }
        next = mix[p];
        for (int it = 0; it < 60; ++it) {
          V z = next;
          for (size_t a = 0; a < k; ++a)
            for (size_t b = 0; b < k; ++b) {
              if (a == b) continue;
              double f = next[a] * std::max(0.0, internal[p][a * k + b]) / (2 * big);
              z[a] -= f;
              z[b] += f;
            }
          next = z;
        }
      }
      mix[p] = next;
    }
  }
  for (auto& x : r.joint) x /= rounds;
  for (size_t p = 0; p < np; ++p) {
    for (double x : reg[p]) r.max_external_regret = std::max(r.max_external_regret, x / rounds);
    for (double x : internal[p]) r.max_internal_regret = std::max(r.max_internal_regret, x / rounds);
  }
  if (rule == RegretRule::External) r.bound = range * std::sqrt(double(kmax) / rounds);
  if (rule == RegretRule::Hedge) r.bound = range * std::sqrt(std::log(double(kmax)) / (2.0 * rounds));
  return r;
}

Profile fictitious_play(const Bimatrix& g, int rounds) {
  size_t m = g.m(), n = g.n();
  RVec cx(m), cy(n), fx(m), fy(n);
  size_t i = 0, j = 0;
  for (int t = 0; t < rounds; ++t) {
    cx[i] += Rat(1);
    cy[j] += Rat(1);
    for (size_t k = 0; k < m; ++k) fx[k] += g.a[k][j];
    for (size_t k = 0; k < n; ++k) fy[k] += g.b[i][k];
    i = size_t(std::max_element(fx.begin(), fx.end()) - fx.begin());
    j = size_t(std::max_element(fy.begin(), fy.end()) - fy.begin());
  }
  for (auto& v : cx) v /= Rat(rounds);
  for (auto& v : cy) v /= Rat(rounds);
  return {cx, cy};
}

Psro psro(const Game& g, int max_steps) {
  if (!g.zero_sum()) throw std::runtime_error("this method needs a two-player zero-sum game");
  auto parent = infoset_parent_seq(g);
  std::vector<int> owner(static_cast<size_t>(g.strategy_size));
  for (size_t i = 0; i < g.infos.size(); ++i)
    for (int a = 0; a < g.infos[i].size(); ++a) owner[size_t(g.infos[i].offset + a)] = int(i);
  std::vector<std::vector<int>> pool[2];
  for (auto& p : pool) p.push_back(std::vector<int>(g.infos.size(), 0));
  auto pure = [&](const std::vector<int>& c0, const std::vector<int>& c1) {
    RVec s(static_cast<size_t>(g.strategy_size));
    for (size_t i = 0; i < g.infos.size(); ++i) {
      const auto& c = g.infos[i].player == 0 ? c0 : c1;
      s[size_t(g.infos[i].offset + std::max(0, c[i]))] = Rat(1);
    }
    return s;
  };
  // Mixture of pure strategies as a behavioural strategy (Kuhn's theorem).
  auto behaviour = [&](const RVec& w, int p, RVec& out) {
    for (size_t i = 0; i < g.infos.size(); ++i) {
      if (g.infos[i].player != p) continue;
      const auto& is = g.infos[i];
      RVec acc(static_cast<size_t>(is.size()));
      Rat tot;
      for (size_t k = 0; k < w.size(); ++k) {
        if (w[k].is_zero()) continue;
        bool reach = true;
        for (int s = parent[i]; s >= 0 && reach; s = parent[size_t(owner[size_t(s)])]) {
          size_t o = size_t(owner[size_t(s)]);
          reach = g.infos[o].offset + std::max(0, pool[p][k][o]) == s;
        }
        if (!reach) continue;
        acc[size_t(std::max(0, pool[p][k][i]))] += w[k];
        tot += w[k];
      }
      for (int a = 0; a < is.size(); ++a)
        out[size_t(is.offset + a)] = tot.is_zero() ? Rat(a == 0 ? 1 : 0) : acc[size_t(a)] / tot;
    }
  };
  Psro r;
  RMat meta{{expected_values_exact(g, pure(pool[0][0], pool[1][0]))[0]}};
  for (int step = 0; step < max_steps; ++step) {
    auto z = solve_zero_sum(meta);
    RVec s(static_cast<size_t>(g.strategy_size));
    behaviour(z.x, 0, s);
    behaviour(z.y, 1, s);
    Strategy d(s.size());
    for (size_t k = 0; k < s.size(); ++k) d[k] = s[k].to_double();
    r.strategy = d;
    Rat v0 = best_response_value_exact(g, s, 0), v1 = best_response_value_exact(g, s, 1);
    r.steps.push_back({pool[0].size(), pool[1].size(), z.value, (v0 + v1).to_double()});
    if ((v0 + v1).is_zero()) {
      r.converged = true;
      return r;
    }
    auto b0 = best_response(g, d, 0), b1 = best_response(g, d, 1);
    // A response already in the pool cannot improve the matrix.
    auto add = [&](int p, const std::vector<int>& c) {
      for (const auto& o : pool[p])
        if (o == c) return;
      pool[p].push_back(c);
    };
    size_t r0 = pool[0].size(), c0 = pool[1].size();
    add(0, b0.choice);
    add(1, b1.choice);
    if (pool[0].size() == r0 && pool[1].size() == c0) return r;
    meta.resize(pool[0].size());
    for (size_t i = 0; i < pool[0].size(); ++i)
      for (size_t j = meta[i].size(); j < pool[1].size(); ++j)
        meta[i].push_back(expected_values_exact(g, pure(pool[0][i], pool[1][j]))[0]);
  }
  return r;
}

}  // namespace fw
