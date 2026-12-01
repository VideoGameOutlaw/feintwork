#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "nf/lp.hpp"
#include "nf/matrix.hpp"

namespace fw {

size_t NormalForm::cells() const {
  size_t c = 1;
  for (int s : sizes) c *= size_t(s);
  return c;
}
size_t NormalForm::index(const std::vector<int>& p) const {
  size_t k = 0;
  for (size_t i = 0; i < sizes.size(); ++i) k = k * size_t(sizes[i]) + size_t(p[i]);
  return k;
}
std::vector<int> NormalForm::profile(size_t cell) const {
  std::vector<int> p(sizes.size());
  for (size_t i = sizes.size(); i-- > 0;) {
    p[i] = int(cell % size_t(sizes[i]));
    cell /= size_t(sizes[i]);
  }
  return p;
}
NormalForm to_normal(const Bimatrix& g) {
  NormalForm f;
  f.sizes = {int(g.m()), int(g.n())};
  f.pay.assign(2, RVec(g.m() * g.n()));
  for (size_t i = 0; i < g.m(); ++i)
    for (size_t j = 0; j < g.n(); ++j) {
      f.pay[0][i * g.n() + j] = g.a[i][j];
      f.pay[1][i * g.n() + j] = g.b[i][j];
    }
  return f;
}
RVec welfare(const NormalForm& g) {
  RVec w(g.cells());
  for (const auto& p : g.pay)
    for (size_t c = 0; c < w.size(); ++c) w[c] += p[c];
  return w;
}

namespace {
// gain[cell] of each deviation: CE has one per (player, told, played),
// CCE one per (player, played).
std::vector<RVec> deviations(const NormalForm& g, bool coarse) {
  std::vector<RVec> rows;
  for (size_t p = 0; p < g.sizes.size(); ++p)
    for (int from = 0; from < (coarse ? 1 : g.sizes[p]); ++from)
      for (int to = 0; to < g.sizes[p]; ++to) {
        if (!coarse && to == from) continue;
        RVec r(g.cells());
        for (size_t c = 0; c < r.size(); ++c) {
          auto prof = g.profile(c);
          if (!coarse && prof[p] != from) continue;
          prof[p] = to;
          r[c] = g.pay[p][g.index(prof)] - g.pay[p][c];
        }
        rows.push_back(std::move(r));
      }
  return rows;
}
}  // namespace

Correlated correlated_equilibrium(const NormalForm& g, const RVec& objective, bool coarse) {
  Lp lp(g.cells());
  lp.c = objective;
  auto& one = lp.row(Rel::Eq, Rat(1));
  for (auto& v : one) v = Rat(1);
  for (auto& r : deviations(g, coarse)) lp.row(Rel::Le, Rat(0)) = r;
  auto res = solve_lp(lp);
  if (res.status != LpResult::Optimal) throw std::logic_error("correlated equilibrium program failed");
  return {res.x, res.value};
}
bool is_correlated(const NormalForm& g, const RVec& dist, bool coarse) {
  Rat sum;
  for (const auto& v : dist) {
    if (v.sign() < 0) return false;
    sum += v;
  }
  if (sum != Rat(1)) return false;
  for (const auto& r : deviations(g, coarse)) {
    Rat v;
    for (size_t c = 0; c < r.size(); ++c) v += r[c] * dist[c];
    if (v.sign() > 0) return false;
  }
  return true;
}
std::vector<std::vector<int>> pure_nash(const NormalForm& g) {
  std::vector<std::vector<int>> out;
  for (size_t c = 0; c < g.cells(); ++c) {
    auto prof = g.profile(c);
    bool ok = true;
    for (size_t p = 0; p < g.sizes.size() && ok; ++p) {
      auto q = prof;
      for (q[p] = 0; q[p] < g.sizes[p] && ok; ++q[p]) ok = g.pay[p][g.index(q)] <= g.pay[p][c];
    }
    if (ok) out.push_back(prof);
  }
  return out;
}
std::optional<RVec> exact_potential(const NormalForm& g) {
  // Build the candidate by changing one coordinate at a time from cell 0, then
  // test it against every unilateral deviation.
  RVec phi(g.cells());
  for (size_t c = 1; c < g.cells(); ++c) {
    auto prof = g.profile(c);
    size_t p = 0;
    while (prof[p] == 0) ++p;
    auto q = prof;
    q[p] = 0;
    phi[c] = phi[g.index(q)] + g.pay[p][c] - g.pay[p][g.index(q)];
  }
  for (size_t c = 0; c < g.cells(); ++c) {
    auto prof = g.profile(c);
    for (size_t p = 0; p < g.sizes.size(); ++p) {
      auto q = prof;
      for (q[p] = 0; q[p] < g.sizes[p]; ++q[p]) {
        size_t d = g.index(q);
        if (phi[d] - phi[c] != g.pay[p][d] - g.pay[p][c]) return std::nullopt;
      }
    }
  }
  return phi;
}
Stackelberg stackelberg(const Bimatrix& g) {
  Stackelberg best;
  for (size_t j = 0; j < g.n(); ++j) {
    Lp lp(g.m());
    auto& one = lp.row(Rel::Eq, Rat(1));
    for (auto& v : one) v = Rat(1);
    for (size_t i = 0; i < g.m(); ++i) lp.c[i] = g.a[i][j];
    for (size_t k = 0; k < g.n(); ++k) {
      if (k == j) continue;
      auto& r = lp.row(Rel::Ge, Rat(0));
      for (size_t i = 0; i < g.m(); ++i) r[i] = g.b[i][j] - g.b[i][k];
    }
    auto res = solve_lp(lp);
    if (res.status != LpResult::Optimal) continue;
    if (best.reply < 0 || res.value > best.leader) {
      best.commitment = res.x;
      best.reply = int(j);
      best.leader = res.value;
      best.follower = Rat(0);
      for (size_t i = 0; i < g.m(); ++i) best.follower += res.x[i] * g.b[i][j];
    }
  }
  return best;
}

// --- logit quantal response -------------------------------------------------
// Unknowns: log-probabilities u (rows) and v (columns) plus lambda. Equations:
// u_i - u_0 = lambda (Ay_i - Ay_0), sum exp(u) = 1, and likewise for columns.
namespace {
using V = std::vector<double>;
bool solve_dense(std::vector<V> a, V b, V& x) {
  size_t n = b.size();
  for (size_t k = 0; k < n; ++k) {
    size_t p = k;
    for (size_t i = k + 1; i < n; ++i)
      if (std::fabs(a[i][k]) > std::fabs(a[p][k])) p = i;
    if (std::fabs(a[p][k]) < 1e-300) return false;
    std::swap(a[p], a[k]);
    std::swap(b[p], b[k]);
    for (size_t i = k + 1; i < n; ++i) {
      double f = a[i][k] / a[k][k];
      if (f == 0) continue;
      for (size_t j = k; j < n; ++j) a[i][j] -= f * a[k][j];
      b[i] -= f * b[k];
    }
  }
  x.assign(n, 0);
  for (size_t k = n; k-- > 0;) {
    double v = b[k];
    for (size_t j = k + 1; j < n; ++j) v -= a[k][j] * x[j];
    x[k] = v / a[k][k];
  }
  return true;
}
struct Qre {
  std::vector<V> a, bt;
  size_t m, n;
  void eval(const V& z, V& f, std::vector<V>* jac) const {
    size_t d = m + n;
    double lam = z[d];
    V x(m), y(n), ay(m, 0), bx(n, 0);
    for (size_t i = 0; i < m; ++i) x[i] = std::exp(z[i]);
    for (size_t j = 0; j < n; ++j) y[j] = std::exp(z[m + j]);
    for (size_t i = 0; i < m; ++i)
      for (size_t j = 0; j < n; ++j) {
        ay[i] += a[i][j] * y[j];
        bx[j] += bt[j][i] * x[i];
      }
    f.assign(d, 0);
    if (jac) jac->assign(d, V(d + 1, 0));
    f[0] = -1;
    for (size_t i = 0; i < m; ++i) {
      f[0] += x[i];
      if (jac) (*jac)[0][i] = x[i];
      if (i == 0) continue;
      f[i] = z[i] - z[0] - lam * (ay[i] - ay[0]);
      if (!jac) continue;
      (*jac)[i][i] = 1;
      (*jac)[i][0] = -1;
      for (size_t j = 0; j < n; ++j) (*jac)[i][m + j] = -lam * (a[i][j] - a[0][j]) * y[j];
      (*jac)[i][d] = -(ay[i] - ay[0]);
    }
    f[m] = -1;
    for (size_t j = 0; j < n; ++j) {
      f[m] += y[j];
      if (jac) (*jac)[m][m + j] = y[j];
      if (j == 0) continue;
      f[m + j] = z[m + j] - z[m] - lam * (bx[j] - bx[0]);
      if (!jac) continue;
      (*jac)[m + j][m + j] = 1;
      (*jac)[m + j][m] = -1;
      for (size_t i = 0; i < m; ++i) (*jac)[m + j][i] = -lam * (bt[j][i] - bt[0][i]) * x[i];
      (*jac)[m + j][d] = -(bx[j] - bx[0]);
    }
  }
};
}  // namespace

std::vector<QrePoint> logit_branch(const Bimatrix& g, double lambda_max, int max_steps) {
  Qre q;
  q.m = g.m();
  q.n = g.n();
  q.a.assign(q.m, V(q.n));
  q.bt.assign(q.n, V(q.m));
  for (size_t i = 0; i < q.m; ++i)
    for (size_t j = 0; j < q.n; ++j) {
      q.a[i][j] = g.a[i][j].to_double();
      q.bt[j][i] = g.b[i][j].to_double();
    }
  size_t d = q.m + q.n;
  V z(d + 1, 0), tan(d + 1, 0), f;
  for (size_t i = 0; i < q.m; ++i) z[i] = -std::log(double(q.m));
  for (size_t j = 0; j < q.n; ++j) z[q.m + j] = -std::log(double(q.n));
  tan[d] = 1;
  std::vector<QrePoint> out;
  auto record = [&] {
    V r;
    q.eval(z, r, nullptr);
    double res = 0;
    for (double v : r) res = std::max(res, std::fabs(v));
    QrePoint p{z[d], {}, {}, res};
    for (size_t i = 0; i < q.m; ++i) p.x.push_back(std::exp(z[i]));
    for (size_t j = 0; j < q.n; ++j) p.y.push_back(std::exp(z[q.m + j]));
    out.push_back(std::move(p));
  };
  record();
  double h = 0.05;
  std::vector<V> jac;
  for (int step = 0; step < max_steps && z[d] < lambda_max; ++step) {
    // Tangent: J t = 0 with t . previous = 1.
    q.eval(z, f, &jac);
    std::vector<V> sys = jac;
    sys.push_back(tan);
    V rhs(d + 1, 0), t;
    rhs[d] = 1;
    if (!solve_dense(sys, rhs, t)) break;
    double norm = 0;
    for (double v : t) norm += v * v;
    norm = std::sqrt(norm);
    for (auto& v : t) v /= norm;
    bool ok = false;
    V w;
    while (!ok && h > 1e-9) {
      w = z;
      for (size_t k = 0; k <= d; ++k) w[k] += h * t[k];
      for (int it = 0; it < 12; ++it) {
        q.eval(w, f, &jac);
        sys = jac;
        sys.push_back(t);
        V neg(d + 1, 0), dx;
        for (size_t k = 0; k < d; ++k) neg[k] = -f[k];
        double pos = 0;
        for (size_t k = 0; k <= d; ++k) pos += t[k] * (w[k] - z[k]);
        neg[d] = h - pos;
        if (!solve_dense(sys, neg, dx)) break;
        double mx = 0;
        for (size_t k = 0; k <= d; ++k) {
          w[k] += dx[k];
          mx = std::max(mx, std::fabs(dx[k]));
        }
        if (!std::isfinite(mx) || mx > 10) break;
        if (mx < 1e-11 * (1 + std::fabs(w[d]))) {
          ok = true;
          break;
        }
      }
      if (!ok) h *= 0.5;
    }
    if (!ok) break;
    z = w;
    tan = t;
    h = std::min(h * 1.3, 0.5 + 0.05 * z[d]);
    record();
  }
  return out;
}

}  // namespace fw
