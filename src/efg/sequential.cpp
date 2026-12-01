// Sequential equilibrium certification by explicit trembles.
#include <algorithm>
#include <stdexcept>

#include "efg/solvers.hpp"

namespace fw {

SequentialReport check_sequential(const Game& g, const RVec& s, int max_assignments) {
  SequentialReport rep;
  auto rec = check_perfect_recall(g);
  if (!rec.perfect) throw std::runtime_error("perfect recall required: " + rec.why);
  if (!nash_conv_exact(g, s).is_zero()) {
    rep.verdict = SequentialReport::No;
    rep.why = "the profile is not a Nash equilibrium";
    return rep;
  }
  size_t np = g.players.size();
  std::vector<Rat> val(g.nodes.size() * np);
  for (size_t n = g.nodes.size(); n-- > 0;) {
    const Node& nd = g.nodes[n];
    for (size_t p = 0; p < np; ++p) {
      if (nd.player == kTerminal) val[n * np + p] = g.payoff(int(n), int(p));
      for (int a = 0; a < nd.count; ++a) {
        const Rat& w = nd.player == kChance ? g.prob[size_t(nd.first + a)] : s[size_t(g.infos[size_t(nd.info)].offset + a)];
        if (!w.is_zero()) val[n * np + p] += w * val[size_t(g.kid(int(n), a)) * np + p];
      }
    }
  }
  // A belief over the nodes of an infoset under which the prescribed actions
  // are optimal must exist at all, consistent or not.
  for (const auto& is : g.infos) {
    size_t k = is.nodes.size();
    Lp lp(k);
    auto& one = lp.row(Rel::Eq, Rat(1));
    for (auto& v : one) v = Rat(1);
    for (int a = 0; a < is.size(); ++a) {
      auto& r = lp.row(Rel::Ge, Rat(0));
      for (size_t i = 0; i < k; ++i) {
        size_t n = size_t(is.nodes[i]);
        r[i] = val[n * np + size_t(is.player)] - val[size_t(g.kid(int(n), a)) * np + size_t(is.player)];
      }
    }
    if (solve_lp(lp).status != LpResult::Optimal) {
      rep.verdict = SequentialReport::No;
      rep.why = "no belief at [" + is.label + "] makes " + g.players[size_t(is.player)] + "'s play optimal there";
      return rep;
    }
  }
  std::vector<size_t> zeros;
  for (size_t k = 0; k < s.size(); ++k)
    if (s[k].is_zero()) zeros.push_back(k);
  // Order-of-tremble assignments: each unused action has probability eps^order.
  std::vector<int> order(s.size(), 0);
  for (size_t k : zeros) order[k] = 1;
  std::string last;
  for (int tries = 0; tries < max_assignments; ++tries) {
    std::vector<int> deg(g.nodes.size(), 0);
    std::vector<Rat> co(g.nodes.size(), Rat(1));
    for (size_t n = 0; n < g.nodes.size(); ++n) {
      const Node& nd = g.nodes[n];
      for (int a = 0; a < nd.count; ++a) {
        size_t c = size_t(g.kid(int(n), a));
        deg[c] = deg[n];
        co[c] = co[n];
        if (nd.player == kChance) {
          co[c] *= g.prob[size_t(nd.first + a)];
        } else {
          size_t k = size_t(g.infos[size_t(nd.info)].offset + a);
          deg[c] += order[k];
          if (!s[k].is_zero()) co[c] *= s[k];
        }
      }
    }
    bool ok = true;
    RVec beliefs;
    for (const auto& is : g.infos) {
      int lo = deg[size_t(is.nodes[0])];
      for (int n : is.nodes) lo = std::min(lo, deg[size_t(n)]);
      Rat tot;
      for (int n : is.nodes)
        if (deg[size_t(n)] == lo) tot += co[size_t(n)];
      RVec b;
      for (int n : is.nodes) b.push_back(deg[size_t(n)] == lo ? co[size_t(n)] / tot : Rat(0));
      Rat cur;
      for (size_t i = 0; i < b.size(); ++i) cur += b[i] * val[size_t(is.nodes[i]) * np + size_t(is.player)];
      for (int a = 0; a < is.size() && ok; ++a) {
        Rat v;
        for (size_t i = 0; i < b.size(); ++i) v += b[i] * val[size_t(g.kid(is.nodes[i], a)) * np + size_t(is.player)];
        if (v > cur) {
          ok = false;
          last = "'" + is.actions[size_t(a)] + "' is better at [" + is.label + "] under every tried belief";
        }
      }
      beliefs.insert(beliefs.end(), b.begin(), b.end());
      if (!ok) break;
    }
    if (ok) {
      rep.verdict = SequentialReport::Yes;
      rep.why = "consistent beliefs found";
      rep.beliefs = std::move(beliefs);
      return rep;
    }
    size_t i = 0;
    while (i < zeros.size() && order[zeros[i]] == 3) order[zeros[i++]] = 1;
    if (i == zeros.size()) break;
    ++order[zeros[i]];
  }
  rep.why = "no tried tremble works; last failure: " + last;
  return rep;
}

}  // namespace fw
