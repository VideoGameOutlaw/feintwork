#include <algorithm>
#include <stdexcept>

#include "coop/coop.hpp"
#include "nf/lp.hpp"

namespace fw {
namespace {

void need(const Coalitional& g) {
  if (g.n < 1 || g.n > 10) throw std::runtime_error("between 1 and 10 players are supported");
  if (g.v.size() != size_t(1) << g.n) throw std::runtime_error("a value is needed for every coalition");
  if (!g.v[0].is_zero()) throw std::runtime_error("the empty coalition must be worth 0");
}
Rat excess(const Coalitional& g, const RVec& x, unsigned s) {
  Rat e = g.v[s];
  for (int i = 0; i < g.n; ++i)
    if (s >> i & 1) e -= x[size_t(i)];
  return e;
}
int rank_of(RMat rows) {
  int rank = 0;
  size_t cols = rows.empty() ? 0 : rows[0].size();
  for (size_t c = 0; c < cols; ++c) {
    size_t p = size_t(rank);
    while (p < rows.size() && rows[p][c].is_zero()) ++p;
    if (p == rows.size()) continue;
    std::swap(rows[p], rows[size_t(rank)]);
    for (size_t i = size_t(rank) + 1; i < rows.size(); ++i) {
      Rat f = rows[i][c] / rows[size_t(rank)][c];
      if (f.is_zero()) continue;
      for (size_t j = c; j < cols; ++j) rows[i][j] -= f * rows[size_t(rank)][j];
    }
    ++rank;
  }
  return rank;
}

}  // namespace

RVec shapley(const Coalitional& g) {
  need(g);
  std::vector<Rat> f{Rat(1)};
  for (int k = 1; k <= g.n; ++k) f.push_back(f.back() * Rat(k));
  RVec x(static_cast<size_t>(g.n));
  for (unsigned s = 0; s < g.v.size(); ++s) {
    int k = __builtin_popcount(s);
    for (int i = 0; i < g.n; ++i)
      if (!(s >> i & 1)) x[size_t(i)] += f[size_t(k)] * f[size_t(g.n - k - 1)] / f[size_t(g.n)] * (g.v[s | 1u << i] - g.v[s]);
  }
  return x;
}
RVec banzhaf(const Coalitional& g) {
  need(g);
  RVec x(static_cast<size_t>(g.n));
  Rat w(Int(1), Int(1 << (g.n - 1)));
  for (unsigned s = 0; s < g.v.size(); ++s)
    for (int i = 0; i < g.n; ++i)
      if (!(s >> i & 1)) x[size_t(i)] += w * (g.v[s | 1u << i] - g.v[s]);
  return x;
}

namespace {
// Variables: x (free), e (free). Coalitions in `fixed` have settled excess.
struct Stage {
  const Coalitional& g;
  std::vector<std::pair<unsigned, Rat>> fixed;
  Lp program(const std::vector<unsigned>& open, bool with_e, const Rat& cap) const {
    size_t n = size_t(g.n);
    Lp lp(n + 1);
    for (auto& f : lp.free) f = 1;
    auto sum = [&](RVec& r, unsigned s) {
      for (size_t i = 0; i < n; ++i)
        if (s >> i & 1) r[i] = Rat(1);
    };
    unsigned all = (1u << g.n) - 1;
    sum(lp.row(Rel::Eq, g.v[all]), all);
    for (const auto& [s, e] : fixed) sum(lp.row(Rel::Eq, g.v[s] - e), s);
    for (unsigned s : open) {  // v(S) - x(S) <= e
      auto& r = lp.row(Rel::Ge, with_e ? g.v[s] : g.v[s] - cap);
      sum(r, s);
      if (with_e) r[n] = Rat(1);
    }
    if (!with_e) lp.row(Rel::Eq, Rat(0))[n] = Rat(1);
    return lp;
  }
};
std::vector<unsigned> proper(int n) {
  std::vector<unsigned> r;
  for (unsigned s = 1; s + 1 < (1u << n); ++s) r.push_back(s);
  return r;
}
}  // namespace

Core least_core(const Coalitional& g) {
  need(g);
  Core c;
  if (g.n == 1) {
    c.nonempty = true;
    c.point = {g.v[1]};
    return c;
  }
  Stage st{g, {}};
  Lp lp = st.program(proper(g.n), true, Rat());
  lp.c[size_t(g.n)] = Rat(-1);
  auto r = solve_lp(lp);
  c.least_excess = -r.value;
  c.nonempty = c.least_excess.sign() <= 0;
  c.point.assign(r.x.begin(), r.x.begin() + g.n);
  return c;
}
RVec nucleolus(const Coalitional& g) {
  need(g);
  if (g.n == 1) return {g.v[1]};
  size_t n = size_t(g.n);
  Stage st{g, {}};
  std::vector<unsigned> open = proper(g.n);
  RVec x;
  while (!open.empty()) {
    Lp lp = st.program(open, true, Rat());
    lp.c[n] = Rat(-1);
    auto r = solve_lp(lp);
    Rat e = -r.value;
    x.assign(r.x.begin(), r.x.begin() + g.n);
    // Coalitions whose excess equals e in every optimal allocation are settled.
    std::vector<unsigned> keep;
    std::vector<std::pair<unsigned, Rat>> settled;
    for (unsigned s : open) {
      if (excess(g, x, s) != e) {
        keep.push_back(s);
        continue;
      }
      Lp q = st.program(open, false, e);
      for (size_t i = 0; i < n; ++i)
        if (s >> i & 1) q.c[i] = Rat(1);
      auto w = solve_lp(q);
      bool tight = w.status == LpResult::Optimal && w.value == g.v[s] - e;
      if (tight) settled.emplace_back(s, e);
      else keep.push_back(s);
    }
    st.fixed.insert(st.fixed.end(), settled.begin(), settled.end());
    open = std::move(keep);
    RMat rows{RVec(n, Rat(1))};
    for (const auto& [s, v] : st.fixed) {
      RVec row(n);
      for (size_t i = 0; i < n; ++i) row[i] = Rat(int(s >> i & 1));
      rows.push_back(std::move(row));
    }
    if (rank_of(rows) == g.n) break;  // the allocation is now unique
  }
  return x;
}
bool kohlberg(const Coalitional& g, const RVec& x) {
  need(g);
  Rat total;
  for (const auto& v : x) total += v;
  unsigned all = (1u << g.n) - 1;
  if (total != g.v[all]) return false;
  auto list = proper(g.n);
  std::sort(list.begin(), list.end(), [&](unsigned a, unsigned b) { return excess(g, x, a) > excess(g, x, b); });
  std::vector<unsigned> coll;
  for (size_t i = 0; i < list.size();) {
    Rat e = excess(g, x, list[i]);
    while (i < list.size() && excess(g, x, list[i]) == e) coll.push_back(list[i++]);
    // The collection must be balanced: strictly positive weights covering
    // every player exactly once.
    Lp lp(coll.size() + 1);
    lp.c.back() = Rat(1);
    for (int p = 0; p < g.n; ++p) {
      auto& r = lp.row(Rel::Eq, Rat(1));
      for (size_t k = 0; k < coll.size(); ++k) r[k] = Rat(int(coll[k] >> p & 1));
    }
    for (size_t k = 0; k < coll.size(); ++k) {
      auto& r = lp.row(Rel::Ge, Rat(0));
      r[k] = Rat(1);
      r.back() = Rat(-1);
    }
    lp.row(Rel::Le, Rat(1)).back() = Rat(1);
    auto r = solve_lp(lp);
    if (r.status != LpResult::Optimal || r.value.sign() <= 0) return false;
  }
  return true;
}

// --- bargaining -----------------------------------------------------------------
namespace {
Rat cross(const Bargain& o, const Bargain& a, const Bargain& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }
// Pareto frontier of the hull, from the best point for x to the best for y.
std::vector<Bargain> frontier(std::vector<Bargain> p) {
  if (p.empty()) throw std::runtime_error("no feasible points");
  std::sort(p.begin(), p.end(), [](const Bargain& a, const Bargain& b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
  std::vector<Bargain> up;
  for (const auto& q : p) {  // upper hull, left to right
    while (up.size() >= 2 && cross(up[up.size() - 2], up.back(), q).sign() >= 0) up.pop_back();
    if (!up.empty() && up.back().x == q.x) up.back() = q;
    else up.push_back(q);
    while (up.size() >= 3 && cross(up[up.size() - 3], up[up.size() - 2], up.back()).sign() >= 0) up.erase(up.end() - 2);
  }
  std::vector<Bargain> f;
  for (size_t i = up.size(); i-- > 0;)
    if (f.empty() || up[i].y > f.back().y) f.push_back(up[i]);
  return f;  // x decreasing, y increasing
}
Bargain mix(const Bargain& a, const Bargain& b, const Rat& t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }
// Last point of the frontier on the ray threat + s * (dx, dy), both positive.
Bargain on_ray(const std::vector<Bargain>& f, const Bargain& d, const Rat& dx, const Rat& dy) {
  auto side = [&](const Bargain& p) { return (p.y - d.y) * dx - (p.x - d.x) * dy; };
  if (side(f.front()).sign() >= 0) return f.front();
  for (size_t i = 1; i < f.size(); ++i) {
    Rat s1 = side(f[i]);
    if (s1.sign() >= 0) {
      Rat s0 = side(f[i - 1]);
      return mix(f[i - 1], f[i], s0 / (s0 - s1));
    }
  }
  return f.back();
}
std::vector<Bargain> rational_part(const std::vector<Bargain>& pts, const Bargain& d) {
  auto f = frontier(pts);
  std::vector<Bargain> r;
  for (size_t i = 0; i < f.size(); ++i) {
    if (i > 0) {  // clip the edge to x >= d.x and y >= d.y
      Bargain a = f[i - 1], b = f[i];
      Rat lo(0), hi(1);
      if (a.y < d.y) lo = b.y > a.y ? std::max(lo, (d.y - a.y) / (b.y - a.y)) : Rat(2);
      if (b.x < d.x) hi = a.x > b.x ? std::min(hi, (a.x - d.x) / (a.x - b.x)) : Rat(-1);
      if (lo <= hi) {
        r.push_back(mix(a, b, lo));
        r.push_back(mix(a, b, hi));
      }
    } else if (f.size() == 1 && f[0].x >= d.x && f[0].y >= d.y) {
      r.push_back(f[0]);
    }
  }
  if (r.empty()) throw std::runtime_error("no feasible point is at least as good as the threat for both");
  return r;
}
}  // namespace

Bargain nash_bargain(const std::vector<Bargain>& pts, const Bargain& d) {
  auto r = rational_part(pts, d);
  Bargain best = r[0];
  auto prod = [&](const Bargain& p) { return (p.x - d.x) * (p.y - d.y); };
  auto take = [&](const Bargain& p) {
    if (prod(p) > prod(best)) best = p;
  };
  for (const auto& p : r) take(p);
  for (size_t i = 1; i < r.size(); ++i) {
    const auto &a = r[i - 1], &b = r[i];
    Rat dx = b.x - a.x, dy = b.y - a.y, q = dx * dy;
    if (q.is_zero()) continue;
    Rat t = -((a.x - d.x) * dy + (a.y - d.y) * dx) / (Rat(2) * q);
    if (t.sign() > 0 && t < Rat(1)) take(mix(a, b, t));
  }
  return best;
}
Bargain kalai_smorodinsky(const std::vector<Bargain>& pts, const Bargain& d) {
  auto r = rational_part(pts, d);
  Rat mx = r[0].x, my = r[0].y;
  for (const auto& p : r) {
    mx = std::max(mx, p.x);
    my = std::max(my, p.y);
  }
  return on_ray(r, d, mx - d.x, my - d.y);
}
Bargain egalitarian(const std::vector<Bargain>& pts, const Bargain& d) { return on_ray(rational_part(pts, d), d, Rat(1), Rat(1)); }

}  // namespace fw
