// Cooperative games, matching, voting, auctions and learning dynamics against
// definitions, enumeration and exact values.
#include <algorithm>
#include <numeric>
#include <set>

#include "check.hpp"
#include "coop/coop.hpp"
#include "core/rng.hpp"
#include "dyn/dynamics.hpp"
#include "efg/solvers.hpp"
#include "lang/compile.hpp"
#include "nf/lp.hpp"
using namespace fw;

namespace {

Rat q(const char* s) { return Rat::parse(s); }

void test_tu() {
  Rng rng(41);
  // Glove game: one left glove, two right gloves.
  Coalitional gl{3, RVec(8)};
  for (unsigned s = 0; s < 8; ++s) gl.v[s] = Rat((s & 1) && (s & 6) ? 1 : 0);
  auto sh = shapley(gl);
  CHECK(sh[0] == q("2/3") && sh[1] == q("1/6"));
  CHECK(least_core(gl).nonempty);
  CHECK((nucleolus(gl) == RVec{Rat(1), Rat(0), Rat(0)}));
  // Talmud bankruptcy: estate 200, claims 100, 200, 300 -> 50, 75, 75.
  for (auto [estate, want] : {std::pair{100, RVec{q("100/3"), q("100/3"), q("100/3")}}, {200, RVec{Rat(50), Rat(75), Rat(75)}},
                              {300, RVec{Rat(50), Rat(100), Rat(150)}}}) {
    Coalitional b{3, RVec(8)};
    int c[3] = {100, 200, 300};
    for (unsigned s = 1; s < 8; ++s) {
      int rest = estate;
      for (int i = 0; i < 3; ++i)
        if (!(s >> i & 1)) rest -= c[i];
      b.v[s] = Rat(std::max(0, rest));
    }
    CHECK(nucleolus(b) == want);
  }
  int nonempty = 0, total = 0;
  for (int it = 0; it < cases(600); ++it) {
    int n = rng.range(2, 5);
    Coalitional g{n, RVec(size_t(1) << n)};
    for (size_t s = 1; s < g.v.size(); ++s) g.v[s] = Rat(rng.range(0, 8) * (1 + __builtin_popcount(unsigned(s)) / 2));
    // Shapley against the definition: average marginal over all orders.
    RVec avg(static_cast<size_t>(n));
    std::vector<int> perm(static_cast<size_t>(n));
    std::iota(perm.begin(), perm.end(), 0);
    long orders = 0;
    do {
      unsigned s = 0;
      for (int i : perm) {
        avg[size_t(i)] += g.v[s | 1u << i] - g.v[s];
        s |= 1u << i;
      }
      ++orders;
    } while (std::next_permutation(perm.begin(), perm.end()));
    for (auto& v : avg) v /= Rat(orders);
    CHECK(avg == shapley(g));
    // Banzhaf against the probabilistic definition.
    RVec bz(static_cast<size_t>(n));
    for (size_t s = 0; s < g.v.size(); ++s)
      for (int i = 0; i < n; ++i)
        if (s >> i & 1) bz[size_t(i)] += (g.v[s] - g.v[s & ~(size_t(1) << i)]) / Rat(1 << (n - 1));
    CHECK(bz == banzhaf(g));
    auto nu = nucleolus(g);
    CHECK(kohlberg(g, nu));
    auto c = least_core(g);
    auto ex = [&](const RVec& x) {
      RVec e;
      for (unsigned s = 1; s + 1 < g.v.size(); ++s) {
        Rat v = g.v[s];
        for (int i = 0; i < n; ++i)
          if (s >> i & 1) v -= x[size_t(i)];
        e.push_back(v);
      }
      std::sort(e.begin(), e.end(), [](const Rat& a, const Rat& b) { return a > b; });
      return e;
    };
    auto en = ex(nu);
    CHECK(en[0] == c.least_excess && ex(c.point)[0] == c.least_excess);
    CHECK(c.nonempty == (c.least_excess.sign() <= 0));
    nonempty += c.nonempty;
    ++total;
    for (int k = 0; k < 20; ++k) {  // no perturbed allocation has a smaller excess vector
      RVec y = nu;
      size_t i = size_t(rng.below(uint64_t(n))), j = size_t(rng.below(uint64_t(n)));
      int dn = rng.range(1, 6), dd = rng.range(1, 6);
      Rat d{Int(dn), Int(dd)};
      y[i] += d;
      y[j] -= d;
      if (y == nu) continue;
      CHECK(en < ex(y));
      CHECK(!kohlberg(g, y));
    }
  }
  std::printf("  cooperative: %d games, %d with a core; nucleolus confirmed by Kohlberg's criterion\n", total, nonempty);
}

void test_bargaining() {
  std::vector<Bargain> tri{{Rat(0), Rat(0)}, {Rat(4), Rat(0)}, {Rat(0), Rat(2)}};
  auto n = nash_bargain(tri, {Rat(0), Rat(0)});
  CHECK(n.x == Rat(2) && n.y == Rat(1));
  auto k = kalai_smorodinsky(tri, {Rat(0), Rat(0)});
  CHECK(k.x == Rat(2) && k.y == Rat(1));
  auto e = egalitarian(tri, {Rat(0), Rat(0)});
  CHECK(e.x == q("4/3") && e.y == q("4/3"));
  Rng rng(42);
  for (int it = 0; it < cases(500); ++it) {
    std::vector<Bargain> p{{Rat(0), Rat(0)}};
    for (int i = rng.range(2, 6); i > 0; --i) p.push_back({Rat(rng.range(0, 9)), Rat(rng.range(0, 9))});
    Bargain d{Rat(0), Rat(0)};
    auto nb = nash_bargain(p, d);
    // Sampled mixtures never beat the Nash product, the ratio condition or the
    // equal-gain level.
    auto ks = kalai_smorodinsky(p, d), eg = egalitarian(p, d);
    Rat mx, my;
    for (const auto& z : p) {
      mx = std::max(mx, z.x);
      my = std::max(my, z.y);
    }
    if (mx.is_zero() || my.is_zero()) continue;
    for (const auto& a : p)
      for (const auto& b : p)
        for (int t = 0; t <= 8; ++t) {
          Rat w(Int(t), Int(8));
          Bargain z{a.x + (b.x - a.x) * w, a.y + (b.y - a.y) * w};
          CHECK(z.x * z.y <= nb.x * nb.y);
          CHECK(std::min(z.x / mx, z.y / my) <= std::min(ks.x / mx, ks.y / my));
          CHECK(std::min(z.x, z.y) <= std::min(eg.x, eg.y));
        }
  }
}

Prefs random_prefs(Rng& rng, int a, int b, bool partial) {
  Prefs p;
  for (int i = 0; i < a; ++i) {
    std::vector<int> l(static_cast<size_t>(b));
    std::iota(l.begin(), l.end(), 0);
    rng.shuffle(l);
    if (partial) l.resize(size_t(rng.range(0, b)));
    p.push_back(l);
  }
  return p;
}

void test_matching() {
  Rng rng(43);
  long stable_total = 0;
  for (int it = 0; it < cases(3000); ++it) {
    int n = rng.range(1, 5), m = rng.range(1, 5);
    bool partial = rng.below(2);
    if (!partial) m = n;
    Prefs a = random_prefs(rng, n, m, partial), b = random_prefs(rng, m, n, partial);
    auto gs = gale_shapley(a, b);
    CHECK(is_stable(a, b, gs));
    // Every stable matching, by enumeration.
    std::vector<std::vector<int>> all;
    std::vector<int> cur(size_t(n), -1);
    std::vector<char> used(size_t(m), 0);
    auto rec = [&](auto&& self, int i) -> void {
      if (i == n) {
        if (is_stable(a, b, cur)) all.push_back(cur);
        return;
      }
      cur[size_t(i)] = -1;
      self(self, i + 1);
      for (int j = 0; j < m; ++j) {
        if (used[size_t(j)]) continue;
        used[size_t(j)] = 1;
        cur[size_t(i)] = j;
        self(self, i + 1);
        used[size_t(j)] = 0;
      }
      cur[size_t(i)] = -1;
    };
    rec(rec, 0);
    stable_total += long(all.size());
    CHECK(std::find(all.begin(), all.end(), gs) != all.end());
    auto rank = [&](int i, int j) {
      auto& l = a[size_t(i)];
      return j < 0 ? long(l.size()) : std::find(l.begin(), l.end(), j) - l.begin();
    };
    for (const auto& s : all)
      for (int i = 0; i < n; ++i) {
        CHECK(rank(i, gs[size_t(i)]) <= rank(i, s[size_t(i)]));      // proposer-optimal
        CHECK((s[size_t(i)] < 0) == (gs[size_t(i)] < 0));            // rural hospitals
      }
    // Receiver-proposing gives the proposer-worst stable matching.
    auto inv = gale_shapley(b, a);
    for (const auto& s : all)
      for (int j = 0; j < m; ++j)
        if (inv[size_t(j)] >= 0) CHECK(rank(inv[size_t(j)], j) >= rank(inv[size_t(j)], s[size_t(inv[size_t(j)])]));
  }
  // Roommates against enumeration of all perfect matchings.
  int yes = 0, no = 0;
  for (int it = 0; it < cases(4000); ++it) {
    int n = rng.below(2) ? 4 : 6;
    Prefs p;
    for (int i = 0; i < n; ++i) {
      std::vector<int> l;
      for (int j = 0; j < n; ++j)
        if (j != i) l.push_back(j);
      rng.shuffle(l);
      p.push_back(l);
    }
    bool exists = false;
    std::vector<int> m(size_t(n), -1);
    auto rec = [&](auto&& self) -> void {
      int i = 0;
      while (i < n && m[size_t(i)] >= 0) ++i;
      if (i == n) {
        exists = exists || roommates_stable(p, m);
        return;
      }
      for (int j = i + 1; j < n; ++j) {
        if (m[size_t(j)] >= 0) continue;
        m[size_t(i)] = j;
        m[size_t(j)] = i;
        self(self);
        m[size_t(i)] = m[size_t(j)] = -1;
      }
    };
    rec(rec);
    auto r = stable_roommates(p);
    CHECK(r.has_value() == exists);
    if (r) CHECK(roommates_stable(p, *r));
    (exists ? yes : no)++;
  }
  std::printf("  matching: %ld stable matchings enumerated; roommates solvable %d, unsolvable %d\n", stable_total, yes, no);
  // Top trading cycles: in the core, and nobody gains by misreporting.
  for (int it = 0; it < cases(500); ++it) {
    int n = rng.range(2, 4);
    Prefs p = random_prefs(rng, n, n, false);
    auto got = top_trading_cycles(p);
    auto rank = [&](const Prefs& pr, int i, int h) { return std::find(pr[size_t(i)].begin(), pr[size_t(i)].end(), h) - pr[size_t(i)].begin(); };
    for (unsigned s = 1; s < (1u << n); ++s) {  // no coalition can do strictly better with its own houses
      std::vector<int> mem;
      for (int i = 0; i < n; ++i)
        if (s >> i & 1) mem.push_back(i);
      auto perm = mem;
      do {
        bool weak = true, strict = false;
        for (size_t k = 0; k < mem.size(); ++k) {
          auto d = rank(p, mem[k], perm[k]) - rank(p, mem[k], got[size_t(mem[k])]);
          weak = weak && d <= 0;
          strict = strict || d < 0;
        }
        CHECK(!(weak && strict));
      } while (std::next_permutation(perm.begin(), perm.end()));
    }
    Prefs lie = p;
    std::vector<int> perm(static_cast<size_t>(n));
    std::iota(perm.begin(), perm.end(), 0);
    do {
      lie[0] = perm;
      CHECK(rank(p, 0, top_trading_cycles(lie)[0]) >= rank(p, 0, got[0]));
    } while (std::next_permutation(perm.begin(), perm.end()));
  }
}

void test_voting() {
  // 3 voters, Condorcet cycle.
  Ballots cyc{{0, 1, 2}, {1, 2, 0}, {2, 0, 1}};
  CHECK(!condorcet_winner(cyc, 3));
  Ballots ten;  // Tennessee: 42 M N C K, 26 N C K M, 15 C K N M, 17 K C N M
  for (int i = 0; i < 42; ++i) ten.push_back({0, 1, 2, 3});
  for (int i = 0; i < 26; ++i) ten.push_back({1, 2, 3, 0});
  for (int i = 0; i < 15; ++i) ten.push_back({2, 3, 1, 0});
  for (int i = 0; i < 17; ++i) ten.push_back({3, 2, 1, 0});
  CHECK(vote("plurality", ten, 4) == 0 && vote("borda", ten, 4) == 1 && vote("copeland", ten, 4) == 1 && vote("runoff", ten, 4) == 3);
  CHECK(condorcet_winner(ten, 4) == 1);
  Rng rng(44);
  for (const auto& rule : voting_rules()) {
    int found = 0, n = cases(300);
    for (int it = 0; it < n; ++it) {
      Ballots b = random_prefs(rng, rng.range(3, 6), 3, false);
      auto m = find_manipulation(rule, b, 3);
      if (m) {
        ++found;
        Ballots t = b;
        t[size_t(m->voter)] = m->ballot;
        CHECK(vote(rule, b, 3) == m->before && vote(rule, t, 3) == m->after && m->before != m->after);
        auto& r = b[size_t(m->voter)];
        CHECK(std::find(r.begin(), r.end(), m->after) < std::find(r.begin(), r.end(), m->before));
      }
      auto cw = condorcet_winner(b, 3);
      if (cw && rule == "copeland") CHECK(vote(rule, b, 3) == *cw);
    }
    CHECK(found > 0 || n < 100);  // Gibbard-Satterthwaite: every rule here can be manipulated
    std::printf("  voting: %-9s manipulable in %d of %d random profiles\n", rule.c_str(), found, n);
    for (int it = 0; it < 50; ++it) CHECK(!find_manipulation(rule, random_prefs(rng, 3, 2, false), 2));  // two candidates: never
  }
}

void test_auctions() {
  for (int n : {2, 3, 5, 10})
    for (double k : {0.5, 1.0, 2.0, 3.5}) {
      auto s = auction_revenue(n, k);
      CHECK_NEAR(s.first_price, s.closed_form, 1e-5);
      CHECK_NEAR(s.second_price, s.closed_form, 1e-5);
      CHECK_NEAR(s.all_pay, s.closed_form, 1e-5);
      CHECK(s.optimal_revenue >= s.closed_form - 1e-9);
      CHECK_NEAR(s.optimal_reserve, std::pow(1 / (k + 1), 1 / k), 1e-9);
      CHECK(first_price_regret(n, k, 60) < 1e-9);
    }
  CHECK_NEAR(first_price_bid(3, 1, 0.9), 0.6, 1e-12);
  auto u = auction_revenue(2, 1);
  CHECK_NEAR(u.optimal_revenue, 5.0 / 12, 1e-9);
  Rng rng(45);
  for (int it = 0; it < cases(300); ++it) {
    int n = rng.range(2, 3), items = rng.range(1, 3);
    size_t full = size_t(1) << items;
    auto bid = [&] {
      RVec v(full);
      for (size_t s = 1; s < full; ++s) v[s] = Rat(rng.range(0, 12));
      return v;
    };
    RMat vals;
    for (int i = 0; i < n; ++i) vals.push_back(bid());
    auto r = vcg(vals, items);
    // Welfare against enumerating every assignment.
    Rat best;
    long combos = 1;
    for (int k = 0; k < items; ++k) combos *= n + 1;
    for (long c = 0; c < combos; ++c) {
      std::vector<size_t> b(size_t(n) + 1, 0);
      long x = c;
      for (int k = 0; k < items; ++k, x /= n + 1) b[size_t(x % (n + 1))] |= size_t(1) << k;
      Rat w;
      for (int i = 0; i < n; ++i) w += vals[size_t(i)][b[size_t(i)]];
      best = std::max(best, w);
    }
    CHECK(best == r.welfare);
    for (int i = 0; i < n; ++i) {
      CHECK(r.pay[size_t(i)].sign() >= 0);
      CHECK(r.utility[size_t(i)].sign() >= 0);
      for (int t = 0; t < 5; ++t) {  // truthful bidding is dominant
        RMat lie = vals;
        lie[size_t(i)] = bid();
        auto z = vcg(lie, items);
        size_t b = 0;
        for (int k = 0; k < items; ++k)
          if (z.owner[size_t(k)] == i) b |= size_t(1) << k;
        CHECK(vals[size_t(i)][b] - z.pay[size_t(i)] <= r.utility[size_t(i)]);
      }
    }
  }
}

void test_dynamics() {
  Rng rng(46);
  auto mk = [&](int m, int n) {
    Bimatrix g{RMat(size_t(m), RVec(size_t(n))), RMat(size_t(m), RVec(size_t(n)))};
    for (auto* x : {&g.a, &g.b})
      for (auto& r : *x)
        for (auto& v : r) v = Rat(rng.range(-5, 5));
    return g;
  };
  // Zero-sum replicator keeps the cross-entropy to the equilibrium constant.
  Bimatrix rps;
  rps.a = {{Rat(0), Rat(-1), Rat(1)}, {Rat(1), Rat(0), Rat(-1)}, {Rat(-1), Rat(1), Rat(0)}};
  rps.b = {{Rat(0), Rat(1), Rat(-1)}, {Rat(-1), Rat(0), Rat(1)}, {Rat(1), Rat(-1), Rat(0)}};
  auto o = replicator(rps, {0.5, 0.3, 0.2}, {0.2, 0.5, 0.3}, 0.01, 5000, 100);
  auto H = [](const std::vector<double>& x, const std::vector<double>& y) {
    double h = 0;
    for (size_t i = 0; i < 3; ++i) h += std::log(x[i]) + std::log(y[i]);
    return h;
  };
  for (size_t t = 0; t < o.x.size(); ++t) CHECK_NEAR(H(o.x[t], o.y[t]), H(o.x[0], o.y[0]), 1e-6);
  for (int it = 0; it < cases(300); ++it) {
    Bimatrix g = mk(3, 3);
    auto nf = to_normal(g);
    auto gr = best_response_graph(nf);
    std::set<int> single;
    for (const auto& s : gr.sinks)
      if (s.size() == 1 && gr.edges[size_t(s[0])].empty()) single.insert(s[0]);
    std::set<int> ne;
    for (const auto& p : pure_nash(nf)) ne.insert(int(nf.index(p)));
    CHECK(single == ne);
    CHECK(!gr.sinks.empty());
    auto e = regret_matching(nf, RegretRule::External, 1500);
    auto h = regret_matching(nf, RegretRule::Hedge, 1500);
    auto i = regret_matching(nf, RegretRule::Internal, 1500);
    CHECK(e.max_external_regret <= e.bound + 1e-9);
    CHECK(h.max_external_regret <= h.bound + 1e-9);
    CHECK(i.max_internal_regret <= 0.4);
    // Coarse correlated regret of the joint play, recomputed from scratch.
    double worst = 0;
    for (size_t p = 0; p < 2; ++p)
      for (int a = 0; a < 3; ++a) {
        double g0 = 0;
        for (size_t c = 0; c < 9; ++c) {
          auto pr = nf.profile(c);
          pr[p] = a;
          g0 += e.joint[c] * (nf.pay[p][nf.index(pr)] - nf.pay[p][c]).to_double();
        }
        worst = std::max(worst, g0);
      }
    CHECK_NEAR(worst, e.max_external_regret, 1e-9);
    auto ar = alpha_rank(nf, 2.0, 20);
    double tot = 0;
    for (double x : ar) {
      CHECK(x >= -1e-12);
      tot += x;
    }
    CHECK_NEAR(tot, 1, 1e-9);
  }
  // Alpha-rank on a game with one strict dominant profile concentrates there.
  Bimatrix pd;
  pd.a = {{Rat(3), Rat(0)}, {Rat(5), Rat(1)}};
  pd.b = {{Rat(3), Rat(5)}, {Rat(0), Rat(1)}};
  CHECK(alpha_rank(to_normal(pd), 10, 50)[3] > 0.99);
  // On rock-paper-scissors every profile is equally ranked within its orbit.
  auto ar = alpha_rank(to_normal(rps), 1, 10);
  CHECK_NEAR(ar[0], ar[4], 1e-9);
  CHECK_NEAR(ar[1], ar[5], 1e-9);
  // Fictitious play in zero-sum games approaches the value.
  for (int it = 0; it < cases(40); ++it) {
    Bimatrix g = mk(3, 4);
    for (size_t i = 0; i < 3; ++i)
      for (size_t j = 0; j < 4; ++j) g.b[i][j] = -g.a[i][j];
    auto p = fictitious_play(g, 2000);
    Rat lo, hi;
    for (size_t j = 0; j < 4; ++j) {
      Rat v;
      for (size_t i = 0; i < 3; ++i) v += p.x[i] * g.a[i][j];
      if (j == 0 || v < lo) lo = v;
    }
    for (size_t i = 0; i < 3; ++i) {
      Rat v;
      for (size_t j = 0; j < 4; ++j) v += g.a[i][j] * p.y[j];
      if (i == 0 || v > hi) hi = v;
    }
    Rat val = solve_zero_sum(g.a).value;
    CHECK(lo <= val && val <= hi);
    CHECK((hi - lo).to_double() < 0.5);
  }
  // PSRO reaches the exact sequence-form value.
  for (const char* name : {"kuhn", "fleuret", "blotto"}) {
    Game g = lang::load_file(std::string("games/") + name + ".fw");
    auto p = psro(g, 80);
    CHECK_MSG(p.converged, std::string("psro on ") + name);
    CHECK(p.steps.back().value == solve_sequence_form(g).value);
    std::printf("  psro %-8s converged after %zu rounds, %zux%zu policies\n", name, p.steps.size(), p.steps.back().rows, p.steps.back().cols);
  }
}

}  // namespace

int main(int argc, char** argv) {
  init(argc, argv);
  test_tu();
  test_bargaining();
  test_matching();
  test_voting();
  test_auctions();
  test_dynamics();
  return report("social");
}
