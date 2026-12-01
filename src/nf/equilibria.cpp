#include <algorithm>
#include <stdexcept>

#include "nf/lp.hpp"
#include "nf/matrix.hpp"

namespace fw {
namespace {

Rat dot(const RVec& a, const RVec& b) {
  Rat r;
  for (size_t i = 0; i < a.size(); ++i)
    if (!a[i].is_zero() && !b[i].is_zero()) r += a[i] * b[i];
  return r;
}
RVec mul(const RMat& a, const RVec& y) {
  RVec r;
  for (const auto& row : a) r.push_back(dot(row, y));
  return r;
}
RVec tmul(const RMat& a, const RVec& x) {
  RVec r(a[0].size());
  for (size_t i = 0; i < a.size(); ++i)
    if (!x[i].is_zero())
      for (size_t j = 0; j < r.size(); ++j) r[j] += x[i] * a[i][j];
  return r;
}
bool distribution(const RVec& x) {
  Rat s;
  for (const auto& v : x) {
    if (v.sign() < 0) return false;
    s += v;
  }
  return s == Rat(1);
}
bool best_reply(const RVec& pay, const RVec& x) {
  Rat mx = pay[0];
  for (const auto& v : pay) mx = std::max(mx, v);
  for (size_t i = 0; i < pay.size(); ++i)
    if (!x[i].is_zero() && pay[i] != mx) return false;
  return true;
}
RMat shifted(const RMat& a) {  // strictly positive copy, same best replies
  Rat lo = a[0][0];
  for (const auto& r : a)
    for (const auto& v : r) lo = std::min(lo, v);
  RMat out = a;
  for (auto& r : out)
    for (auto& v : r) v = v - lo + Rat(1);
  return out;
}
void normalise(RVec& x) {
  Rat s;
  for (const auto& v : x) s += v;
  for (auto& v : x) v /= s;
}
std::vector<std::vector<int>> subsets(int n, int k) {
  std::vector<std::vector<int>> out;
  std::vector<int> c(static_cast<size_t>(k));
  auto rec = [&](auto&& self, int i, int from) -> void {
    if (i == k) {
      out.push_back(c);
      return;
    }
    for (int v = from; v <= n - (k - i); ++v) {
      c[size_t(i)] = v;
      self(self, i + 1, v + 1);
    }
  };
  rec(rec, 0, 0);
  return out;
}
// Mixture over `mix` (columns of rows `eq`) that equalises payoffs on `eq`.
// Unknowns: the mixture and the common payoff.
bool equalise(const RMat& a, const std::vector<int>& eq, const std::vector<int>& mix, RVec& full) {
  size_t k = mix.size();
  RMat m(k + 1, RVec(k + 1));
  RVec rhs(k + 1);
  for (size_t i = 0; i < k; ++i) {
    for (size_t j = 0; j < k; ++j) m[i][j] = a[size_t(eq[i])][size_t(mix[j])];
    m[i][k] = Rat(-1);
  }
  for (size_t j = 0; j < k; ++j) m[k][j] = Rat(1);
  rhs[k] = Rat(1);
  RVec sol;
  if (!solve_linear(std::move(m), std::move(rhs), sol)) return false;
  full.assign(a[0].size(), Rat());
  for (size_t j = 0; j < k; ++j) {
    if (sol[j].sign() <= 0) return false;
    full[size_t(mix[j])] = sol[j];
  }
  return true;
}
RMat transpose(const RMat& a) {
  RMat t(a[0].size(), RVec(a.size()));
  for (size_t i = 0; i < a.size(); ++i)
    for (size_t j = 0; j < a[0].size(); ++j) t[j][i] = a[i][j];
  return t;
}

}  // namespace

Rat row_payoff(const Bimatrix& g, const Profile& p) { return dot(p.x, mul(g.a, p.y)); }
Rat col_payoff(const Bimatrix& g, const Profile& p) { return dot(p.x, mul(g.b, p.y)); }
bool is_nash(const Bimatrix& g, const Profile& p) {
  return p.x.size() == g.m() && p.y.size() == g.n() && distribution(p.x) && distribution(p.y) &&
         best_reply(mul(g.a, p.y), p.x) && best_reply(tmul(g.b, p.x), p.y);
}

ZeroSum solve_zero_sum(const RMat& a) {
  // Column player's program on a positive matrix: max sum(w), A w <= 1.
  RMat s = shifted(a);
  Rat shift = s[0][0] - a[0][0];
  size_t n = a[0].size();
  Lp lp(n);
  for (size_t j = 0; j < n; ++j) lp.c[j] = Rat(1);
  for (const auto& r : s) lp.row(Rel::Le, Rat(1)) = r;
  LpResult r = solve_lp(lp);
  if (r.status != LpResult::Optimal) throw std::logic_error("zero-sum program has no optimum");
  ZeroSum z;
  z.y = r.x;
  z.x = r.dual;
  normalise(z.x);
  normalise(z.y);
  z.value = Rat(1) / r.value - shift;
  auto rows = mul(a, z.y);
  auto cols = tmul(a, z.x);
  z.certified = distribution(z.x) && distribution(z.y) && *std::max_element(rows.begin(), rows.end()) == z.value &&
                *std::min_element(cols.begin(), cols.end()) == z.value;
  return z;
}

bool is_degenerate(const Bimatrix& g) {
  // A vertex of either best-response polytope with more tight inequalities
  // than its dimension.
  auto check = [](const RMat& pay) {  // pay[i][j]: reply i against mixture over j
    RMat s = shifted(pay);
    int d = int(pay[0].size()), r = int(pay.size());
    for (const auto& tight : subsets(d + r, d)) {
      RMat m;
      RVec rhs;
      for (int t : tight) {
        if (t < d) {
          RVec e{};
          e.resize(size_t(d));
          e[size_t(t)] = Rat(1);
          m.push_back(std::move(e));
          rhs.push_back(Rat(0));
        } else {
          m.push_back(s[size_t(t - d)]);
          rhs.push_back(Rat(1));
        }
      }
      RVec v;
      if (!solve_linear(std::move(m), std::move(rhs), v)) continue;
      int count = 0;
      bool ok = true;
      for (const auto& x : v) {
        ok = ok && x.sign() >= 0;
        count += x.is_zero();
      }
      for (const auto& row : s) {
        int c = Rat::cmp(dot(row, v), Rat(1));
        ok = ok && c <= 0;
        count += c == 0;
      }
      if (ok && count > d) return true;
    }
    return false;
  };
  return check(g.a) || check(transpose(g.b));
}

Profile lemke_howson(const Bimatrix& g, size_t label, long* pivots) {
  size_t m = g.m(), n = g.n();
  if (label >= m + n) throw std::invalid_argument("label out of range");
  // Column c of either tableau belongs to label c; the last column is b.
  struct Tab {
    RMat t;
    std::vector<size_t> basis;       // label of each row's basic variable
    std::vector<size_t> slack_cols;  // initial identity columns, for the lexicographic test
  };
  RMat pa = shifted(g.a), pb = shifted(g.b);
  Tab tx, ty;
  size_t w = m + n;
  for (size_t j = 0; j < n; ++j) {  // B^T x + s = 1
    RVec r(w + 1);
    for (size_t i = 0; i < m; ++i) r[i] = pb[i][j];
    r[m + j] = Rat(1);
    r[w] = Rat(1);
    tx.t.push_back(std::move(r));
    tx.basis.push_back(m + j);
    tx.slack_cols.push_back(m + j);
  }
  for (size_t i = 0; i < m; ++i) {  // A y + r = 1
    RVec r(w + 1);
    for (size_t j = 0; j < n; ++j) r[m + j] = pa[i][j];
    r[i] = Rat(1);
    r[w] = Rat(1);
    ty.t.push_back(std::move(r));
    ty.basis.push_back(i);
    ty.slack_cols.push_back(i);
  }
  long count = 0;
  auto enter = [&](Tab& tb, size_t c) {
    size_t best = tb.t.size();
    for (size_t i = 0; i < tb.t.size(); ++i) {
      if (tb.t[i][c].sign() <= 0) continue;
      if (best == tb.t.size()) {
        best = i;
        continue;
      }
      int cmp = Rat::cmp(tb.t[i][w] * tb.t[best][c], tb.t[best][w] * tb.t[i][c]);
      for (size_t k = 0; cmp == 0 && k < tb.slack_cols.size(); ++k) {
        size_t s = tb.slack_cols[k];
        cmp = Rat::cmp(tb.t[i][s] * tb.t[best][c], tb.t[best][s] * tb.t[i][c]);
      }
      if (cmp < 0) best = i;
    }
    RVec& p = tb.t[best];
    Rat inv = Rat(1) / p[c];
    for (auto& v : p)
      if (!v.is_zero()) v *= inv;
    for (size_t i = 0; i < tb.t.size(); ++i) {
      if (i == best || tb.t[i][c].is_zero()) continue;
      Rat f = tb.t[i][c];
      for (size_t k = 0; k <= w; ++k)
        if (!p[k].is_zero()) tb.t[i][k] -= f * p[k];
    }
    size_t out = tb.basis[best];
    tb.basis[best] = c;
    ++count;
    return out;
  };
  size_t in = label;
  bool use_x = label < m;
  while (true) {
    size_t out = enter(use_x ? tx : ty, in);
    if (out == label) break;
    in = out;
    use_x = !use_x;
  }
  if (pivots) *pivots = count;
  Profile p;
  p.x.assign(m, Rat());
  p.y.assign(n, Rat());
  for (size_t i = 0; i < n; ++i)
    if (tx.basis[i] < m) p.x[tx.basis[i]] = tx.t[i][w];
  for (size_t i = 0; i < m; ++i)
    if (ty.basis[i] >= m) p.y[ty.basis[i] - m] = ty.t[i][w];
  normalise(p.x);
  normalise(p.y);
  return p;
}

std::vector<Profile> support_enumeration(const Bimatrix& g) {
  std::vector<Profile> out;
  int m = int(g.m()), n = int(g.n());
  RMat bt = transpose(g.b);
  for (int k = 1; k <= std::min(m, n); ++k) {
    auto cols = subsets(n, k);
    for (const auto& r : subsets(m, k))
      for (const auto& c : cols) {
        Profile p;
        if (!equalise(g.a, r, c, p.y) || !equalise(bt, c, r, p.x)) continue;
        if (is_nash(g, p)) out.push_back(std::move(p));
      }
  }
  return out;
}

std::vector<Profile> vertex_enumeration(const Bimatrix& g) {
  struct Vertex {
    RVec v;
    std::vector<char> labels;
  };
  int m = int(g.m()), n = int(g.n());
  auto vertices = [&](const RMat& pay, bool is_x) {
    // Polytope over a mixture of dimension d with one row per opposing reply.
    RMat s = shifted(pay);
    int d = int(pay[0].size()), r = int(pay.size());
    std::vector<Vertex> out;
    for (const auto& tight : subsets(d + r, d)) {
      RMat mat;
      RVec rhs;
      for (int t : tight) {
        RVec row(static_cast<size_t>(d));
        if (t < d) row[size_t(t)] = Rat(1);
        else row = s[size_t(t - d)];
        mat.push_back(std::move(row));
        rhs.push_back(Rat(t < d ? 0 : 1));
      }
      RVec v;
      if (!solve_linear(std::move(mat), std::move(rhs), v)) continue;
      Vertex x;
      x.labels.assign(size_t(m + n), 0);
      bool ok = true, zero = true;
      for (int i = 0; i < d; ++i) {
        ok = ok && v[size_t(i)].sign() >= 0;
        zero = zero && v[size_t(i)].is_zero();
        if (v[size_t(i)].is_zero()) x.labels[size_t(is_x ? i : m + i)] = 1;
      }
      for (int i = 0; ok && i < r; ++i) {
        int c = Rat::cmp(dot(s[size_t(i)], v), Rat(1));
        ok = c <= 0;
        if (c == 0) x.labels[size_t(is_x ? m + i : i)] = 1;
      }
      if (!ok || zero) continue;
      x.v = v;
      bool dup = false;
      for (const auto& o : out) dup = dup || o.v == x.v;
      if (!dup) out.push_back(std::move(x));
    }
    return out;
  };
  auto xs = vertices(transpose(g.b), true), ys = vertices(g.a, false);
  std::vector<Profile> out;
  for (const auto& x : xs)
    for (const auto& y : ys) {
      bool full = true;
      for (size_t l = 0; full && l < x.labels.size(); ++l) full = x.labels[l] || y.labels[l];
      if (!full) continue;
      Profile p{x.v, y.v};
      normalise(p.x);
      normalise(p.y);
      out.push_back(std::move(p));
    }
  return out;
}

}  // namespace fw
