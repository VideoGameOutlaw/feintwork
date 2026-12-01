// Timings on this machine, printed as Markdown. Run from the repository root.
#include <tuple>
#include <chrono>
#include <cstdio>
#include <functional>

#include "cgt/cgt.hpp"
#include "dyn/dynamics.hpp"
#include "efg/solvers.hpp"
#include "lang/compile.hpp"
#include "pi/search.hpp"
using namespace fw;

namespace {
double timed(const std::function<void()>& f) {
  auto t = std::chrono::steady_clock::now();
  f();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}
Game load(const char* n, std::map<std::string, Rat> p = {}) {
  lang::Options o;
  o.params = std::move(p);
  return lang::load_file(std::string("games/") + n + ".fw", o);
}
}  // namespace

int main() {
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  struct G {
    const char* label;
    const char* file;
    std::map<std::string, Rat> p;
  };
  std::vector<G> games = {{"kuhn, 3 ranks", "kuhn", {}},
                          {"kuhn, 13 ranks", "kuhn", {{"n", Rat(13)}}},
                          {"fleuret", "fleuret", {}},
                          {"liar's dice, 3 faces", "liars_dice", {}},
                          {"leduc toy, 2 ranks", "leduc_toy", {}},
                          {"leduc toy, 3 ranks", "leduc_toy", {{"ranks", Rat(3)}}},
                          {"goofspiel, 3 cards", "goofspiel", {}}};
  std::printf("| game | nodes | infosets | compile | exact LP | value | symmetry-reduced LP |\n|---|---:|---:|---:|---:|---:|---:|\n");
  for (auto& x : games) {
    Game g;
    double c = timed([&] { g = load(x.file, x.p); });
    ExactSolution e;
    ReducedSolution r;
    double t = timed([&] { e = solve_sequence_form(g); }), u = timed([&] { r = solve_symmetry_reduced(g); });
    if (!e.certified || !r.certified || e.value != r.value) return 1;
    std::printf("| %s | %zu | %zu | %.1f ms | %.1f ms | %s | %.1f ms |\n", x.label, g.nodes.size(), g.infos.size(), c * 1e3, t * 1e3,
                e.value.str().c_str(), u * 1e3);
  }
  std::printf("\n| method on leduc toy, 3 ranks | iterations | time | NashConv | ns per node visit |\n|---|---:|---:|---:|---:|\n");
  Game g = load("leduc_toy", {{"ranks", Rat(3)}});
  auto row = [&](const char* name, long iters, double per, const std::function<Strategy()>& f) {
    Strategy s;
    double t = timed([&] { s = f(); });
    std::printf("| %s | %ld | %.0f ms | %.2e | ", name, iters, t * 1e3, nash_conv(g, s));
    if (per > 0) std::printf("%.1f |\n", t * 1e9 / per);
    else std::printf("n/a |\n");
  };
  for (auto [name, variant] : {std::pair{"CFR", CfrOptions::Vanilla}, {"CFR+", CfrOptions::Plus}, {"linear CFR", CfrOptions::Linear},
                         {"discounted CFR", CfrOptions::Discounted}, {"predictive CFR+", CfrOptions::Predictive}})
    row(name, 1000, 2000.0 * double(g.nodes.size()), [&, va = variant] {
      CfrOptions o;
      o.variant = va;
      Cfr c(g, o);
      c.run(1000);
      return c.average();
    });
  for (auto [name, scheme, base] : {std::tuple{"external sampling", McOptions::External, false}, {"outcome sampling", McOptions::Outcome, false},
                            {"outcome sampling with baselines", McOptions::Outcome, true}, {"chance sampling", McOptions::Chance, false}})
    row(name, 50000, 0, [&, sc = scheme, ba = base] {
      McOptions o;
      o.scheme = sc;
      o.baseline = ba;
      Mccfr c(g, o);
      c.run(50000);
      return c.average();
    });
  row("fictitious play", 500, 0, [&] { return fictitious_play(g, 500); });
  row("mirror prox", 500, 0, [&] { return mirror_prox(g, 500).strategy; });
  std::printf("\n| task | time | result |\n|---|---:|---|\n");
  Rng rng(1);
  long count = 0;
  double t = timed([&] {
    for (int i = 0; i < 2000; ++i) {
      Bimatrix b{RMat(8, RVec(8)), RMat(8, RVec(8))};
      for (auto* m : {&b.a, &b.b})
        for (auto& r : *m)
          for (auto& v : r) v = Rat(rng.range(-100, 100));
      count += is_nash(b, lemke_howson(b, 0));
    }
  });
  std::printf("| Lemke-Howson, 2000 random 8x8 games | %.0f ms | %ld exact equilibria |\n", t * 1e3, count);
  size_t distinct = 0;
  t = timed([&] {
    Pool p;
    for (int code = 0; code < 19683; ++code) {
      std::string s;
      for (int i = 0, c = code; i < 9; ++i, c /= 3) s += "LRN"[c % 3];
      position_value(p, ruleset("quickset"), s);
    }
    distinct = p.size();
  });
  std::printf("| canonical forms of all 19683 quickset strands of length 9 | %.0f ms | %zu canonical games |\n", t * 1e3, distinct);
  auto board = make_board("row 4x4 4");
  AlphaBeta ab(*board, 22);
  int v = 0;
  t = timed([&] { v = ab.solve(board->start()); });
  std::printf("| alpha-beta, four in a row on 4x4 | %.0f ms | value %d, %ld nodes |\n", t * 1e3, v, ab.nodes);
  auto heath = make_board("heath 40");
  size_t n = 0;
  t = timed([&] { n = build_tablebase(*heath, {heath->start()}).states.size(); });
  std::printf("| tablebase, heath 40 | %.0f ms | %zu positions |\n", t * 1e3, n);
  return 0;
}
