// solve, exploit, analyse, play, tree
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>

#include "cli/cli.hpp"
#include "cli/svg.hpp"
#include "dyn/dynamics.hpp"
#include "efg/solvers.hpp"
#include "lang/compile.hpp"
#include "pi/search.hpp"

namespace fw::cli {
namespace {

Strategy to_double(const RVec& s) {
  Strategy d;
  for (const auto& v : s) d.push_back(v.to_double());
  return d;
}
Json profile_json(const Profile& p) { return Json::object().set("row", p.x).set("column", p.y); }
bool ends_with(const std::string& s, const char* t) {
  std::string u = t;
  return s.size() >= u.size() && s.compare(s.size() - u.size(), u.size(), u) == 0;
}

}  // namespace

int cmd_solve(Args& a) {
  Game g = load_game(a);
  std::string method = a.get("method", g.zero_sum() && check_perfect_recall(g).perfect ? "lp" : "cfr+");
  long iters = a.integer("iters", 1000, 1, 100000000);
  uint64_t seed = uint64_t(a.integer("seed", 1, 0, 1000000000));
  long clusters = a.integer("clusters", 4, 1, 100000);
  auto svg = a.get("svg"), tree = a.get("tree"), save = a.get("save");
  a.finish();
  if (g.infos.empty()) throw std::runtime_error("the game has no decisions");
  Json out = Json::object();
  out.set("game", g.name).set("method", method).set("nodes", g.nodes.size()).set("infosets", g.infos.size());
  Strategy s = uniform_strategy(g);
  std::vector<std::pair<double, double>> curve;
  // Runs `step(n)` up to a geometric schedule of totals and records NashConv.
  auto trace = [&](auto step, auto avg) {
    long done = 0;
    for (long target = 1; done < iters; target = std::max(target + 1, long(double(target) * 1.5))) {
      long n = std::min(target, iters);
      step(n - done);
      done = n;
      if (svg) curve.push_back({double(done), nash_conv(g, avg())});
    }
    s = avg();
  };
  auto cfr = [&](CfrOptions::Variant v) {
    CfrOptions o;
    o.variant = v;
    Cfr c(g, o);
    trace([&](long n) { c.run(int(n)); }, [&] { return c.average(); });
    if (v == CfrOptions::Vanilla) out.set("bound", cfr_bound(g, int(iters)));
  };
  auto mc = [&](McOptions::Scheme sc, bool base) {
    McOptions o;
    o.scheme = sc;
    o.baseline = base;
    o.seed = seed;
    Mccfr c(g, o);
    trace([&](long n) { c.run(n); }, [&] { return c.average(); });
    out.set("root_variance", c.root_variance());
  };
  if (method == "lp" || method == "reduced") {
    ExactSolution e;
    if (method == "lp") {
      e = solve_sequence_form(g);
    } else {
      auto r = solve_symmetry_reduced(g);
      out.set("sequences", Json::array().push(r.seqs0).push(r.seqs1)).set("classes", Json::array().push(r.classes0).push(r.classes1));
      e = r;
    }
    out.set("exact_value", e.value).set("certified", e.certified).set("pivots", e.pivots);
    s = to_double(e.strategy);
  } else if (method == "cfr") {
    cfr(CfrOptions::Vanilla);
  } else if (method == "cfr+") {
    cfr(CfrOptions::Plus);
  } else if (method == "linear") {
    cfr(CfrOptions::Linear);
  } else if (method == "dcfr") {
    cfr(CfrOptions::Discounted);
  } else if (method == "pcfr+") {
    cfr(CfrOptions::Predictive);
  } else if (method == "clustered") {
    CfrOptions o;
    o.bucket = cluster_infosets(g, int(clusters));
    Cfr c(g, o);
    trace([&](long n) { c.run(int(n)); }, [&] { return c.average(); });
    out.set("buckets", *std::max_element(o.bucket.begin(), o.bucket.end()) + 1);
  } else if (method == "external") {
    mc(McOptions::External, false);
  } else if (method == "outcome") {
    mc(McOptions::Outcome, false);
  } else if (method == "baseline") {
    mc(McOptions::Outcome, true);
  } else if (method == "chance") {
    mc(McOptions::Chance, false);
  } else if (method == "fp") {
    s = fictitious_play(g, int(iters), [&](int t, const Strategy& x) {
      if (svg && (t < 10 || t % 10 == 0)) curve.push_back({double(t), nash_conv(g, x)});
    });
  } else if (method == "nfsp") {
    s = tabular_nfsp(g, iters, seed);
  } else if (method == "mirror") {
    auto m = mirror_prox(g, int(iters));
    s = m.strategy;
    out.set("bound", m.bound);
  } else if (method == "psro") {
    auto p = psro(g, int(std::min(iters, 500l)));
    s = p.strategy;
    Json steps = Json::array();
    for (const auto& x : p.steps) {
      steps.push(Json::object().set("rows", x.rows).set("columns", x.cols).set("value", x.value).set("nash_conv", x.nash_conv));
      curve.push_back({double(steps.items().size()), x.nash_conv});
    }
    out.set("converged", p.converged).set("steps", steps);
  } else if (method == "backward") {
    auto b = backward_induction(g);
    std::fill(s.begin(), s.end(), 0.0);
    for (size_t i = 0; i < g.infos.size(); ++i) s[size_t(g.infos[i].offset + b.choice[i])] = 1;
    out.set("exact_values", b.value);
  } else {
    throw Usage("unknown method '" + method + "'");
  }
  out.set("values", expected_values(g, s));
  if (check_perfect_recall(g).perfect) {
    double nc = nash_conv(g, s);
    out.set("nash_conv", nc);
    if (g.zero_sum()) out.set("exploitability", nc / 2);
  }
  Json st = strategy_json(g, s);
  if (save) write_file(*save, Json::object().set("game", g.name).set("strategy", st).dump() + "\n");
  if (svg) write_file(*svg, svg::convergence(g.name + ", " + method, curve));
  if (tree) write_file(*tree, svg::tree(g, s));
  out.set("strategy", st);
  emit(out);
  return 0;
}

int cmd_exploit(Args& a) {
  Game g = load_game(a);
  auto file = a.get("strategy");
  if (!file) throw Usage("exploit needs --strategy FILE");
  auto pur = a.get("purify");
  double threshold = a.real("purify", 0);
  bool seq = a.flag("sequential");
  long depth = a.integer("resolve", -1, 0, 100000);
  std::string who = a.get("resolver", g.players[0]);
  a.finish();
  Strategy s = read_strategy(g, *file);
  if (pur) s = purify(g, s, threshold);
  RVec e = to_exact(g, s);
  auto v = expected_values_exact(g, e);
  Json out = Json::object(), brs = Json::array();
  out.set("game", g.name);
  Rat total;
  for (int p = 0; p < g.num_players(); ++p) {
    auto b = best_response(g, s, p);
    Rat bv = best_response_value_exact(g, e, p);
    total += bv - v[size_t(p)];
    Json plan = Json::object();
    for (size_t i = 0; i < g.infos.size(); ++i)
      if (g.infos[i].player == p && b.choice[i] >= 0) plan.set(g.infos[i].label, g.infos[i].actions[size_t(b.choice[i])]);
    brs.push(Json::object()
                 .set("player", g.players[size_t(p)])
                 .set("value", v[size_t(p)].to_double())
                 .set("best_response_value", bv.to_double())
                 .set("gain", (bv - v[size_t(p)]).to_double())
                 .set("best_response", plan));
  }
  out.set("players", brs).set("nash_conv", total.to_double());
  if (g.zero_sum()) out.set("exploitability", total.to_double() / 2);
  if (depth >= 0) {
    auto it = std::find(g.players.begin(), g.players.end(), who);
    if (it == g.players.end()) throw Usage("no player called '" + who + "'");
    if (!g.zero_sum()) throw std::runtime_error("re-solving needs a two-player zero-sum game");
    int me = int(it - g.players.begin());
    auto subs = find_subgames(g, int(depth), me);
    RVec safe = e, loose = e;
    for (const auto& sg : subs) {
      safe = resolve_subgame(g, safe, sg, me, true);
      loose = resolve_subgame(g, loose, sg, me, false);
    }
    // What a perfect opponent holds this player to, before and after.
    auto held = [&](const RVec& x) { return -best_response_value_exact(g, x, 1 - me).to_double(); };
    out.set("resolve", Json::object().set("player", who).set("subgames", subs.size()).set("guaranteed_before", held(e)).set("guaranteed_safe", held(safe)).set("guaranteed_unsafe", held(loose)));
  }
  if (seq) {
    auto r = check_sequential(g, e);
    static const char* names[] = {"yes", "no", "undecided"};
    out.set("sequential", Json::object().set("verdict", names[r.verdict]).set("why", r.why));
  }
  emit(out);
  return 0;
}

namespace {

Json analyse_matrix(const Bimatrix& g, Args& a) {
  double lambda = a.real("lambda", 10);
  auto svg = a.get("svg");
  a.finish();
  if (!(lambda > 0) || lambda > 1e5) throw Usage("--lambda must be between 0 and 100000");
  Json out = Json::object();
  out.set("rows", g.m()).set("columns", g.n());
  bool zs = true, sym = g.m() == g.n();
  for (size_t i = 0; i < g.m(); ++i)
    for (size_t j = 0; j < g.n(); ++j) {
      zs = zs && (g.a[i][j] + g.b[i][j]).is_zero();
      if (sym) sym = g.a[i][j] == g.b[j][i];
    }
  out.set("zero_sum", zs).set("symmetric", sym);
  if (zs) {
    auto z = solve_zero_sum(g.a);
    out.set("value", z.value).set("certified", z.certified);
  }
  bool small = g.m() <= 6 && g.n() <= 6;
  std::vector<Profile> eqs;
  if (small) {
    bool dg = is_degenerate(g);
    out.set("degenerate", dg);
    eqs = dg ? vertex_enumeration(g) : support_enumeration(g);
  } else {
    for (size_t l = 0; l < g.m() + g.n(); ++l) {
      Profile p = lemke_howson(g, l);
      if (std::find(eqs.begin(), eqs.end(), p) == eqs.end()) eqs.push_back(p);
    }
  }
  out.set("equilibria_complete", small);
  Json list = Json::array();
  for (const auto& p : eqs) {
    Json e = profile_json(p);
    e.set("payoffs", Json::array().push(row_payoff(g, p)).push(col_payoff(g, p)));
    e.set("perfect", is_perfect(g, p));
    if (g.m() <= 4 && g.n() <= 4) e.set("proper", is_proper(g, p));
    if (sym && p.x == p.y && g.m() <= 8) e.set("ess", is_ess(g.a, p.x));
    list.push(e);
  }
  out.set("equilibria", list);
  auto red = iterated_strict_dominance(g);
  out.set("after_dominance", Json::object().set("rows", red.rows).set("columns", red.cols).set("removed", red.steps));
  auto nf = to_normal(g);
  if (nf.cells() <= 100) {
    auto ce = correlated_equilibrium(nf, welfare(nf), false), cc = correlated_equilibrium(nf, welfare(nf), true);
    out.set("best_correlated", Json::object().set("welfare", ce.value).set("distribution", ce.dist));
    out.set("best_coarse_correlated", Json::object().set("welfare", cc.value).set("distribution", cc.dist));
    if (auto phi = exact_potential(nf)) out.set("potential", *phi);
    out.set("alpha_rank", alpha_rank(nf, 5, 50));
    Json sinks = Json::array();
    auto graph = best_response_graph(nf);
    for (const auto& s : graph.sinks) sinks.push(Json(s));
    out.set("response_sinks", sinks);
    auto fp = fictitious_play(g, 1000);
    auto rm = regret_matching(nf, RegretRule::Internal, 2000);
    std::vector<double> x0(g.m(), 1.0 / double(g.m())), y0(g.n(), 1.0 / double(g.n()));
    x0[0] += 0.1;  // off the centroid, so that it can move
    y0[0] += 0.1;
    for (auto& v : x0) v /= 1.1;
    for (auto& v : y0) v /= 1.1;
    auto orbit = replicator(g, x0, y0, 0.01, 5000, 5000);
    out.set("dynamics", Json::object()
                            .set("fictitious_play_1000", profile_json(fp))
                            .set("regret_matching_2000", Json::object().set("joint", rm.joint).set("max_internal_regret", rm.max_internal_regret))
                            .set("replicator_t50", Json::object().set("row", orbit.x.back()).set("column", orbit.y.back())));
  }
  auto st = stackelberg(g);
  out.set("stackelberg", Json::object().set("commitment", st.commitment).set("reply", st.reply).set("leader", st.leader).set("follower", st.follower));
  auto q = logit_branch(g, lambda);
  const auto& last = q.back();
  out.set("quantal_response",
          Json::object().set("lambda", last.lambda).set("row", last.x).set("column", last.y).set("residual", last.residual).set("points", q.size()));
  if (svg) write_file(*svg, svg::best_response_2x2(g, eqs));
  return out;
}

}  // namespace

int cmd_analyse(Args& a) {
  std::string path = a.positional(0, "a game or matrix file");
  if (ends_with(path, ".json")) {
    emit(analyse_matrix(load_matrix(path), a));
    return 0;
  }
  Game g = load_game(a);
  a.finish();
  Json out = Json::object();
  long leaves = 0, chance = 0;
  for (const auto& n : g.nodes) {
    leaves += n.player == kTerminal;
    chance += n.player == kChance;
  }
  auto rec = check_perfect_recall(g);
  bool pi = true;
  for (const auto& i : g.infos) pi = pi && i.nodes.size() == 1;
  out.set("game", g.name).set("players", g.players).set("nodes", g.nodes.size()).set("terminals", leaves).set("chance_nodes", chance);
  out.set("infosets", g.infos.size()).set("zero_sum", g.zero_sum()).set("perfect_recall", rec.perfect);
  if (!rec.perfect) out.set("recall_violation", rec.why);
  out.set("perfect_information", pi);
  if (pi) out.set("backward_induction", backward_induction(g).value);
  if (rec.perfect) {
    out.set("uniform_nash_conv", nash_conv(g, uniform_strategy(g)));
    try {
      NormalForm f = reduced_normal_form(g, 20000);
      out.set("pure_strategies", f.sizes);
      Json eq = Json::array();
      for (const auto& p : pure_nash(f)) eq.push(Json(p));
      out.set("pure_equilibria", eq);
      if (auto phi = exact_potential(f)) out.set("has_potential", true);
    } catch (const std::runtime_error&) {
      out.set("pure_strategies", Json());  // too many to list
    }
  }
  Json infos = Json::array();
  for (const auto& i : g.infos)
    infos.push(Json::object().set("player", g.players[size_t(i.player)]).set("label", i.label).set("actions", i.actions).set("nodes", i.nodes.size()));
  out.set("information_sets", infos);
  emit(out);
  return 0;
}

int cmd_tree(Args& a) {
  Game g = load_game(a);
  bool compact = a.flag("compact");
  a.finish();
  std::printf("%s\n", game_json(g).dump(compact ? 0 : 2).c_str());
  return 0;
}

int cmd_play(Args& a) {
  Game g = load_game(a);
  std::string who = a.get("as", g.players[0]);
  uint64_t seed = uint64_t(a.integer("seed", 1, 0, 1000000000));
  long rounds = a.integer("rounds", 1, 1, 100000);
  a.finish();
  int me = -1;
  for (int p = 0; p < g.num_players(); ++p)
    if (g.players[size_t(p)] == who) me = p;
  if (me < 0) throw Usage("no player called '" + who + "'");
  if (!g.zero_sum()) throw std::runtime_error("play needs a two-player zero-sum game");
  auto sol = solve_sequence_form(g);
  Strategy eq = to_double(sol.strategy);
  Rng rng(seed);
  // Counts of the human's choices; unseen infosets are scored as equilibrium play.
  Strategy seen(eq.size(), 0);
  double total = 0, regret = 0;
  // Value of every node for the human when both sides follow the equilibrium.
  for (long r = 0; r < rounds; ++r) {
    int n = 0;
    std::printf("round %ld\n", r + 1);
    while (g.nodes[size_t(n)].player != kTerminal) {
      const Node& nd = g.nodes[size_t(n)];
      int act = 0;
      if (nd.player == kChance) {
        std::vector<double> p(g.probd.begin() + nd.first, g.probd.begin() + nd.first + nd.count);
        act = rng.sample(p);
      } else {
        const auto& is = g.infos[size_t(nd.info)];
        std::vector<double> p(eq.begin() + is.offset, eq.begin() + is.offset + is.size());
        if (nd.player == me) {
          std::printf("  you know: %s\n  options:", is.label.empty() ? "(nothing yet)" : is.label.c_str());
          for (const auto& x : is.actions) std::printf(" %s", x.c_str());
          std::printf("\n> ");
          std::fflush(stdout);
          act = -1;
          while (act < 0) {
            std::string line;
            if (!std::getline(std::cin, line)) {
              std::printf("\nended after %ld complete rounds\n", r);
              return 0;
            }
            for (int k = 0; k < is.size(); ++k)
              if (is.actions[size_t(k)] == line) act = k;
            if (act < 0) std::printf("  not an option; try again\n> ");
          }
          seen[size_t(is.offset + act)] += 1;
          // Expected loss of this choice against the equilibrium opponent.
          double best = -1e300, mine = 0, reach = 0;
          std::vector<double> val(size_t(is.size()), 0);
          for (int m : is.nodes) {
            double w = 1;
            for (int c = m, q = g.nodes[size_t(m)].parent; q >= 0; c = q, q = g.nodes[size_t(q)].parent) {
              const Node& pn = g.nodes[size_t(q)];
              int pa = g.nodes[size_t(c)].parent_act;
              if (pn.player == kChance) w *= g.probd[size_t(pn.first + pa)];
              else if (pn.player != me) w *= eq[size_t(g.infos[size_t(pn.info)].offset + pa)];
            }
            reach += w;
            for (int k = 0; k < is.size(); ++k) {
              auto below = [&](auto&& self, int x) -> double {
                const Node& xn = g.nodes[size_t(x)];
                if (xn.player == kTerminal) return g.payoffd(x, me);
                double v = 0;
                for (int b = 0; b < xn.count; ++b) {
                  double pw = xn.player == kChance ? g.probd[size_t(xn.first + b)] : eq[size_t(g.infos[size_t(xn.info)].offset + b)];
                  if (pw > 0) v += pw * self(self, g.kid(x, b));
                }
                return v;
              };
              val[size_t(k)] += w * below(below, g.kid(m, k));
            }
          }
          for (int k = 0; k < is.size(); ++k) best = std::max(best, val[size_t(k)]);
          mine = val[size_t(act)];
          double loss = reach > 0 ? (best - mine) / reach : 0;
          regret += loss;
          std::printf("  coach: equilibrium plays");
          for (int k = 0; k < is.size(); ++k) std::printf(" %s %.3f", is.actions[size_t(k)].c_str(), p[size_t(k)]);
          std::printf("; your choice gives up %.4f\n", loss);
        } else {
          act = rng.sample(p);
          std::printf("  %s moves\n", g.players[size_t(nd.player)].c_str());
        }
      }
      n = g.kid(n, act);
    }
    total += g.payoffd(n, me);
    std::printf("  result %+g, total %+g\n", g.payoffd(n, me), total);
  }
  Strategy mix = eq;
  for (const auto& is : g.infos) {
    double t = 0;
    for (int k = 0; k < is.size(); ++k) t += seen[size_t(is.offset + k)];
    if (is.player == me && t > 0)
      for (int k = 0; k < is.size(); ++k) mix[size_t(is.offset + k)] = seen[size_t(is.offset + k)] / t;
  }
  double game_value = sol.value.to_double() * (me == 0 ? 1 : -1);
  double floor = -best_response(g, mix, 1 - me).value;
  std::printf("score %+g over %ld rounds; given up against the equilibrium %.4f\n", total, rounds, regret);
  std::printf("your observed frequencies are exploitable by %.4f per round\n", game_value - floor);
  return 0;
}

}  // namespace fw::cli
