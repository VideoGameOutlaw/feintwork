// Extensive-form game stored as flat arrays. Nodes are in depth-first
// pre-order, so a parent always precedes its children: forward passes run
// left to right and backward passes right to left without recursion.
#pragma once
#include <string>
#include <vector>

#include "core/rational.hpp"

namespace fw {

constexpr int kChance = -1;
constexpr int kTerminal = -2;

struct Node {
  int player = kTerminal;  // >= 0: player to move
  int info = -1;           // information set, for player nodes
  int first = 0;           // offset into child/prob
  int count = 0;
  int parent = -1;
  int parent_act = -1;
  int pay = -1;            // offset into pay, for terminals
};

struct Infoset {
  int player = 0;
  std::string label;
  std::vector<std::string> actions;
  std::vector<int> nodes;
  int offset = 0;  // position of action 0 in a flat strategy vector
  int size() const { return int(actions.size()); }
};

// Flat behavioural profile: one probability per (infoset, action).
using Strategy = std::vector<double>;

struct Game {
  std::string name;
  std::vector<std::string> players;
  std::vector<Node> nodes;
  std::vector<int> child;
  std::vector<Rat> prob;        // parallel to child, chance nodes only
  std::vector<double> probd;
  std::vector<std::string> edge;  // parallel to child: printable label of chance outcomes
  std::vector<Rat> pay;
  std::vector<double> payd;
  std::vector<Infoset> infos;
  int strategy_size = 0;

  int num_players() const { return int(players.size()); }
  int kid(int node, int a) const { return child[size_t(nodes[size_t(node)].first + a)]; }
  const Rat& payoff(int node, int p) const { return pay[size_t(nodes[size_t(node)].pay + p)]; }
  double payoffd(int node, int p) const { return payd[size_t(nodes[size_t(node)].pay + p)]; }
  bool zero_sum() const;       // two players whose payoffs always sum to zero
  double payoff_range() const;  // largest max-min spread over players
  void finish();               // fills infoset offsets, node lists and double caches
};

struct RecallReport {
  bool perfect = true;
  std::string why;  // first violation, in words
};
RecallReport check_perfect_recall(const Game& g);

// Sequence of each player leading to a node, as (infoset,action) ids.
// parent_seq[i]: for infoset i the offset id of the owner's last action, or -1.
std::vector<int> infoset_parent_seq(const Game& g);

Strategy uniform_strategy(const Game& g);
std::vector<double> expected_values(const Game& g, const Strategy& s);
RVec expected_values_exact(const Game& g, const RVec& s);
// Exact rational version of a double profile, renormalised per infoset.
RVec to_exact(const Game& g, const Strategy& s);

struct BestResponse {
  double value = 0;
  std::vector<int> choice;  // per infoset of the player; -1 for others
};
BestResponse best_response(const Game& g, const Strategy& s, int player);
Rat best_response_value_exact(const Game& g, const RVec& s, int player);
// Sum over players of (best response value - current value). For two-player
// zero-sum games this is the NashConv; exploitability is half of it.
double nash_conv(const Game& g, const Strategy& s);
Rat nash_conv_exact(const Game& g, const RVec& s);

}  // namespace fw
