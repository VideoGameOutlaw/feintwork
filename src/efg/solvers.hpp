// Solvers for extensive-form games.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "core/rng.hpp"
#include "efg/game.hpp"
#include "nf/lp.hpp"
#include "nf/matrix.hpp"

namespace fw {

// --- sequence form (two players, zero-sum, perfect recall) ------------------
struct SequenceForm {
  // Sequence 0 is empty; sequence s > 0 is action `act` of infoset `info`.
  struct Seq {
    int info = -1, act = -1, parent = -1;
  };
  std::vector<Seq> seqs[2];
  std::vector<int> infos[2];      // global infoset ids
  std::vector<int> first_seq;     // per global infoset: sequence of action 0
  std::vector<int> parent_seq;    // per global infoset
  struct Entry {
    int s0, s1;
    Rat w;                        // chance-weighted payoff to player 0
  };
  std::vector<Entry> entries;     // merged, sorted by (s0, s1)
};
SequenceForm sequence_form(const Game& g);

struct ExactSolution {
  Rat value;         // to player 0
  RVec strategy;     // full behavioural profile
  bool certified = false;  // exact best responses meet at the value
  long pivots = 0;
  size_t rows = 0, cols = 0;
};
ExactSolution solve_sequence_form(const Game& g);

// Lossless reduction: colour refinement of the sequence-form program.
struct ReducedSolution : ExactSolution {
  size_t classes0 = 0, classes1 = 0, seqs0 = 0, seqs1 = 0;
};
ReducedSolution solve_symmetry_reduced(const Game& g);

// --- counterfactual regret minimisation -------------------------------------
struct CfrOptions {
  enum Variant { Vanilla, Plus, Linear, Discounted, Predictive } variant = Plus;
  bool alternating = true;
  double alpha = 1.5, beta = 0.0, gamma = 2.0;  // Discounted only
  // Optional information abstraction: infoset -> bucket. Empty means none.
  std::vector<int> bucket;
};
class Cfr {
 public:
  Cfr(const Game& g, CfrOptions o = {});
  void run(int iterations);
  Strategy average() const;
  Strategy current() const;
  int iterations() const { return t_; }
  // Sum over the player's infosets of max positive cumulative regret. For the
  // vanilla variant this bounds the player's total regret (Zinkevich et al.).
  double regret_bound(int player) const;
  const std::vector<double>& regrets() const { return regret_; }

 private:
  void update(int player);  // -1 updates everyone
  void refresh(int player);
  size_t slot(int info) const { return size_t(base_[size_t(info)]); }
  const Game& g_;
  CfrOptions o_;
  int t_ = 0;
  std::vector<int> base_;
  std::vector<int> owner_, size_;  // per regret block
  std::vector<int> block_base_, block_of_;
  std::vector<double> regret_, pred_, sum_, cur_;
  std::vector<double> reach_, chance_, value_, inst_;
};
// Theoretical NashConv bound for vanilla CFR after t iterations.
double cfr_bound(const Game& g, int t);

struct McOptions {
  enum Scheme { External, Outcome, Chance } scheme = External;
  bool baseline = false;  // learned state-action baselines (outcome sampling)
  double epsilon = 0.6;   // outcome sampling exploration
  uint64_t seed = 1;
};
class Mccfr {
 public:
  Mccfr(const Game& g, McOptions o);
  void run(long iterations);
  Strategy average() const;
  long iterations() const { return t_; }
  // Running variance of the sampled value at the root for player 0.
  double root_variance() const { return count_ > 1 ? m2_ / double(count_ - 1) : 0; }
  double root_mean() const { return mean_; }

 private:
  double external(int node, int player);
  double outcome(int node, int player, double own, double opp, double sample);
  double chance_vector(int node, int player, double own, double opp);
  void match(int info, std::vector<double>& out) const;
  void note(double v);
  const Game& g_;
  McOptions o_;
  Rng rng_;
  long t_ = 0, count_ = 0;
  double mean_ = 0, m2_ = 0;
  std::vector<double> regret_, sum_;
  std::vector<double> base_;  // baselines indexed like strategy, per player 0/1 (zero-sum sign flip)
  std::vector<int> base_n_;
  std::vector<int> picked_;   // chance sampling: outcome per chance node
  std::vector<long> stamp_;   // chance sampling: epoch at which frozen_ was set
  std::vector<double> frozen_;
  long epoch_ = 0;
};

// --- fictitious play ---------------------------------------------------------
// Full-width extensive-form fictitious play (realisation-weighted averaging).
Strategy fictitious_play(const Game& g, int iterations, const std::function<void(int, const Strategy&)>& probe = {});
// Tabular analogue of neural fictitious self-play: sampled Q-learning best
// responses with a reservoir-free average policy.
Strategy tabular_nfsp(const Game& g, long episodes, uint64_t seed, double anticipatory = 0.1);

// --- first-order saddle point methods ----------------------------------------
struct MirrorResult {
  Strategy strategy;
  double gap = 0;    // NashConv of the averaged strategies
  double bound = 0;  // certified bound: (max Bregman distance) / (sum of steps)
  int iterations = 0;
};
MirrorResult mirror_prox(const Game& g, int iterations);

// --- subgame re-solving -------------------------------------------------------
struct Subgame {
  std::vector<int> roots;
  std::vector<int> infos;                // infosets wholly inside
  std::vector<std::vector<int>> groups;  // roots the opponent cannot tell apart
};
// Splits the nodes at `depth` moves into independent subgames.
std::vector<Subgame> find_subgames(const Game& g, int depth, int resolver);
// Re-solves one subgame for `resolver`, keeping the blueprint elsewhere. The
// safe version uses the gadget with the opponent's counterfactual best-response
// values and cannot make the strategy more exploitable.
RVec resolve_subgame(const Game& g, const RVec& blueprint, const Subgame& sg, int resolver, bool safe);

// --- abstraction, purification ---------------------------------------------
// Imperfect-recall clustering: infosets with equal option lists are grouped by
// k-means on their per-action values against uniform play.
std::vector<int> cluster_infosets(const Game& g, int clusters_per_shape);
Strategy purify(const Game& g, const Strategy& s, double threshold);

// --- refinement --------------------------------------------------------------
struct SequentialReport {
  enum Verdict { Yes, No, Undecided } verdict = Undecided;
  std::string why;
  RVec beliefs;  // per node of each infoset, in infoset/node order
};
SequentialReport check_sequential(const Game& g, const RVec& s, int max_assignments = 20000);

// --- strategic form -----------------------------------------------------------
struct PureStrategies {
  std::vector<std::vector<int>> choice;  // per pure strategy: action per own infoset, -1 unreached
};
PureStrategies pure_strategies(const Game& g, int player, size_t limit = 20000);  // reduced
NormalForm reduced_normal_form(const Game& g, size_t cell_limit = 4000000);
Rat pure_value(const Game& g, const RVec& s, int player, const std::vector<int>& choice);

}  // namespace fw
