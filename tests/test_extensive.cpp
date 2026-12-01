// Exact sequence-form values are the oracle for every iterative method.
#include <chrono>
#include <set>

#include "check.hpp"
#include "efg/solvers.hpp"
#include "lang/compile.hpp"
using namespace fw;

namespace {

Game load(const std::string& name, std::map<std::string, Rat> params = {}) {
  lang::Options o;
  o.params = std::move(params);
  return lang::load_file("games/" + name + ".fw", o);
}
double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void known(const char* name, std::map<std::string, Rat> p, const char* value) {
  double t = now();
  Game g = load(name, std::move(p));
  auto e = solve_sequence_form(g);
  auto r = solve_symmetry_reduced(g);
  std::printf("  %-12s %6zu nodes %5zu infosets value %-9s lp %zux%zu, %ld pivots; classes %zu+%zu of %zu+%zu; %.2fs\n", name,
              g.nodes.size(), g.infos.size(), e.value.str().c_str(), e.rows, e.cols, e.pivots, r.classes0, r.classes1, r.seqs0, r.seqs1,
              now() - t);
  CHECK(e.certified);
  CHECK(r.certified);
  CHECK(e.value == r.value);
  CHECK(nash_conv_exact(g, e.strategy).is_zero());
  CHECK(nash_conv_exact(g, r.strategy).is_zero());
  if (value) CHECK_MSG(e.value == Rat::parse(value), std::string(name) + " value " + e.value.str());
}

// Random zero-sum or general games with perfect recall, written as a DSL-free
// tree so that the solvers are tested on shapes no sample file has.
struct RandomTree {
  Rng& rng;
  Game g;
  int np;
  std::map<std::vector<int>, int> infos;
  int cap;
  void grow(int parent, int act, std::vector<std::vector<int>> hist, int depth) {
    Node n;
    n.parent = parent;
    n.parent_act = act;
    g.nodes.push_back(n);
    int id = int(g.nodes.size()) - 1;
    if (parent >= 0) g.child[size_t(g.nodes[size_t(parent)].first + act)] = id;
    if (depth == 0 || int(g.nodes.size()) > cap || (depth < 3 && rng.below(5) == 0)) {
      g.nodes[size_t(id)].pay = int(g.pay.size());
      Rat tot;
      for (int p = 0; p < np; ++p) {
        Rat v(rng.range(-6, 6));
        if (p + 1 == np && np == 2 && zero) v = -tot;
        tot += v;
        g.pay.push_back(v);
      }
      return;
    }
    bool chance = rng.below(4) == 0;
    int k = rng.range(2, 3), who = int(rng.below(uint64_t(np)));
    int info = -1;
    if (!chance) {
      // The information set is the player's own history plus a coarse signal.
      auto key = hist[size_t(who)];
      key.push_back(1000 + who);
      key.push_back(depth);
      auto it = infos.find(key);
      if (it == infos.end()) {
        Infoset is;
        is.player = who;
        is.label = "i" + std::to_string(g.infos.size());
        for (int a = 0; a < k; ++a) is.actions.push_back(std::string(1, char('a' + a)));
        it = infos.emplace(key, int(g.infos.size())).first;
        g.infos.push_back(is);
      }
      info = it->second;
      k = g.infos[size_t(info)].size();
    }
    Node& nd = g.nodes[size_t(id)];
    nd.player = chance ? kChance : who;
    nd.info = info;
    nd.first = int(g.child.size());
    nd.count = k;
    int first = nd.first;
    g.child.resize(size_t(first + k), -1);
    g.prob.resize(size_t(first + k));
    g.edge.resize(size_t(first + k));
    std::vector<int> w;
    int tot = 0;
    for (int a = 0; a < k; ++a) {
      w.push_back(rng.range(1, 4));
      tot += w.back();
    }
    for (int a = 0; a < k; ++a) {
      if (chance) g.prob[size_t(first + a)] = Rat(Int(w[size_t(a)]), Int(tot));
      auto h = hist;
      if (chance) {
        size_t seer = size_t(rng.below(uint64_t(np)));
        h[seer].push_back(100 + a);
      } else {
        h[size_t(who)].push_back(info * 10 + 10000 + a);
        for (int p = 0; p < np; ++p)
          if (p != who && reveal) h[size_t(p)].push_back(200 + a);
      }
      grow(id, a, h, depth - 1);
    }
  }
  bool zero = true, reveal = false;
  static Game make(Rng& rng, int np, bool zero, int depth, int cap) {
    RandomTree t{rng, {}, np, {}, cap};
    t.zero = zero;
    t.reveal = rng.below(2) == 0;
    for (int p = 0; p < np; ++p) t.g.players.push_back("P" + std::to_string(p));
    t.grow(-1, -1, std::vector<std::vector<int>>(size_t(np)), depth);
    t.g.finish();
    return t.g;
  }
};

RVec random_strategy(const Game& g, Rng& rng) {  // small denominators, some zeros
  RVec s(static_cast<size_t>(g.strategy_size));
  for (const auto& i : g.infos) {
    int tot = 0;
    std::vector<int> w;
    for (int a = 0; a < i.size(); ++a) tot += w.emplace_back(rng.range(0, 3));
    for (int a = 0; a < i.size(); ++a)
      s[size_t(i.offset + a)] = tot ? Rat(Int(w[size_t(a)]), Int(tot)) : Rat(Int(1), Int(i.size()));
  }
  return s;
}

void test_best_response() {
  // Against full enumeration of reduced pure strategies, in exact arithmetic.
  Rng rng(11);
  long games = 0, pures = 0;
  for (int it = 0; it < cases(4000); ++it) {
    int np = rng.range(1, 3);
    bool zero = np == 2 && rng.below(2);
    int depth = rng.range(2, 5);
    Game g = RandomTree::make(rng, np, zero, depth, 60);
    if (!check_perfect_recall(g).perfect) continue;
    RVec s = random_strategy(g, rng);
    for (int p = 0; p < np; ++p) {
      PureStrategies ps;
      try {
        ps = pure_strategies(g, p, 300);
      } catch (const std::runtime_error&) {
        continue;
      }
      Rat best;
      bool first = true;
      for (const auto& c : ps.choice) {
        Rat v = pure_value(g, s, p, c);
        if (first || v > best) best = v;
        first = false;
      }
      CHECK(best == best_response_value_exact(g, s, p));
      ++games;
      pures += long(ps.choice.size());
    }
  }
  std::printf("  best responses: %ld problems against %ld enumerated pure strategies\n", games, pures);
}

void test_random_exact() {
  Rng rng(5);
  int solved = 0, matched = 0;
  for (int it = 0; it < cases(1500); ++it) {
    Game g = RandomTree::make(rng, 2, true, rng.range(2, 6), 120);
    if (g.infos.empty() || !check_perfect_recall(g).perfect) continue;
    auto e = solve_sequence_form(g);
    auto r = solve_symmetry_reduced(g);
    CHECK(e.certified);
    CHECK(r.certified);
    CHECK(e.value == r.value);
    ++solved;
    auto mp = mirror_prox(g, 30);
    CHECK_MSG(mp.gap <= mp.bound + 1e-9, "mirror prox gap " + std::to_string(mp.gap) + " above its bound " + std::to_string(mp.bound));
    Cfr c(g, CfrOptions{CfrOptions::Vanilla, false, 1.5, 0, 2, {}});
    c.run(30);
    double nc = nash_conv(g, c.average());
    CHECK(nc <= (c.regret_bound(0) + c.regret_bound(1)) / 30 + 1e-9);
    CHECK(nc <= cfr_bound(g, 30) + 1e-9);
    // The strategic form is a fully separate route to the value.
    try {
      NormalForm f = reduced_normal_form(g, 3000);
      RMat a(size_t(f.sizes[0]), RVec(size_t(f.sizes[1])));
      for (size_t i = 0; i < a.size(); ++i)
        for (size_t j = 0; j < a[0].size(); ++j) a[i][j] = f.pay[0][i * a[0].size() + j];
      auto z = solve_zero_sum(a);
      CHECK(z.certified);
      CHECK(z.value == e.value);
      ++matched;
    } catch (const std::runtime_error&) {
    }
  }
  std::printf("  random trees: %d exact solves, %d matched against the strategic-form program\n", solved, matched);
}

void test_iterative(const char* name, std::map<std::string, Rat> p) {
  Game g = load(name, std::move(p));
  double exact = solve_sequence_form(g).value.to_double();
  struct Row {
    const char* label;
    CfrOptions o;
    int iters;
    double target;
  };
  auto opt = [](CfrOptions::Variant v, bool alt) {
    CfrOptions o;
    o.variant = v;
    o.alternating = alt;
    return o;
  };
  double range = g.payoff_range();
  Row rows[] = {{"cfr", opt(CfrOptions::Vanilla, false), 2000, 0.03},      {"cfr alternating", opt(CfrOptions::Vanilla, true), 2000, 0.03},
                {"cfr+", opt(CfrOptions::Plus, true), 1000, 0.01},         {"linear", opt(CfrOptions::Linear, true), 2000, 0.02},
                {"discounted", opt(CfrOptions::Discounted, true), 1000, 0.01}, {"predictive+", opt(CfrOptions::Predictive, true), 1000, 0.01}};
  for (auto& r : rows) {
    Cfr c(g, r.o);
    int half = r.iters / 4;
    c.run(half);
    double early = nash_conv(g, c.average());
    c.run(r.iters - half);
    Strategy s = c.average();
    double nc = nash_conv(g, s), v = expected_values(g, s)[0];
    std::printf("  %-11s %-16s T=%d  NashConv %.2e (bound %.2e)  value gap %.2e\n", name, r.label, r.iters, nc, cfr_bound(g, r.iters),
                std::fabs(v - exact));
    CHECK(nc >= -1e-9);
    CHECK_MSG(nc <= r.target * range, std::string(name) + " " + r.label + " NashConv " + std::to_string(nc));
    CHECK(nc <= early + 1e-9 || nc < 1e-6 * range);
    CHECK(std::fabs(v - exact) <= nc + 1e-9);
    CHECK(nc <= cfr_bound(g, r.iters));
    if (r.o.variant == CfrOptions::Vanilla && !r.o.alternating) {
      // Data-dependent bound: total regret is at most the summed positive
      // immediate counterfactual regrets.
      double b = (c.regret_bound(0) + c.regret_bound(1)) / r.iters;
      CHECK(nc <= b + 1e-9);
    }
  }
  struct Mc {
    const char* label;
    McOptions o;
    long iters;
    double target;
  };
  auto mc = [](McOptions::Scheme s, bool b) {
    McOptions o;
    o.scheme = s;
    o.baseline = b;
    o.seed = 7;
    return o;
  };
  Mc ms[] = {{"external", mc(McOptions::External, false), 60000, 0.05},
             {"outcome", mc(McOptions::Outcome, false), 200000, 0.15},
             {"outcome+baseline", mc(McOptions::Outcome, true), 200000, 0.12},
             {"chance", mc(McOptions::Chance, false), 10000, 0.08}};
  double var[2] = {0, 0};
  for (auto& m : ms) {
    Mccfr c(g, m.o);
    c.run(m.iters);
    double nc = nash_conv(g, c.average());
    std::printf("  %-11s %-16s T=%ld  NashConv %.2e  root variance %.3f\n", name, m.label, m.iters, nc, c.root_variance());
    CHECK_MSG(nc <= m.target * range, std::string(name) + " " + m.label + " " + std::to_string(nc));
    if (m.o.scheme == McOptions::Outcome) var[m.o.baseline] = c.root_variance();
  }
  CHECK_MSG(var[1] < var[0], "baselines reduce the variance of the sampled root value");
  Strategy fp = fictitious_play(g, 1000);
  double f = nash_conv(g, fp);
  auto mp = mirror_prox(g, 600);
  std::printf("  %-11s fictitious play T=1000 NashConv %.2e; mirror prox T=600 NashConv %.2e (certified bound %.2e)\n", name, f, mp.gap, mp.bound);
  CHECK(f < 0.12 * range);
  CHECK(mp.gap <= mp.bound + 1e-9);
  CHECK(mp.gap < 0.03 * range);
}

void test_nfsp() {
  Game g = load("kuhn");
  double u = nash_conv(g, uniform_strategy(g)), n = nash_conv(g, tabular_nfsp(g, 400000, 3));
  std::printf("  tabular self-play on kuhn: NashConv %.3f from %.3f\n", n, u);
  CHECK(n < 0.25);
  CHECK(tabular_nfsp(g, 2000, 9) == tabular_nfsp(g, 2000, 9));
}

void test_resolving() {
  struct Case {
    const char* game;
    int depth;
  };
  int better = 0, worse_unsafe = 0, total = 0;
  for (Case c : {Case{"kuhn", 3}, Case{"fleuret", 3}, Case{"leduc_toy", 3}}) {
    Game g = load(c.game);
    auto exact = solve_sequence_form(g);
    for (int resolver = 0; resolver < 2; ++resolver) {
      auto subs = find_subgames(g, c.depth, resolver);
      CHECK(!subs.empty());
      Cfr cfr(g);
      cfr.run(6);
      std::vector<RVec> blues{to_exact(g, uniform_strategy(g)), to_exact(g, cfr.average())};
      // Keep exact arithmetic small: round the blueprint to 1/1000.
      for (auto& b : blues)
        for (const auto& is : g.infos) {
          Rat left(1);
          for (int a = 0; a + 1 < is.size(); ++a) {
            Rat& x = b[size_t(is.offset + a)];
            x = Rat(Int(static_cast<long long>(x.to_double() * 1000)), Int(1000));
            left -= x;
          }
          b[size_t(is.offset + is.size() - 1)] = left;
        }
      for (const auto& blue : blues) {
        Rat base = best_response_value_exact(g, blue, 1 - resolver);
        RVec safe = blue, loose = blue;
        for (const auto& sg : subs) {
          safe = resolve_subgame(g, safe, sg, resolver, true);
          loose = resolve_subgame(g, loose, sg, resolver, false);
        }
        Rat after = best_response_value_exact(g, safe, 1 - resolver);
        Rat un = best_response_value_exact(g, loose, 1 - resolver);
        CHECK_MSG(after <= base, "safe re-solving never helps the opponent");
        better += after < base;
        worse_unsafe += un > base;
        ++total;
      }
      // Re-solving an equilibrium keeps it an equilibrium strategy.
      RVec e = exact.strategy;
      for (const auto& sg : subs) e = resolve_subgame(g, e, sg, resolver, true);
      Rat v = best_response_value_exact(g, e, 1 - resolver);
      CHECK(v == (resolver == 0 ? -exact.value : exact.value));
    }
  }
  std::printf("  safe re-solving: improved %d of %d, never worse; unsafe was worse %d times\n", better, total, worse_unsafe);
  CHECK(better > 0);
}

void test_abstraction() {
  Game g = load("leduc_toy", {{"ranks", Rat(3)}});
  double last = 1e9;
  for (int k : {1, 2, 4, 1000}) {
    CfrOptions o;
    o.bucket = cluster_infosets(g, k);
    Cfr c(g, o);
    c.run(400);
    double nc = nash_conv(g, c.average());
    std::set<int> used(o.bucket.begin(), o.bucket.end());
    std::printf("  clustering leduc_toy(3): %zu of %zu infosets kept apart, NashConv %.4f\n", used.size(), g.infos.size(), nc);
    if (k == 1000) CHECK(nc < last + 0.5);
    last = nc;
  }
  CfrOptions id;
  for (size_t i = 0; i < g.infos.size(); ++i) id.bucket.push_back(int(i));
  Cfr a(g, id), b(g);
  a.run(300);
  b.run(300);
  CHECK(nash_conv(g, a.average()) < 0.05 * g.payoff_range());
  CHECK(nash_conv(g, b.average()) < 0.02 * g.payoff_range());
  Strategy s = b.average();
  Strategy pure = purify(g, s, 1.0);
  for (const auto& is : g.infos) {
    double tot = 0;
    for (int x = 0; x < is.size(); ++x) {
      double v = pure[size_t(is.offset + x)];
      CHECK(v == 0 || v == 1);
      tot += v;
    }
    CHECK(tot == 1);
  }
  CHECK(nash_conv(g, purify(g, s, 0.0)) <= nash_conv(g, s) + 1e-9);
}

void test_sequential() {
  Game g = load("signal");
  auto prof = [&](bool beer_pool, Rat duel_beer, Rat duel_quiche) {
    RVec s(static_cast<size_t>(g.strategy_size));
    for (const auto& i : g.infos) {
      if (i.player == 0) {
        s[size_t(i.offset + (beer_pool ? 0 : 1))] = Rat(1);
      } else {
        Rat d = i.label.find("beer") != std::string::npos ? duel_beer : duel_quiche;
        s[size_t(i.offset)] = d;
        s[size_t(i.offset + 1)] = Rat(1) - d;
      }
    }
    return s;
  };
  // Both pooling outcomes are sequential; they differ only by the intuitive
  // criterion, which this checker does not apply.
  CHECK(check_sequential(g, prof(true, Rat(0), Rat(1))).verdict == SequentialReport::Yes);
  CHECK(check_sequential(g, prof(false, Rat(1), Rat(0))).verdict == SequentialReport::Yes);
  CHECK(check_sequential(g, prof(true, Rat(1), Rat(0))).verdict == SequentialReport::No);
  // Selten's chain-store stage: "fight" is Nash but not sequential.
  Game h = lang::compile(R"(game "Entry" for In, Out;
let e = choose In from [:enter, :stay];
if e == :stay { end 0, 2; }
let r = choose Out from [:fight, :share];
if r == :fight { end -1, -1; }
end 1, 1;)");
  auto bad = check_sequential(h, {Rat(0), Rat(1), Rat(1), Rat(0)});
  CHECK(bad.verdict == SequentialReport::No);
  CHECK(bad.why.find("Out") != std::string::npos);
  CHECK(nash_conv_exact(h, {Rat(0), Rat(1), Rat(1), Rat(0)}).is_zero());
  CHECK(check_sequential(h, {Rat(1), Rat(0), Rat(0), Rat(1)}).verdict == SequentialReport::Yes);
}

void test_recall() {
  Game g = load("absent_driver");
  auto r = check_perfect_recall(g);
  CHECK(!r.perfect);
  CHECK(r.why.find("Driver forgets") != std::string::npos);
  THROWS(nash_conv(g, uniform_strategy(g)), "perfect recall required");
  THROWS(solve_sequence_form(load("couriers")), "two-player zero-sum");
  // p(4(1-p)) + p^2: value at the planning optimum p = 2/3 is 4/3.
  CHECK(expected_values_exact(g, {Rat(Int(1), Int(3)), Rat(Int(2), Int(3))})[0] == Rat(Int(4), Int(3)));
  // General-sum, three players: regret averages reach a coarse correlated
  // equilibrium of the strategic form; here pure play is stable.
  Game c = load("couriers");
  CHECK(!pure_nash(reduced_normal_form(c)).empty());
}

}  // namespace

int main(int argc, char** argv) {
  init(argc, argv);
  known("pennies", {}, "0");
  known("kuhn", {}, "-1/18");
  known("kuhn", {{"n", Rat(5)}}, nullptr);
  known("liars_dice", {}, nullptr);
  known("blotto", {}, "0");
  known("leduc_toy", {}, nullptr);
  known("fleuret", {}, nullptr);
  known("lanterns", {}, nullptr);
  known("footbridge", {}, nullptr);
  known("goofspiel", {}, "0");
  known("goofspiel", {{"hidden", Rat(1)}}, "0");
  test_recall();
  test_best_response();
  test_random_exact();
  test_iterative("kuhn", {});
  test_iterative("fleuret", {});
  test_iterative("leduc_toy", {});
  test_iterative("lanterns", {});
  test_nfsp();
  test_resolving();
  test_abstraction();
  test_sequential();
  return report("extensive");
}
