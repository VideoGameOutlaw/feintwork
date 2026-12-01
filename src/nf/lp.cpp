#include "nf/lp.hpp"

#include <algorithm>

namespace fw {
namespace {

using IVec = std::vector<Int>;

// Every row is kept as integers with an arbitrary positive scale: an equation
// may be multiplied freely, so no denominators (and few gcds) are needed. The
// basic column of a row holds a positive integer instead of one.
struct Tableau {
  std::vector<IVec> t;  // the last column is the right side
  IVec z;               // reduced costs times zden; last entry = -objective * zden
  Int zden = Int(1);
  std::vector<int> basis;
  size_t cols;
  long pivots = 0;

  // Divides a row (and its scale, if given) by the gcd of its entries.
  static void shrink(IVec& row, Int* scale) {
    Int g = scale ? scale->abs() : Int(0);
    for (const auto& v : row) {
      if (g.is_one()) return;
      if (!v.is_zero()) g = Int::gcd(g, v);
    }
    if (g.is_zero() || g.is_one()) return;
    for (auto& v : row)
      if (!v.is_zero()) v = v / g;
    if (scale) *scale = *scale / g;
  }
  static IVec scaled(const RVec& row, Int& scale) {
    scale = Int(1);
    for (const auto& v : row) scale = scale * (v.den() / Int::gcd(scale, v.den()));
    IVec out;
    out.reserve(row.size());
    for (const auto& v : row) out.push_back(v.num() * (scale / v.den()));
    return out;
  }
  // Clears column c of `row` with pivot row `pr`, scaling by positive factors.
  static void clear(IVec& row, const IVec& pr, size_t c, const std::vector<size_t>& nz, Int* scale) {
    if (row[c].is_zero()) return;
    Int g = Int::gcd(pr[c], row[c]);
    Int up = pr[c] / g, f = row[c] / g;
    if (!up.is_one())
      for (auto& v : row)
        if (!v.is_zero()) v = v * up;
    for (size_t j : nz) row[j] = row[j] - f * pr[j];
    if (scale) *scale = *scale * up;
    shrink(row, scale);
  }
  std::vector<size_t> nonzeros(const IVec& r) const {
    std::vector<size_t> nz;
    for (size_t j = 0; j <= cols; ++j)
      if (!r[j].is_zero()) nz.push_back(j);
    return nz;
  }
  void pivot(size_t r, size_t c) {
    ++pivots;
    IVec& pr = t[r];
    if (pr[c].sign() < 0)  // only when driving out an artificial, with right side 0
      for (auto& v : pr) v = -v;
    auto nz = nonzeros(pr);
    for (size_t i = 0; i < t.size(); ++i)
      if (i != r) clear(t[i], pr, c, nz, nullptr);
    clear(z, pr, c, nz, &zden);
    basis[r] = int(c);
  }
  void set_objective(const RVec& c) { z = scaled(c, zden); }
  // Makes the reduced costs of basic columns zero.
  void price_out() {
    for (size_t i = 0; i < t.size(); ++i)
      if (!z[size_t(basis[i])].is_zero()) clear(z, t[i], size_t(basis[i]), nonzeros(t[i]), &zden);
  }
  // Returns false when unbounded. Dantzig's rule, switching to Bland's after a
  // run of degenerate pivots so that termination is guaranteed.
  bool run(size_t enter_limit) {
    int degenerate = 0;
    while (true) {
      size_t c = cols;
      for (size_t j = 0; j < enter_limit; ++j) {
        if (z[j].sign() <= 0) continue;
        if (c == cols || (degenerate < 30 && z[j] > z[c])) c = j;
        if (degenerate >= 30) break;
      }
      if (c == cols) return true;
      size_t r = t.size();
      for (size_t i = 0; i < t.size(); ++i) {
        if (t[i][c].sign() <= 0) continue;
        if (r == t.size()) {
          r = i;
          continue;
        }
        int q = Int::cmp(t[i][cols] * t[r][c], t[r][cols] * t[i][c]);
        if (q < 0 || (q == 0 && basis[i] < basis[r])) r = i;
      }
      if (r == t.size()) return false;
      degenerate = t[r][cols].is_zero() ? degenerate + 1 : 0;
      pivot(r, c);
    }
  }
};

}  // namespace

LpResult solve_lp(const Lp& lp) {
  size_t n = lp.vars(), m = lp.a.size();
  // Columns: variables, negative parts of free variables, slacks, artificials.
  std::vector<int> neg(n, -1);
  size_t cols = n;
  for (size_t j = 0; j < n; ++j)
    if (lp.free[j]) neg[j] = int(cols++);
  std::vector<int> slack(m, -1);
  for (size_t i = 0; i < m; ++i)
    if (lp.rel[i] != Rel::Eq) slack[i] = int(cols++);
  size_t art0 = cols;
  cols += m;  // one artificial per row: they also carry the dual values
  Tableau tb;
  tb.cols = cols;
  tb.basis.assign(m, 0);
  std::vector<int> flip(m, 1);
  RVec phase1(cols + 1);
  bool need1 = false;
  for (size_t i = 0; i < m; ++i) {
    RVec row(cols + 1);
    for (size_t j = 0; j < n; ++j) {
      row[j] = lp.a[i][j];
      if (neg[j] >= 0) row[size_t(neg[j])] = -lp.a[i][j];
    }
    if (slack[i] >= 0) row[size_t(slack[i])] = Rat(lp.rel[i] == Rel::Le ? 1 : -1);
    row[cols] = lp.b[i];
    if (lp.b[i].sign() < 0 || (lp.b[i].is_zero() && lp.rel[i] == Rel::Ge)) {
      flip[i] = -1;
      for (auto& x : row) x = -x;
    }
    // The slack starts in the basis when its sign allows; otherwise phase one
    // minimises the artificial.
    if (slack[i] >= 0 && row[size_t(slack[i])].sign() > 0) {
      tb.basis[i] = slack[i];
    } else {
      tb.basis[i] = int(art0 + i);
      need1 = true;
      for (size_t j = 0; j <= cols; ++j) phase1[j] += row[j];
    }
    row[art0 + i] = Rat(1);
    Int scale;
    tb.t.push_back(Tableau::scaled(row, scale));
  }
  LpResult res;
  if (need1) {
    tb.set_objective(phase1);
    tb.run(art0);
    if (!tb.z[cols].is_zero()) {
      res.pivots = tb.pivots;
      return res;
    }
    for (size_t i = 0; i < m; ++i) {  // drive remaining artificials out
      if (tb.basis[i] < int(art0)) continue;
      for (size_t j = 0; j < art0; ++j)
        if (!tb.t[i][j].is_zero()) {
          tb.pivot(i, j);
          break;
        }
    }
  }
  RVec cost(cols + 1);
  for (size_t j = 0; j < n; ++j) {
    cost[j] = lp.c[j];
    if (neg[j] >= 0) cost[size_t(neg[j])] = -lp.c[j];
  }
  tb.set_objective(cost);
  tb.price_out();
  bool bounded = tb.run(art0);
  res.pivots = tb.pivots;
  if (!bounded) {
    res.status = LpResult::Unbounded;
    return res;
  }
  res.status = LpResult::Optimal;
  RVec full(cols);
  for (size_t i = 0; i < m; ++i) {
    size_t b = size_t(tb.basis[i]);
    full[b] = Rat(tb.t[i][cols], tb.t[i][b]);
  }
  res.x.resize(n);
  for (size_t j = 0; j < n; ++j) res.x[j] = neg[j] >= 0 ? full[j] - full[size_t(neg[j])] : full[j];
  res.value = -Rat(tb.z[cols], tb.zden);
  res.dual.resize(m);
  for (size_t i = 0; i < m; ++i) {
    Rat y = -Rat(tb.z[art0 + i], tb.zden);
    res.dual[i] = flip[i] < 0 ? -y : y;
  }
  return res;
}

bool certify_lp(const Lp& lp, const LpResult& r) {
  if (r.status != LpResult::Optimal || r.x.size() != lp.vars() || r.dual.size() != lp.a.size()) return false;
  Rat primal, dual;
  for (size_t j = 0; j < lp.vars(); ++j) {
    if (!lp.free[j] && r.x[j].sign() < 0) return false;
    primal += lp.c[j] * r.x[j];
  }
  for (size_t i = 0; i < lp.a.size(); ++i) {
    Rat v;
    for (size_t j = 0; j < lp.vars(); ++j) v += lp.a[i][j] * r.x[j];
    int c = Rat::cmp(v, lp.b[i]);
    if ((lp.rel[i] == Rel::Le && c > 0) || (lp.rel[i] == Rel::Ge && c < 0) || (lp.rel[i] == Rel::Eq && c != 0)) return false;
    if (lp.rel[i] == Rel::Le && r.dual[i].sign() < 0) return false;
    if (lp.rel[i] == Rel::Ge && r.dual[i].sign() > 0) return false;
    dual += lp.b[i] * r.dual[i];
  }
  for (size_t j = 0; j < lp.vars(); ++j) {
    Rat v;
    for (size_t i = 0; i < lp.a.size(); ++i) v += lp.a[i][j] * r.dual[i];
    int c = Rat::cmp(v, lp.c[j]);
    if (c < 0 || (lp.free[j] && c != 0)) return false;
  }
  return primal == dual && primal == r.value;
}

bool solve_linear(RMat a, RVec b, RVec& x) {
  size_t n = b.size();
  for (size_t k = 0; k < n; ++k) {
    size_t p = k;
    while (p < n && a[p][k].is_zero()) ++p;
    if (p == n) return false;
    std::swap(a[p], a[k]);
    std::swap(b[p], b[k]);
    for (size_t i = k + 1; i < n; ++i) {
      if (a[i][k].is_zero()) continue;
      Rat f = a[i][k] / a[k][k];
      for (size_t j = k; j < n; ++j)
        if (!a[k][j].is_zero()) a[i][j] -= f * a[k][j];
      b[i] -= f * b[k];
    }
  }
  x.assign(n, Rat());
  for (size_t k = n; k-- > 0;) {
    Rat v = b[k];
    for (size_t j = k + 1; j < n; ++j)
      if (!a[k][j].is_zero()) v -= a[k][j] * x[j];
    x[k] = v / a[k][k];
  }
  return true;
}

}  // namespace fw
