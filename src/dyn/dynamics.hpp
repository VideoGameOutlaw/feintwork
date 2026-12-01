// Learning dynamics and meta-game analysis.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/rng.hpp"
#include "efg/game.hpp"
#include "nf/matrix.hpp"

namespace fw {

// Two-population replicator dynamics, RK4. One row per recorded step.
struct Orbit {
  std::vector<std::vector<double>> x, y;
};
Orbit replicator(const Bimatrix& g, std::vector<double> x, std::vector<double> y, double dt, int steps, int every = 1);

// Best-response graph over pure profiles: edges to strictly improving best
// replies of one player. Sinks are the pure equilibria.
struct ResponseGraph {
  std::vector<std::vector<int>> edges;  // per cell
  std::vector<std::vector<int>> sinks;  // strongly connected components with no way out
};
ResponseGraph best_response_graph(const NormalForm& g);

// Alpha-rank (multi-population) with population size m and selection alpha.
std::vector<double> alpha_rank(const NormalForm& g, double alpha, int m);

// Regret matching (n players) with the averaged joint distribution.
struct RegretRun {
  std::vector<double> joint;        // empirical distribution over cells
  double max_external_regret = 0;   // largest per-round external regret
  double max_internal_regret = 0;   // ... and internal (conditional) regret
  double bound = 0;                 // guarantee on the external regret, where one holds
};
enum class RegretRule { External, Internal, Hedge };
RegretRun regret_matching(const NormalForm& g, RegretRule rule, int rounds);

// Brown's fictitious play on a bimatrix game; returns empirical mixtures.
Profile fictitious_play(const Bimatrix& g, int rounds);

// Policy-space response oracles on a two-player zero-sum extensive game, with
// the exact equilibrium of the restricted matrix as the meta-strategy.
struct PsroStep {
  size_t rows, cols;
  Rat value;
  double nash_conv;
};
struct Psro {
  std::vector<PsroStep> steps;
  Strategy strategy;
  bool converged = false;
};
Psro psro(const Game& g, int max_steps);

}  // namespace fw
