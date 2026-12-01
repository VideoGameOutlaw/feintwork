// Perfect-information two-player search. A position is a 64-bit code; values
// are from the point of view of the player to move.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "efg/game.hpp"

namespace fw {

class Board {
 public:
  virtual ~Board() = default;
  virtual uint64_t start() const = 0;
  virtual void moves(uint64_t s, std::vector<uint64_t>& out) const = 0;
  // Value for the player to move when the position is final.
  virtual std::optional<int> result(uint64_t s) const = 0;
  virtual std::string show(uint64_t s) const = 0;
};

// cinders WxH: both fencers step like a chess king; the square left behind
//   burns. A fencer who cannot step loses. Up to 20 squares.
// row MxN k: place marks, k in a row wins. Up to 16 squares.
// heath N: two hounds chase a hare on a ring with a hub only the hare may use;
//   the hare wins at the gate, the hounds by capture, endless play is a draw.
std::unique_ptr<Board> make_board(const std::string& spec);

int minimax(const Board& b, uint64_t s, std::unordered_map<uint64_t, int>& memo);

struct AlphaBeta {
  explicit AlphaBeta(const Board& b, size_t table_bits = 18);
  int solve(uint64_t s) { return search(s, -1000000, 1000000); }
  uint64_t best_move(uint64_t s);
  long nodes = 0, hits = 0;

 private:
  int search(uint64_t s, int alpha, int beta);
  struct Entry {
    uint64_t key = ~uint64_t(0);
    int value = 0;
    int8_t bound = 0;  // 0 exact, -1 upper, +1 lower
    uint64_t best = 0;
  };
  const Board& b_;
  std::vector<Entry> table_;
};

// Proof-number search: is the position a win for the player to move?
struct ProofResult {
  std::optional<bool> win;  // empty when the node budget ran out
  size_t nodes = 0;
};
ProofResult proof_number_search(const Board& b, uint64_t s, size_t max_nodes);

struct MctsOptions {
  bool puct = false;
  double c = 1.4;
  long simulations = 2000;
  uint64_t seed = 1;
};
struct MctsResult {
  uint64_t best = 0;
  std::vector<std::pair<uint64_t, long>> visits;
  double value = 0;  // estimated value for the player to move, in [-1, 1]
};
// PUCT uses a tabular prior: one-ply lookahead results where known, otherwise
// the inverse of the opponent's mobility.
MctsResult mcts(const Board& b, uint64_t s, const MctsOptions& o);

// Retrograde analysis over every position reachable from `roots`.
struct Tablebase {
  std::unordered_map<uint64_t, int> index;
  std::vector<uint64_t> states;
  std::vector<int8_t> value;  // +1 win, -1 loss, 0 draw, for the player to move
  std::vector<int> depth;     // plies to the end under best play, -1 for draws
  int get(uint64_t s) const { return value[size_t(index.at(s))]; }
};
Tablebase build_tablebase(const Board& b, const std::vector<uint64_t>& roots, size_t limit = 3000000);

// Backward induction on a perfect-information extensive game (any players).
// Ties go to the first action. Fails if any information set has two nodes.
struct Induction {
  RVec value;               // per player
  std::vector<int> choice;  // per infoset
};
Induction backward_induction(const Game& g);

}  // namespace fw
