// Lemke-Howson and support enumeration against exhaustive vertex enumeration,
// all in exact arithmetic, plus refinements and correlated solutions.
#include <algorithm>

#include "check.hpp"
#include "core/rng.hpp"
#include "nf/lp.hpp"
#include "nf/matrix.hpp"
using namespace fw;

namespace {

RMat random_matrix(Rng& rng, int m, int n, int lim) {
  RMat a(static_cast<size_t>(m), RVec(size_t(n)));
  for (auto& r : a)
    for (auto& v : r) v = Rat(rng.range(-lim, lim));
  return a;
}
Bimatrix mk(std::vector<std::vector<int>> a, std::vector<std::vector<int>> b) {
  Bimatrix g;
  for (auto& r : a) g.a.emplace_back(r.begin(), r.end());
  for (auto& r : b) g.b.emplace_back(r.begin(), r.end());
  return g;
}
bool same_sets(std::vector<Profile> a, std::vector<Profile> b) {
  if (a.size() != b.size()) return false;
  for (const auto& p : a)
    if (std::find(b.begin(), b.end(), p) == b.end()) return false;
  return true;
}
Rat q(const char* s) { return Rat::parse(s); }

void test_rationals() {
  Rng rng(1);
  // Against __int128 and algebraic identities on large operands.
  for (int i = 0; i < cases(40000); ++i) {
    long long a = (long long)(rng.next() >> rng.range(2, 60)) - (1ll << 30), b = (long long)(rng.next() >> rng.range(2, 60)) + 1;
    Int x(a), y(b);
    i128 p = i128(a) * b;
    CHECK(x * y == Int::from128(p));
    CHECK((x * y) / y == x);
    CHECK((x + y) - y == x);
    Int big = x * x * x * y + Int(7), qn, rn;
    Int d = y * y + Int(3);
    Int::divmod(big, d, qn, rn);
    CHECK(qn * d + rn == big);
    CHECK(rn.abs() < d);
    CHECK(Int::parse(big.str()) == big);
    // gcd against the plain Euclidean algorithm, with a planted common factor.
    Int g1 = big * d * Int(static_cast<long long>(rng.below(1000) + 1)), g2 = d * (x * x + Int(1)) * y, e1 = g1.abs(), e2 = g2.abs();
    Int got = Int::gcd(g1, g2);
    while (!e2.is_zero()) {
      Int r = e1 % e2;
      e1 = e2;
      e2 = r;
    }
    CHECK(got == e1);
    Rat u(x, y), v(y, d);
    CHECK((u + v) - v == u);
    CHECK((u * v) / v == u);
    CHECK((u < v) == ((u - v).sign() < 0));
  }
  CHECK(Rat::parse("-0.125") == Rat(Int(-1), Int(8)));
  CHECK(Rat::parse("6/-4").str() == "-3/2");
  THROWS(Rat::parse("1/0"), "division by zero");
  CHECK(Rat::from_double(0.1).to_double() == 0.1);
}

void test_lp() {
  // Random programs: every answer carries a certificate that is re-checked.
  Rng rng(2);
  int opt = 0, inf = 0, unb = 0;
  for (int it = 0; it < cases(6000); ++it) {
    int n = rng.range(1, 5), m = rng.range(1, 6);
    Lp lp(static_cast<size_t>(n));
    for (auto& v : lp.c) v = Rat(rng.range(-5, 5));
    for (auto& f : lp.free) f = rng.below(5) == 0;
    for (int i = 0; i < m; ++i) {
      Rel rel = Rel(rng.below(3));
      int rhs = rng.range(-6, 10);
      auto& r = lp.row(rel, Rat(rhs));
      for (auto& v : r) v = Rat(rng.range(-4, 5));
    }
    auto r = solve_lp(lp);
    if (r.status == LpResult::Optimal) {
      ++opt;
      CHECK(certify_lp(lp, r));
    } else if (r.status == LpResult::Infeasible) {
      ++inf;
      // Phase one again as a separate program: minimise total violation.
      Lp f(size_t(n + 2 * m));
      f.free = lp.free;
      f.free.resize(size_t(n + 2 * m), 0);
      for (int i = 0; i < m; ++i) {
        auto& row = f.row(lp.rel[size_t(i)], lp.b[size_t(i)]);
        for (int j = 0; j < n; ++j) row[size_t(j)] = lp.a[size_t(i)][size_t(j)];
        row[size_t(n + 2 * i)] = Rat(1);
        row[size_t(n + 2 * i + 1)] = Rat(-1);
        f.c[size_t(n + 2 * i)] = f.c[size_t(n + 2 * i + 1)] = Rat(-1);
      }
      auto s = solve_lp(f);
      CHECK(certify_lp(f, s) && s.value.sign() < 0);
    } else {
      ++unb;
      // An unbounded program has an infeasible dual: max 0 with A'y = c.
      Lp d(static_cast<size_t>(m));
      std::vector<int> sg;
      for (int i = 0; i < m; ++i) {
        sg.push_back(lp.rel[size_t(i)] == Rel::Ge ? -1 : 1);
        d.free[size_t(i)] = lp.rel[size_t(i)] == Rel::Eq;
      }
      for (int j = 0; j < n; ++j) {
        auto& row = d.row(lp.free[size_t(j)] ? Rel::Eq : Rel::Ge, lp.c[size_t(j)]);
        for (int i = 0; i < m; ++i) row[size_t(i)] = Rat(sg[size_t(i)]) * lp.a[size_t(i)][size_t(j)];
      }
      CHECK(solve_lp(d).status == LpResult::Infeasible);
    }
  }
  std::printf("  lp: %d optimal, %d infeasible, %d unbounded, all certified\n", opt, inf, unb);
}

void test_zero_sum() {
  Rng rng(3);
  for (int it = 0; it < cases(4000); ++it) {
    int rows = rng.range(1, 6), cols = rng.range(1, 6);
    RMat a = random_matrix(rng, rows, cols, 9);
    CHECK(solve_zero_sum(a).certified);
  }
  auto z = solve_zero_sum(mk({{0, -1, 1}, {1, 0, -1}, {-1, 1, 0}}, {{0}}).a);
  CHECK(z.value.is_zero());
  CHECK(z.x[0] == q("1/3"));
}

void test_bimatrix() {
  Rng rng(4);
  long games = 0, degen = 0, starts = 0, eqs = 0, odd = 0;
  for (int it = 0; it < cases(30000); ++it) {
    int m = rng.range(1, 4), n = rng.range(1, it % 10 ? 3 : 4), lim = it % 3 == 0 ? 2 : 50;
    Bimatrix g{random_matrix(rng, m, n, lim), random_matrix(rng, m, n, lim)};
    auto all = vertex_enumeration(g);
    ++games;
    eqs += long(all.size());
    CHECK(!all.empty());
    for (const auto& p : all) CHECK(is_nash(g, p));
    bool dg = is_degenerate(g);
    degen += dg;
    for (size_t l = 0; l < size_t(m + n); ++l) {
      Profile p = lemke_howson(g, l);
      ++starts;
      CHECK(is_nash(g, p));
      CHECK(std::find(all.begin(), all.end(), p) != all.end());
    }
    auto se = support_enumeration(g);
    if (!dg) {
      CHECK(same_sets(se, all));
      CHECK(all.size() % 2 == 1);
      odd += all.size() % 2;
    } else {
      for (const auto& p : se) CHECK(is_nash(g, p));
    }
  }
  std::printf("  bimatrix: %ld games (%ld degenerate), %ld equilibria, %ld Lemke-Howson runs; odd count in %ld nondegenerate games\n", games,
              degen, eqs, starts, odd);
}

void test_refinement() {
  Rng rng(6);
  // Myerson's example: (2,2)-type equilibria are perfect but not proper.
  Bimatrix my = mk({{1, 0, -9}, {0, 0, -7}, {-9, -7, -7}}, {{1, 0, -9}, {0, 0, -7}, {-9, -7, -7}});
  auto pure = [](int i, int j) {
    Profile p{RVec(3), RVec(3)};
    p.x[size_t(i)] = p.y[size_t(j)] = Rat(1);
    return p;
  };
  CHECK(is_nash(my, pure(0, 0)) && is_nash(my, pure(1, 1)) && is_nash(my, pure(2, 2)));
  CHECK(is_perfect(my, pure(0, 0)) && is_perfect(my, pure(1, 1)) && !is_perfect(my, pure(2, 2)));
  CHECK(is_proper(my, pure(0, 0)));
  CHECK(!is_proper(my, pure(1, 1)));
  CHECK(!is_proper(my, pure(2, 2)));
  int proper = 0, perfect = 0, total = 0;
  for (int it = 0; it < cases(1500); ++it) {
    int m = rng.range(2, 3), n = rng.range(2, 3);
    Bimatrix g{random_matrix(rng, m, n, 2), random_matrix(rng, m, n, 2)};
    auto all = vertex_enumeration(g);
    int here = 0;
    for (const auto& p : all) {
      bool pf = is_perfect(g, p), pr = is_proper(g, p);
      CHECK(!pr || pf);  // proper implies perfect
      here += pr;
      proper += pr;
      perfect += pf;
      ++total;
      bool full = std::none_of(p.x.begin(), p.x.end(), [](const Rat& v) { return v.is_zero(); }) &&
                  std::none_of(p.y.begin(), p.y.end(), [](const Rat& v) { return v.is_zero(); });
      if (full) CHECK(pr);  // completely mixed equilibria are proper
      // Strict equilibria are proper.
      bool strict = true;
      for (size_t i = 0; i < g.m(); ++i)
        for (size_t j = 0; j < g.n(); ++j)
          if (p.x[i] == Rat(1) && p.y[j] == Rat(1)) {
            for (size_t k = 0; k < g.m(); ++k) strict = strict && (k == i || g.a[k][j] < g.a[i][j]);
            for (size_t k = 0; k < g.n(); ++k) strict = strict && (k == j || g.b[i][k] < g.b[i][j]);
            if (strict) CHECK(pr);
          }
    }
    if (!is_degenerate(g)) CHECK(here == int(all.size()) || here >= 1);
  }
  std::printf("  refinement: %d equilibria, %d perfect, %d proper\n", total, perfect, proper);
  // Iterated strict dominance never removes an equilibrium action.
  for (int it = 0; it < cases(1500); ++it) {
    Bimatrix g{random_matrix(rng, 3, 4, 6), random_matrix(rng, 3, 4, 6)};
    auto red = iterated_strict_dominance(g);
    for (const auto& p : vertex_enumeration(g)) {
      for (int i = 0; i < 3; ++i)
        if (!p.x[size_t(i)].is_zero()) CHECK(std::count(red.rows.begin(), red.rows.end(), i) == 1);
      for (int j = 0; j < 4; ++j)
        if (!p.y[size_t(j)].is_zero()) CHECK(std::count(red.cols.begin(), red.cols.end(), j) == 1);
    }
  }
  Bimatrix pd = mk({{3, 0}, {5, 1}}, {{3, 5}, {0, 1}});
  auto red = iterated_strict_dominance(pd);
  CHECK(red.rows == std::vector<int>{1} && red.cols == std::vector<int>{1});
}

void test_ess() {
  // Hawk-Dove with V=2, C=4: the mixed ESS is (1/2, 1/2).
  auto hd = find_ess(mk({{-1, 2}, {0, 1}}, {{0}}).a);
  CHECK(hd.size() == 1 && hd[0][0] == q("1/2"));
  CHECK(find_ess(mk({{0, -1, 1}, {1, 0, -1}, {-1, 1, 0}}, {{0}}).a).empty());
  CHECK(find_ess(mk({{0, -1, 2}, {2, 0, -1}, {-1, 2, 0}}, {{0}}).a).size() == 1);
  CHECK(find_ess(mk({{2, 0}, {0, 1}}, {{0}}).a).size() == 2);
  // Against the definition on a grid: no mutant y near an ESS may do as well.
  Rng rng(8);
  int found = 0, refuted = 0;
  for (int it = 0; it < cases(600); ++it) {
    RMat a = random_matrix(rng, 3, 3, 3);
    auto list = find_ess(a);
    auto pay = [&](const RVec& u, const RVec& v) {
      Rat r;
      for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j) r += u[i] * a[i][j] * v[j];
      return r;
    };
    // x is an ESS iff x.Ay > y.Ay for all y != x close to x.
    auto locally = [&](const RVec& x) {
      for (int i = 0; i <= 12; ++i)
        for (int j = 0; i + j <= 12; ++j) {
          RVec t{Rat(Int(i), Int(12)), Rat(Int(j), Int(12)), Rat(Int(12 - i - j), Int(12))};
          RVec y(3);
          for (size_t k = 0; k < 3; ++k) y[k] = x[k] + (t[k] - x[k]) * q("1/5000");
          if (y == x) continue;
          if (pay(x, y) <= pay(y, y)) return false;
        }
      return true;
    };
    for (const auto& x : list) {
      ++found;
      CHECK(locally(x));
    }
    for (const auto& p : support_enumeration({a, [&] {
           RMat t = a;
           for (size_t i = 0; i < 3; ++i)
             for (size_t j = 0; j < 3; ++j) t[i][j] = a[j][i];
           return t;
         }()})) {
      if (p.x != p.y || std::find(list.begin(), list.end(), p.x) != list.end()) continue;
      ++refuted;
      CHECK(!locally(p.x) || !is_ess(a, p.x));
    }
  }
  std::printf("  ess: %d found and checked locally, %d symmetric equilibria rejected\n", found, refuted);
}

void test_correlated() {
  Rng rng(9);
  // Chicken: the welfare-best correlated equilibrium beats every Nash outcome.
  Bimatrix ch = mk({{6, 2}, {7, 0}}, {{6, 7}, {2, 0}});
  auto f = to_normal(ch);
  auto ce = correlated_equilibrium(f, welfare(f), false);
  CHECK(is_correlated(f, ce.dist, false));
  CHECK(ce.value == q("21/2"));
  for (int it = 0; it < cases(1200); ++it) {
    Bimatrix g{random_matrix(rng, 3, 3, 6), random_matrix(rng, 3, 3, 6)};
    auto nf = to_normal(g);
    auto w = welfare(nf);
    auto c = correlated_equilibrium(nf, w, false), cc = correlated_equilibrium(nf, w, true);
    CHECK(is_correlated(nf, c.dist, false) && is_correlated(nf, c.dist, true) && is_correlated(nf, cc.dist, true));
    CHECK(cc.value >= c.value);
    // Obedience written out again, independently of the solver's rows.
    for (size_t told = 0; told < 3; ++told)
      for (size_t play = 0; play < 3; ++play) {
        Rat row, col;
        for (size_t o = 0; o < 3; ++o) {
          row += c.dist[told * 3 + o] * (g.a[told][o] - g.a[play][o]);
          col += c.dist[o * 3 + told] * (g.b[o][told] - g.b[o][play]);
        }
        CHECK(row.sign() >= 0 && col.sign() >= 0);
      }
    for (const auto& p : support_enumeration(g)) {
      RVec d(9);
      for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j) d[i * 3 + j] = p.x[i] * p.y[j];
      CHECK(is_correlated(nf, d, false));
      CHECK(c.value >= row_payoff(g, p) + col_payoff(g, p));
      // A Stackelberg leader does at least as well as in any equilibrium.
      CHECK(stackelberg(g).leader >= row_payoff(g, p));
    }
  }
  // Three players.
  NormalForm t;
  t.sizes = {2, 3, 2};
  for (int it = 0; it < cases(200); ++it) {
    t.pay.assign(3, RVec(12));
    for (auto& p : t.pay)
      for (auto& v : p) v = Rat(rng.range(-5, 5));
    auto c = correlated_equilibrium(t, welfare(t), false);
    CHECK(is_correlated(t, c.dist, false));
  }
  // Potential games: build one, recover it, and break it.
  for (int it = 0; it < cases(300); ++it) {
    NormalForm g;
    g.sizes = {2, 3, 2};
    RVec phi(12);
    for (auto& v : phi) v = Rat(rng.range(-9, 9));
    g.pay.assign(3, phi);
    for (size_t p = 0; p < 3; ++p) {
      RVec dummy(12);
      for (auto& v : dummy) v = Rat(rng.range(-9, 9));
      for (size_t c = 0; c < 12; ++c) {
        auto prof = g.profile(c);
        prof[p] = 0;
        g.pay[p][c] += dummy[g.index(prof)];
      }
    }
    auto got = exact_potential(g);
    CHECK(got.has_value());
    if (got)
      for (size_t c = 0; c < 12; ++c) CHECK((*got)[c] - (*got)[0] == phi[c] - phi[0]);
    size_t best = size_t(std::max_element(phi.begin(), phi.end()) - phi.begin());
    auto ne = pure_nash(g);
    CHECK(std::find(ne.begin(), ne.end(), g.profile(best)) != ne.end());
    g.pay[0][5] += Rat(1);
    CHECK(!exact_potential(g).has_value());
  }
}

void test_qre() {
  // Asymmetric matching pennies: the branch ends at the unique equilibrium.
  Bimatrix g = mk({{9, 0}, {0, 1}}, {{0, 1}, {1, 0}});
  auto br = logit_branch(g, 200);
  CHECK(br.size() > 20);
  CHECK(br.back().lambda >= 200);
  for (const auto& p : br) CHECK(p.residual < 1e-8);
  auto eq = support_enumeration(g);
  CHECK(eq.size() == 1);
  CHECK_NEAR(br.back().x[0], eq[0].x[0].to_double(), 0.02);
  CHECK_NEAR(br.back().y[0], eq[0].y[0].to_double(), 0.02);
  Rng rng(12);
  int reached = 0;
  for (int it = 0; it < cases(60); ++it) {
    Bimatrix r{random_matrix(rng, 3, 3, 5), random_matrix(rng, 3, 3, 5)};
    auto b = logit_branch(r, 60);
    for (const auto& p : b) {
      CHECK(p.residual < 1e-7);
      for (size_t i = 1; i < 3; ++i) {
        // Definition: log-odds equal lambda times the payoff difference.
        double ui = 0, u0 = 0;
        for (size_t j = 0; j < 3; ++j) {
          ui += r.a[i][j].to_double() * p.y[j];
          u0 += r.a[0][j].to_double() * p.y[j];
        }
        CHECK_NEAR(std::log(p.x[i] / p.x[0]), p.lambda * (ui - u0), 1e-6 * (1 + p.lambda));
      }
    }
    reached += b.back().lambda >= 60;
  }
  std::printf("  qre: %d of %d random 3x3 branches followed to lambda 60\n", reached, cases(60));
  CHECK(reached * 10 >= cases(60) * 9);
}

}  // namespace

int main(int argc, char** argv) {
  init(argc, argv);
  test_rationals();
  test_lp();
  test_zero_sum();
  test_bimatrix();
  test_refinement();
  test_ess();
  test_correlated();
  test_qre();
  return report("normal");
}
