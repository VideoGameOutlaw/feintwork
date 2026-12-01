#include "efg/game.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace fw {

void Game::finish() {
  strategy_size = 0;
  for (auto& i : infos) {
    i.offset = strategy_size;
    strategy_size += i.size();
    i.nodes.clear();
  }
  for (int n = 0; n < int(nodes.size()); ++n)
    if (nodes[size_t(n)].player >= 0) infos[size_t(nodes[size_t(n)].info)].nodes.push_back(n);
  probd.resize(prob.size());
  for (size_t i = 0; i < prob.size(); ++i) probd[i] = prob[i].to_double();
  payd.resize(pay.size());
  for (size_t i = 0; i < pay.size(); ++i) payd[i] = pay[i].to_double();
}
bool Game::zero_sum() const {
  if (num_players() != 2) return false;
  for (size_t i = 0; i + 1 < pay.size(); i += 2)
    if (!(pay[i] + pay[i + 1]).is_zero()) return false;
  return true;
}
double Game::payoff_range() const {
  double best = 0;
  size_t n = players.size();
  for (size_t p = 0; p < n; ++p) {
    double lo = std::numeric_limits<double>::infinity(), hi = -lo;
    for (size_t i = p; i < payd.size(); i += n) {
      lo = std::min(lo, payd[i]);
      hi = std::max(hi, payd[i]);
    }
    if (hi >= lo) best = std::max(best, hi - lo);
  }
  return best;
}

namespace {
// For every node and player: id of the player's last own action (offset into a
// strategy vector), or -1 before the first.
std::vector<int> last_actions(const Game& g) {
  size_t np = g.players.size();
  std::vector<int> last(g.nodes.size() * np, -1);
  for (size_t n = 1; n < g.nodes.size(); ++n) {
    size_t par = size_t(g.nodes[n].parent);
    for (size_t p = 0; p < np; ++p) last[n * np + p] = last[par * np + p];
    const Node& pn = g.nodes[par];
    if (pn.player >= 0)
      last[n * np + size_t(pn.player)] = g.infos[size_t(pn.info)].offset + g.nodes[n].parent_act;
  }
  return last;
}
std::string seq_name(const Game& g, int seq) {
  if (seq < 0) return "no earlier move";
  for (const auto& i : g.infos)
    if (seq >= i.offset && seq < i.offset + i.size())
      return "'" + i.actions[size_t(seq - i.offset)] + "' at [" + i.label + "]";
  return "?";
}
}  // namespace

RecallReport check_perfect_recall(const Game& g) {
  auto last = last_actions(g);
  size_t np = g.players.size();
  for (const auto& i : g.infos) {
    for (int n : i.nodes) {
      int a = last[size_t(i.nodes[0]) * np + size_t(i.player)], b = last[size_t(n) * np + size_t(i.player)];
      // Equal last (infoset, action) at every node, applied to all infosets,
      // implies equal full own histories by induction on depth.
      if (a != b)
        return {false, g.players[size_t(i.player)] + " forgets at information set [" + i.label +
                           "]: one node follows " + seq_name(g, a) + ", another follows " + seq_name(g, b)};
    }
  }
  return {};
}
std::vector<int> infoset_parent_seq(const Game& g) {
  auto last = last_actions(g);
  size_t np = g.players.size();
  std::vector<int> r;
  r.reserve(g.infos.size());
  for (const auto& i : g.infos) r.push_back(last[size_t(i.nodes[0]) * np + size_t(i.player)]);
  return r;
}
Strategy uniform_strategy(const Game& g) {
  Strategy s(static_cast<size_t>(g.strategy_size));
  for (const auto& i : g.infos)
    for (int a = 0; a < i.size(); ++a) s[size_t(i.offset + a)] = 1.0 / i.size();
  return s;
}

namespace {
template <class T, class S>
std::vector<T> values_impl(const Game& g, const std::vector<S>& s, const std::vector<T>& prob, const std::vector<T>& pay) {
  size_t np = g.players.size();
  std::vector<T> v(g.nodes.size() * np, T(0));
  for (size_t n = g.nodes.size(); n-- > 0;) {
    const Node& nd = g.nodes[n];
    if (nd.player == kTerminal) {
      for (size_t p = 0; p < np; ++p) v[n * np + p] = pay[size_t(nd.pay) + p];
      continue;
    }
    for (int a = 0; a < nd.count; ++a) {
      const T w = nd.player == kChance ? prob[size_t(nd.first + a)] : T(s[size_t(g.infos[size_t(nd.info)].offset + a)]);
      size_t c = size_t(g.kid(int(n), a));
      for (size_t p = 0; p < np; ++p) v[n * np + p] += w * v[c * np + p];
    }
  }
  v.resize(np);
  return v;
}
// Best response by backward induction over information sets, ordered by the
// depth of the owner's decisions. Requires perfect recall for `player`.
template <class T, class S>
T best_response_impl(const Game& g, const std::vector<S>& s, const std::vector<T>& prob, const std::vector<T>& pay, int player,
                     std::vector<int>* choice) {
  std::vector<T> reach(g.nodes.size(), T(0));
  reach[0] = T(1);
  for (size_t n = 0; n < g.nodes.size(); ++n) {
    const Node& nd = g.nodes[n];
    for (int a = 0; a < nd.count; ++a) {
      T r = reach[n];
      if (nd.player == kChance) r = r * prob[size_t(nd.first + a)];
      else if (nd.player != player) r = r * T(s[size_t(g.infos[size_t(nd.info)].offset + a)]);
      reach[size_t(g.kid(int(n), a))] = r;
    }
  }
  std::vector<int> pick(g.infos.size(), -1);
  // value[n]: counterfactual value for `player`; filled lazily so that an
  // infoset is decided only after everything below all of its nodes.
  std::vector<T> value(g.nodes.size(), T(0));
  std::vector<char> done(g.nodes.size(), 0);
  struct Frame {
    int node;
    int next;
  };
  auto solve = [&](int root) {
    std::vector<Frame> st{{root, 0}};
    while (!st.empty()) {
      auto& f = st.back();
      size_t n = size_t(f.node);
      const Node& nd = g.nodes[n];
      if (done[n]) {
        st.pop_back();
        continue;
      }
      if (nd.player == kTerminal) {
        value[n] = reach[n] * pay[size_t(nd.pay + player)];
        done[n] = 1;
        st.pop_back();
        continue;
      }
      if (nd.player != player) {
        if (f.next < nd.count) {
          int c = g.kid(f.node, f.next++);
          st.push_back({c, 0});
          continue;
        }
        T v(0);
        for (int a = 0; a < nd.count; ++a) v += value[size_t(g.kid(f.node, a))];
        value[n] = v;
        done[n] = 1;
        st.pop_back();
        continue;
      }
      const Infoset& is = g.infos[size_t(nd.info)];
      int total = int(is.nodes.size()) * nd.count;
      if (f.next < total) {
        int k = f.next++;
        int c = g.kid(is.nodes[size_t(k / nd.count)], k % nd.count);
        st.push_back({c, 0});
        continue;
      }
      int best = 0;
      T bv(0);
      for (int a = 0; a < nd.count; ++a) {
        T v(0);
        for (int m : is.nodes) v += value[size_t(g.kid(m, a))];
        if (a == 0 || v > bv) {
          bv = v;
          best = a;
        }
      }
      pick[size_t(nd.info)] = best;
      for (int m : is.nodes) {
        value[size_t(m)] = value[size_t(g.kid(m, best))];
        done[size_t(m)] = 1;
      }
      st.pop_back();
    }
  };
  solve(0);
  if (choice) *choice = std::move(pick);
  return value[0];
}
void need_recall(const Game& g) {
  auto r = check_perfect_recall(g);
  if (!r.perfect) throw std::runtime_error("perfect recall required: " + r.why);
}
}  // namespace

std::vector<double> expected_values(const Game& g, const Strategy& s) { return values_impl<double>(g, s, g.probd, g.payd); }
RVec expected_values_exact(const Game& g, const RVec& s) { return values_impl<Rat>(g, s, g.prob, g.pay); }
RVec to_exact(const Game& g, const Strategy& s) {
  RVec r(s.size());
  for (const auto& i : g.infos) {
    Rat sum(0);
    for (int a = 0; a < i.size(); ++a) {
      size_t k = size_t(i.offset + a);
      r[k] = Rat::from_double(std::max(0.0, s[k]));
      sum += r[k];
    }
    for (int a = 0; a < i.size(); ++a) {
      Rat& x = r[size_t(i.offset + a)];
      x = sum.is_zero() ? Rat(Int(1), Int(i.size())) : x / sum;
    }
  }
  return r;
}
BestResponse best_response(const Game& g, const Strategy& s, int player) {
  need_recall(g);
  BestResponse r;
  r.value = best_response_impl<double>(g, s, g.probd, g.payd, player, &r.choice);
  return r;
}
Rat best_response_value_exact(const Game& g, const RVec& s, int player) {
  need_recall(g);
  return best_response_impl<Rat>(g, s, g.prob, g.pay, player, nullptr);
}
double nash_conv(const Game& g, const Strategy& s) {
  auto v = expected_values(g, s);
  double t = 0;
  for (int p = 0; p < g.num_players(); ++p) t += best_response(g, s, p).value - v[size_t(p)];
  return t;
}
Rat nash_conv_exact(const Game& g, const RVec& s) {
  auto v = expected_values_exact(g, s);
  Rat t(0);
  for (int p = 0; p < g.num_players(); ++p) t += best_response_value_exact(g, s, p) - v[size_t(p)];
  return t;
}

}  // namespace fw
