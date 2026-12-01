#include <algorithm>
#include <stdexcept>

#include "nf/lp.hpp"
#include "nf/matrix.hpp"

namespace fw {
namespace {

RMat transpose(const RMat& a) {
  RMat t(a[0].size(), RVec(a.size()));
  for (size_t i = 0; i < a.size(); ++i)
    for (size_t j = 0; j < a[0].size(); ++j) t[j][i] = a[i][j];
  return t;
}
// Is row r strictly dominated by a mixture of the other listed rows?
bool strictly_dominated(const RMat& a, const std::vector<int>& rows, const std::vector<int>& cols, int r) {
  std::vector<int> others;
  for (int i : rows)
    if (i != r) others.push_back(i);
  if (others.empty()) return false;
  Lp lp(others.size() + 1);  // weights, margin
  lp.free.back() = 1;
  lp.c.back() = Rat(1);
  auto& one = lp.row(Rel::Eq, Rat(1));
  for (size_t k = 0; k < others.size(); ++k) one[k] = Rat(1);
  for (int c : cols) {
    auto& row = lp.row(Rel::Ge, a[size_t(r)][size_t(c)]);
    for (size_t k = 0; k < others.size(); ++k) row[k] = a[size_t(others[k])][size_t(c)];
    row.back() = Rat(-1);
  }
  auto res = solve_lp(lp);
  return res.status == LpResult::Optimal && res.value.sign() > 0;
}
std::vector<std::vector<int>> ordered_partitions(int n, int first_mask) {
  // Level of each action; level 0 is exactly first_mask.
  std::vector<std::vector<int>> out;
  std::vector<int> lev(static_cast<size_t>(n));
  std::vector<int> rest;
  for (int i = 0; i < n; ++i)
    if (!(first_mask >> i & 1)) rest.push_back(i);
  int k = int(rest.size());
  std::vector<int> cur(static_cast<size_t>(k), 1);
  while (true) {
    int mx = 0;
    for (int v : cur) mx = std::max(mx, v);
    bool all = true;
    for (int l = 1; l <= mx; ++l) all = all && std::find(cur.begin(), cur.end(), l) != cur.end();
    if (all) {
      for (int i = 0; i < k; ++i) lev[size_t(rest[size_t(i)])] = cur[size_t(i)];
      out.push_back(lev);
    }
    int i = 0;
    while (i < k && cur[size_t(i)] == k) cur[size_t(i++)] = 1;
    if (i == k) return out;
    ++cur[size_t(i)];
  }
}
// Does some lexicographic probability system over the opponent, starting at
// `base` with opponent levels `belief`, rank the replies (rows of `pay`)
// consistently with the levels `own`?
bool lps_supports(const RMat& pay, const RVec& base, const std::vector<int>& belief, const std::vector<int>& own) {
  size_t n = pay[0].size();
  int levels = *std::max_element(belief.begin(), belief.end()) + 1;
  int own_levels = *std::max_element(own.begin(), own.end()) + 1;
  struct Pair {
    int hi, lo;   // hi must be at least as good as lo
    bool equal;   // same level: must stay tied throughout
  };
  std::vector<Pair> open;
  std::vector<int> rep(size_t(own_levels), -1);
  for (int i = 0; i < int(own.size()); ++i) {
    int& r = rep[size_t(own[size_t(i)])];
    if (r < 0) r = i;
    else open.push_back({r, i, true});
  }
  for (int l = 0; l + 1 < own_levels; ++l) open.push_back({rep[size_t(l)], rep[size_t(l + 1)], false});
  auto diff = [&](const Pair& p, size_t j) { return pay[size_t(p.hi)][j] - pay[size_t(p.lo)][j]; };
  auto settle = [&](auto&& value_of) {
    std::vector<Pair> keep;
    for (const auto& p : open) {
      int s = value_of(p);
      if (p.equal ? s != 0 : s < 0) return false;
      if (s == 0) keep.push_back(p);
    }
    open = std::move(keep);
    return true;
  };
  if (!settle([&](const Pair& p) {
        Rat v;
        for (size_t j = 0; j < n; ++j) v += diff(p, j) * base[j];
        return v.sign();
      }))
    return false;
  for (int k = 1; k < levels; ++k) {
    // Polyhedron of distributions on levels <= k, positive on level k, that
    // keeps every open pair weakly ordered. Distinct pairs that can be strict
    // separately can be strict together, by averaging.
    auto base_lp = [&](size_t extra) {
      Lp lp(n + extra);
      RVec one(n + extra);
      for (size_t j = 0; j < n; ++j) {
        if (belief[j] <= k) one[j] = Rat(1);
        else lp.row(Rel::Eq, Rat(0))[j] = Rat(1);
      }
      lp.row(Rel::Eq, Rat(1)) = one;
      for (const auto& p : open) {
        auto& r = lp.row(p.equal ? Rel::Eq : Rel::Ge, Rat(0));
        for (size_t j = 0; j < n; ++j) r[j] = diff(p, j);
      }
      return lp;
    };
    Lp pos = base_lp(1);
    pos.c[n] = Rat(1);
    for (size_t j = 0; j < n; ++j)
      if (belief[j] == k) {
        auto& r = pos.row(Rel::Ge, Rat(0));
        r[j] = Rat(1);
        r[n] = Rat(-1);
      }
    auto res = solve_lp(pos);
    if (res.status != LpResult::Optimal || res.value.sign() <= 0) return false;
    if (!settle([&](const Pair& p) {
          if (p.equal) return 0;
          Lp lp = base_lp(0);
          for (size_t j = 0; j < n; ++j) lp.c[j] = diff(p, j);
          return solve_lp(lp).value.sign();
        }))
      return false;
  }
  return true;
}
int support_mask(const RVec& x) {
  int m = 0;
  for (size_t i = 0; i < x.size(); ++i)
    if (!x[i].is_zero()) m |= 1 << i;
  return m;
}
Rat det(RMat a) {
  Rat d(1);
  size_t n = a.size();
  for (size_t k = 0; k < n; ++k) {
    size_t p = k;
    while (p < n && a[p][k].is_zero()) ++p;
    if (p == n) return Rat(0);
    if (p != k) {
      std::swap(a[p], a[k]);
      d = -d;
    }
    d *= a[k][k];
    for (size_t i = k + 1; i < n; ++i) {
      Rat f = a[i][k] / a[k][k];
      for (size_t j = k; j < n; ++j) a[i][j] -= f * a[k][j];
    }
  }
  return d;
}
// Keller: a symmetric matrix is strictly copositive iff every principal
// submatrix whose last-row cofactors are all positive has positive determinant.
bool strictly_copositive(const RMat& q) {
  size_t n = q.size();
  for (unsigned mask = 1; mask < (1u << n); ++mask) {
    std::vector<size_t> ix;
    for (size_t i = 0; i < n; ++i)
      if (mask >> i & 1) ix.push_back(i);
    size_t k = ix.size();
    bool all = true;
    for (size_t c = 0; c < k && all; ++c) {
      RMat minor;
      for (size_t r = 0; r + 1 < k; ++r) {
        RVec row;
        for (size_t c2 = 0; c2 < k; ++c2)
          if (c2 != c) row.push_back(q[ix[r]][ix[c2]]);
        minor.push_back(std::move(row));
      }
      Rat cof = det(minor);
      if ((k - 1 + c) & 1) cof = -cof;
      all = cof.sign() > 0;
    }
    if (!all) continue;
    RMat sub;
    for (size_t r : ix) {
      RVec row;
      for (size_t c : ix) row.push_back(q[r][c]);
      sub.push_back(std::move(row));
    }
    if (det(sub).sign() <= 0) return false;
  }
  return true;
}

}  // namespace

Reduction iterated_strict_dominance(const Bimatrix& g) {
  Reduction red;
  for (int i = 0; i < int(g.m()); ++i) red.rows.push_back(i);
  for (int j = 0; j < int(g.n()); ++j) red.cols.push_back(j);
  RMat bt = transpose(g.b);
  bool again = true;
  while (again) {
    again = false;
    for (size_t k = 0; k < red.rows.size(); ++k)
      if (strictly_dominated(g.a, red.rows, red.cols, red.rows[k])) {
        red.steps.push_back("row " + std::to_string(red.rows[k]));
        red.rows.erase(red.rows.begin() + long(k--));
        again = true;
      }
    for (size_t k = 0; k < red.cols.size(); ++k)
      if (strictly_dominated(bt, red.cols, red.rows, red.cols[k])) {
        red.steps.push_back("column " + std::to_string(red.cols[k]));
        red.cols.erase(red.cols.begin() + long(k--));
        again = true;
      }
  }
  return red;
}
bool weakly_dominated(const RMat& a, const RVec& x) {
  size_t m = a.size(), n = a[0].size();
  Lp lp(m);
  auto& one = lp.row(Rel::Eq, Rat(1));
  for (auto& v : one) v = Rat(1);
  Rat base;
  for (size_t j = 0; j < n; ++j) {
    Rat v;
    for (size_t i = 0; i < m; ++i) v += x[i] * a[i][j];
    base += v;
    auto& r = lp.row(Rel::Ge, v);
    for (size_t i = 0; i < m; ++i) {
      r[i] = a[i][j];
      lp.c[i] += a[i][j];
    }
  }
  auto res = solve_lp(lp);
  return res.value > base;
}
bool is_perfect(const Bimatrix& g, const Profile& p) {
  return is_nash(g, p) && !weakly_dominated(g.a, p.x) && !weakly_dominated(transpose(g.b), p.y);
}
bool is_proper(const Bimatrix& g, const Profile& p) {
  if (g.m() > 5 || g.n() > 5) throw std::invalid_argument("properness is limited to 5 actions per player");
  if (!is_nash(g, p)) return false;
  auto px = ordered_partitions(int(g.m()), support_mask(p.x));
  auto py = ordered_partitions(int(g.n()), support_mask(p.y));
  RMat bt = transpose(g.b);
  for (const auto& lx : px)
    for (const auto& ly : py)
      if (lps_supports(g.a, p.y, ly, lx) && lps_supports(bt, p.x, lx, ly)) return true;
  return false;
}

bool is_ess(const RMat& a, const RVec& x) {
  size_t n = a.size();
  Bimatrix g{a, transpose(a)};
  if (!is_nash(g, {x, x})) return false;
  RVec ax(n);
  for (size_t i = 0; i < n; ++i)
    for (size_t j = 0; j < n; ++j) ax[i] += a[i][j] * x[j];
  Rat best = *std::max_element(ax.begin(), ax.end());
  size_t k = 0;
  while (x[k].is_zero()) ++k;
  // Directions z = y - x with y supported on best replies; z_k is eliminated.
  // Need z'Az < 0: free in the support, nonnegative outside it.
  std::vector<size_t> fr, nn;
  for (size_t i = 0; i < n; ++i) {
    if (i == k || ax[i] != best) continue;
    (x[i].is_zero() ? nn : fr).push_back(i);
  }
  std::vector<size_t> ix = fr;
  ix.insert(ix.end(), nn.begin(), nn.end());
  size_t d = ix.size(), f = fr.size();
  RMat q(d, RVec(d));
  for (size_t r = 0; r < d; ++r)
    for (size_t c = 0; c < d; ++c) {
      auto h = [&](size_t i, size_t j) { return a[i][j] - a[k][j] - a[i][k] + a[k][k]; };
      q[r][c] = -(h(ix[r], ix[c]) + h(ix[c], ix[r]));
    }
  // Eliminate the free directions; each pivot must be positive.
  for (size_t p = 0; p < f; ++p) {
    if (q[p][p].sign() <= 0) return false;
    for (size_t r = p + 1; r < d; ++r) {
      Rat m = q[r][p] / q[p][p];
      for (size_t c = p; c < d; ++c) q[r][c] -= m * q[p][c];
    }
  }
  RMat rest;
  for (size_t r = f; r < d; ++r) rest.emplace_back(q[r].begin() + long(f), q[r].end());
  return strictly_copositive(rest);
}
std::vector<RVec> find_ess(const RMat& a) {
  // An ESS is the unique symmetric equilibrium on its support, so solving the
  // equalising system of every support finds all of them.
  std::vector<RVec> out;
  size_t n = a.size();
  if (n > 12) throw std::invalid_argument("ESS search is limited to 12 strategies");
  for (unsigned mask = 1; mask < (1u << n); ++mask) {
    std::vector<size_t> ix;
    for (size_t i = 0; i < n; ++i)
      if (mask >> i & 1) ix.push_back(i);
    size_t k = ix.size();
    RMat m(k + 1, RVec(k + 1));
    RVec rhs(k + 1), sol;
    for (size_t r = 0; r < k; ++r) {
      for (size_t c = 0; c < k; ++c) m[r][c] = a[ix[r]][ix[c]];
      m[r][k] = Rat(-1);
      m[k][r] = Rat(1);
    }
    rhs[k] = Rat(1);
    if (!solve_linear(m, rhs, sol)) continue;
    RVec x(n);
    bool ok = true;
    for (size_t r = 0; r < k; ++r) {
      ok = ok && sol[r].sign() > 0;
      x[ix[r]] = sol[r];
    }
    if (ok && is_ess(a, x)) out.push_back(std::move(x));
  }
  return out;
}

}  // namespace fw
