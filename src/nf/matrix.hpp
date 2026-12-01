// Normal-form games: exact equilibria, refinements and correlated solutions.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "core/rational.hpp"

namespace fw {

struct Bimatrix {  // row player gets a, column player gets b
  RMat a, b;
  size_t m() const { return a.size(); }
  size_t n() const { return a.empty() ? 0 : a[0].size(); }
};

struct Profile {
  RVec x, y;
  friend bool operator==(const Profile&, const Profile&) = default;
};

struct ZeroSum {
  Rat value;
  RVec x, y;
  bool certified = false;  // both strategies re-checked against every pure reply
};
ZeroSum solve_zero_sum(const RMat& a);

Rat row_payoff(const Bimatrix& g, const Profile& p);
Rat col_payoff(const Bimatrix& g, const Profile& p);
bool is_nash(const Bimatrix& g, const Profile& p);
// True when some mixed strategy with support size k has more than k pure best
// replies. Enumerates supports; intended for small games.
bool is_degenerate(const Bimatrix& g);

// Lemke-Howson with lexicographic ratio tests; `label` in [0, m+n).
Profile lemke_howson(const Bimatrix& g, size_t label, long* pivots = nullptr);

// All equilibria of a nondegenerate game, by equal-size support enumeration.
std::vector<Profile> support_enumeration(const Bimatrix& g);

// All extreme equilibria of any game, by exhaustive vertex enumeration of both
// best-response polytopes. Slow; used as an independent reference.
std::vector<Profile> vertex_enumeration(const Bimatrix& g);

// --- refinements ---
struct Reduction {
  std::vector<int> rows, cols;      // survivors
  std::vector<std::string> steps;   // in order
};
// Iterated elimination of strategies strictly dominated by a mixed strategy.
Reduction iterated_strict_dominance(const Bimatrix& g);
// Is strategy x (for the row player of `a`) weakly dominated by some mixture?
bool weakly_dominated(const RMat& a, const RVec& x);
// Two-player trembling-hand perfection: an equilibrium in undominated strategies.
bool is_perfect(const Bimatrix& g, const Profile& p);
// Properness through lexicographic probability systems; exact, up to 5 actions.
bool is_proper(const Bimatrix& g, const Profile& p);

// --- evolution ---
// Exact ESS test for a symmetric game (Haigh's criterion with Keller's test).
bool is_ess(const RMat& a, const RVec& x);
std::vector<RVec> find_ess(const RMat& a);

// --- any number of players ---
struct NormalForm {
  std::vector<int> sizes;
  std::vector<RVec> pay;  // pay[player][cell]; player 0's action varies slowest
  size_t cells() const;
  size_t index(const std::vector<int>& prof) const;
  std::vector<int> profile(size_t cell) const;
};
NormalForm to_normal(const Bimatrix& g);

// Distribution over cells maximising the objective over the CE (or CCE) polytope.
struct Correlated {
  RVec dist;
  Rat value;
};
Correlated correlated_equilibrium(const NormalForm& g, const RVec& objective, bool coarse);
bool is_correlated(const NormalForm& g, const RVec& dist, bool coarse);
RVec welfare(const NormalForm& g);

std::vector<std::vector<int>> pure_nash(const NormalForm& g);
// Exact potential (Monderer-Shapley), if one exists.
std::optional<RVec> exact_potential(const NormalForm& g);

struct Stackelberg {
  RVec commitment;
  int reply = -1;
  Rat leader, follower;
};
Stackelberg stackelberg(const Bimatrix& g);  // row player leads; strong (ties favour leader)

// --- quantal response ---
struct QrePoint {
  double lambda;
  std::vector<double> x, y;
  double residual;
};
// Logit equilibrium branch from the centroid, followed by pseudo-arclength
// continuation up to lambda_max.
std::vector<QrePoint> logit_branch(const Bimatrix& g, double lambda_max, int max_steps = 4000);

}  // namespace fw
