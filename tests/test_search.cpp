// Search against full minimax; tablebases against an independent forward search.
#include <set>

#include "check.hpp"
#include "core/rng.hpp"
#include "lang/compile.hpp"
#include "pi/search.hpp"
using namespace fw;

namespace {

std::vector<uint64_t> sample_positions(const Board& b, Rng& rng, int count) {
  std::set<uint64_t> out;
  std::vector<uint64_t> m;
  for (int i = 0; i < count * 4 && int(out.size()) < count; ++i) {
    uint64_t s = b.start();
    for (int d = rng.range(0, 8); d > 0 && !b.result(s); --d) {
      b.moves(s, m);
      s = m[size_t(rng.below(m.size()))];
    }
    if (!b.result(s)) out.insert(s);
  }
  return {out.begin(), out.end()};
}

void test_board(const char* spec, int count, double uct_floor) {
  auto b = make_board(spec);
  Rng rng(31);
  std::unordered_map<uint64_t, int> memo;
  auto list = sample_positions(*b, rng, cases(count));
  long ab = 0, proofs = 0;
  int uct = 0, puct = 0, decisive = 0;
  for (uint64_t s : list) {
    int v = minimax(*b, s, memo);
    AlphaBeta small(*b, 6), big(*b, 16);  // a tiny table forces collisions
    CHECK(small.solve(s) == v);
    CHECK(big.solve(s) == v);
    ab += big.nodes;
    uint64_t mv = big.best_move(s);
    CHECK(-minimax(*b, mv, memo) == v);
    auto p = proof_number_search(*b, s, 400000);
    CHECK(p.win.has_value());
    if (p.win) CHECK(*p.win == (v > 0));
    proofs += long(p.nodes);
    std::vector<uint64_t> m;
    b->moves(s, m);
    bool choice = false;
    for (uint64_t t : m) choice = choice || -minimax(*b, t, memo) != v;
    if (!choice) continue;
    ++decisive;
    MctsOptions o;
    o.simulations = 3000;
    uct += -minimax(*b, mcts(*b, s, o).best, memo) == v;
    o.puct = true;
    puct += -minimax(*b, mcts(*b, s, o).best, memo) == v;
  }
  std::printf("  %-12s %zu positions; alpha-beta %ld nodes, proof-number %ld nodes (minimax table %zu); optimal move: uct %d/%d, puct %d/%d\n",
              spec, list.size(), ab, proofs, memo.size(), uct, decisive, puct, decisive);
  CHECK(uct >= uct_floor * decisive);
  CHECK(puct >= uct_floor * decisive);
}

void test_tablebase(const char* spec) {
  auto b = make_board(spec);
  auto tb = build_tablebase(*b, {b->start()});
  // Independent forward search: W[k] = positions won within k plies, built by
  // looking at successors only.
  size_t n = tb.states.size();
  std::vector<std::vector<int>> next(n);
  std::vector<uint64_t> m;
  std::vector<int> win(n, -1), loss(n, -1);
  for (size_t i = 0; i < n; ++i) {
    auto r = b->result(tb.states[i]);
    if (r) {
      if (*r > 0) win[i] = 0;
      if (*r < 0) loss[i] = 0;
      continue;
    }
    b->moves(tb.states[i], m);
    for (uint64_t x : m) next[i].push_back(tb.index.at(x));
  }
  for (int k = 1;; ++k) {
    std::vector<size_t> w, l;
    for (size_t i = 0; i < n; ++i) {
      if (win[i] >= 0 || loss[i] >= 0 || next[i].empty()) continue;
      bool any = false, all = true;
      for (int j : next[i]) {
        any = any || loss[size_t(j)] >= 0;
        all = all && win[size_t(j)] >= 0;
      }
      if (any) w.push_back(i);
      else if (all) l.push_back(i);
    }
    if (w.empty() && l.empty()) break;
    for (size_t i : w) win[i] = k;
    for (size_t i : l) loss[i] = k;
  }
  long W = 0, L = 0, D = 0;
  int deepest = 0;
  for (size_t i = 0; i < n; ++i) {
    int v = win[i] >= 0 ? 1 : loss[i] >= 0 ? -1 : 0;
    CHECK(v == tb.value[i]);
    CHECK(tb.depth[i] == (v > 0 ? win[i] : v < 0 ? loss[i] : -1));
    (v > 0 ? W : v < 0 ? L : D)++;
    deepest = std::max(deepest, tb.depth[i]);
  }
  std::printf("  tablebase %-12s %zu positions: %ld won, %ld lost, %ld drawn; deepest %d plies; start %+d\n", spec, n, W, L, D, deepest,
              tb.get(b->start()));
}

}  // namespace

int main(int argc, char** argv) {
  init(argc, argv);
  test_board("row 3x3 3", 300, 0.9);
  test_board("row 4x3 3", 80, 0.8);
  test_board("cinders 3x3", 200, 0.9);
  test_board("cinders 4x3", 120, 0.85);
  std::unordered_map<uint64_t, int> memo;
  CHECK(minimax(*make_board("row 3x3 3"), 0, memo) == 0);
  for (const char* s : {"heath 9", "heath 12", "heath 18", "row 3x3 3", "cinders 3x3"}) test_tablebase(s);
  // Tablebase and minimax agree where play is finite.
  auto c = make_board("cinders 4x3");
  auto tb = build_tablebase(*c, {c->start()});
  memo.clear();
  for (uint64_t s : tb.states) CHECK(tb.get(s) == minimax(*c, s, memo));
  THROWS(make_board("cinders 9x9"), "unknown board");
  CHECK(!proof_number_search(*c, c->start(), 10).win.has_value());
  // Backward induction on a language game: a three-player centipede.
  Game g = lang::compile(R"(game "Centipede" for A, B, C;
let pot = 1;
for t in 0..5 {
  let m = choose t % 3 from [:take, :pass];
  if m == :take { end [if p == t % 3 then 2 * pot else 0 for p in 0..2][0], [if p == t % 3 then 2 * pot else 0 for p in 0..2][1], [if p == t % 3 then 2 * pot else 0 for p in 0..2][2]; }
  pot = pot + 1;
}
end pot, pot, pot;)");
  auto bi = backward_induction(g);
  CHECK(bi.value[0] == Rat(2) && bi.value[1].is_zero());
  RVec s(static_cast<size_t>(g.strategy_size));
  for (size_t i = 0; i < g.infos.size(); ++i) s[size_t(g.infos[i].offset + bi.choice[i])] = Rat(1);
  CHECK(nash_conv_exact(g, s).is_zero());
  THROWS(backward_induction(lang::load_file("games/kuhn.fw")), "not a perfect-information game");
  return report("search");
}
