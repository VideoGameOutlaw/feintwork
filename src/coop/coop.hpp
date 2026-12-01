// Cooperative games, bargaining, matching, voting, auctions and VCG.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/rational.hpp"

namespace fw {

// --- transferable utility ---------------------------------------------------
struct Coalitional {
  int n = 0;
  RVec v;  // indexed by bitmask; v[0] must be 0
};
RVec shapley(const Coalitional& g);
RVec banzhaf(const Coalitional& g);  // raw (unnormalised) index
struct Core {
  bool nonempty = false;
  RVec point;        // a core allocation, or a least-core allocation
  Rat least_excess;  // the smallest achievable maximum excess over proper coalitions
};
Core least_core(const Coalitional& g);
RVec nucleolus(const Coalitional& g);  // prenucleolus; equals the nucleolus when it is individually rational
// Kohlberg's criterion: an independent test of prenucleolus membership.
bool kohlberg(const Coalitional& g, const RVec& x);

// --- two-player bargaining on the convex hull of given points ------------------
struct Bargain {
  Rat x, y;
};
Bargain nash_bargain(const std::vector<Bargain>& pts, const Bargain& threat);
Bargain kalai_smorodinsky(const std::vector<Bargain>& pts, const Bargain& threat);
Bargain egalitarian(const std::vector<Bargain>& pts, const Bargain& threat);

// --- matching -------------------------------------------------------------------
// prefs[i] lists acceptable partners, best first; -1 in results is unmatched.
using Prefs = std::vector<std::vector<int>>;
struct Proposal {
  int from, to;
  bool accepted;
  int displaced;  // partner turned away, or -1
};
std::vector<int> gale_shapley(const Prefs& proposers, const Prefs& receivers, std::vector<Proposal>* log = nullptr);
bool is_stable(const Prefs& a, const Prefs& b, const std::vector<int>& match);
std::vector<int> top_trading_cycles(const Prefs& prefs);  // house i starts with agent i
// Irving's algorithm; complete lists required. Empty when none exists.
std::optional<std::vector<int>> stable_roommates(const Prefs& prefs);
bool roommates_stable(const Prefs& prefs, const std::vector<int>& match);

// --- voting ---------------------------------------------------------------------
// ballots[i] ranks all candidates, best first. Ties go to the lowest index.
using Ballots = std::vector<std::vector<int>>;
int vote(const std::string& rule, const Ballots& b, int candidates);  // plurality borda copeland runoff veto
std::vector<std::string> voting_rules();
std::optional<int> condorcet_winner(const Ballots& b, int candidates);
struct Manipulation {
  int voter;
  std::vector<int> ballot;
  int before, after;
};
std::optional<Manipulation> find_manipulation(const std::string& rule, const Ballots& b, int candidates);

// --- auctions -----------------------------------------------------------------
// Independent private values on [0,1] with distribution F(v) = v^shape.
struct AuctionStats {
  double first_price, second_price, all_pay;  // expected revenue by quadrature
  double closed_form;                         // E[second-highest value]
  double optimal_reserve, optimal_revenue;    // Myerson
};
AuctionStats auction_revenue(int bidders, double shape);
double first_price_bid(int bidders, double shape, double value);
double all_pay_bid(int bidders, double shape, double value);
// Largest gain any bidder gets by deviating from the equilibrium bid, on a grid.
double first_price_regret(int bidders, double shape, int grid);

struct Vcg {
  std::vector<int> owner;  // per item
  RVec pay, utility;
  Rat welfare;
};
// values[i][mask]: bidder i's value for a bundle.
Vcg vcg(const RMat& values, int items);

}  // namespace fw
