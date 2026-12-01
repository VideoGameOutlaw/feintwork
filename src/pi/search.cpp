#include "pi/search.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "core/rng.hpp"

namespace fw {

int minimax(const Board& b, uint64_t s, std::unordered_map<uint64_t, int>& memo) {
  if (auto r = b.result(s)) return *r;
  auto it = memo.find(s);
  if (it != memo.end()) return it->second;
  std::vector<uint64_t> m;
  b.moves(s, m);
  int best = -1000000;
  for (uint64_t t : m) best = std::max(best, -minimax(b, t, memo));
  memo[s] = best;
  return best;
}

AlphaBeta::AlphaBeta(const Board& b, size_t bits) : b_(b), table_(size_t(1) << bits) {}
int AlphaBeta::search(uint64_t s, int alpha, int beta) {
  ++nodes;
  if (auto r = b_.result(s)) return *r;
  uint64_t h = s * 0x9e3779b97f4a7c15ull;
  Entry& e = table_[size_t(h >> 20) & (table_.size() - 1)];
  uint64_t hint = 0;
  bool have = false;
  if (e.key == s) {
    if (e.bound == 0 || (e.bound > 0 && e.value >= beta) || (e.bound < 0 && e.value <= alpha)) {
      ++hits;
      return e.value;
    }
    hint = e.best;
    have = true;
  }
  std::vector<uint64_t> m;
  b_.moves(s, m);
  if (have) std::stable_partition(m.begin(), m.end(), [&](uint64_t x) { return x == hint; });
  int best = -1000000, a = alpha;
  uint64_t pick = m[0];
  for (uint64_t t : m) {
    int v = -search(t, -beta, -a);
    if (v > best) {
      best = v;
      pick = t;
    }
    a = std::max(a, v);
    if (a >= beta) break;
  }
  Entry& w = table_[size_t(h >> 20) & (table_.size() - 1)];
  w.key = s;
  w.value = best;
  w.bound = best <= alpha ? int8_t(-1) : best >= beta ? int8_t(1) : int8_t(0);
  w.best = pick;
  return best;
}
uint64_t AlphaBeta::best_move(uint64_t s) {
  std::vector<uint64_t> m;
  b_.moves(s, m);
  if (m.empty() || b_.result(s)) throw std::runtime_error("the position is final");
  uint64_t pick = m[0];
  int best = -1000000;
  for (uint64_t t : m) {
    int v = -search(t, -1000000, -best);
    if (v > best) {
      best = v;
      pick = t;
    }
  }
  return pick;
}

// --- proof-number search -------------------------------------------------------
ProofResult proof_number_search(const Board& b, uint64_t s, size_t max_nodes) {
  constexpr uint32_t kInf = 1000000000;
  struct N {
    uint64_t s;
    uint32_t phi, delta;  // effort to prove / refute the mover's goal
    bool root_side;       // the root's side must win; the other side need only not lose
    int parent;
    std::vector<int> kids;
  };
  std::vector<N> t;
  auto fresh = [&](uint64_t p, int parent) {
    N n{p, 1, 1, parent < 0 || !t[size_t(parent)].root_side, parent, {}};
    if (auto r = b.result(p)) {
      bool goal = n.root_side ? *r > 0 : *r >= 0;
      n.phi = goal ? 0 : kInf;
      n.delta = goal ? kInf : 0;
    }
    t.push_back(std::move(n));
    return int(t.size()) - 1;
  };
  fresh(s, -1);
  std::vector<uint64_t> m;
  while (t[0].phi != 0 && t[0].delta != 0) {
    if (t.size() > max_nodes) return {std::nullopt, t.size()};
    int n = 0;
    while (!t[size_t(n)].kids.empty()) {  // most-proving node
      int pick = -1;
      for (int k : t[size_t(n)].kids)
        if (pick < 0 || t[size_t(k)].delta < t[size_t(pick)].delta) pick = k;
      n = pick;
    }
    b.moves(t[size_t(n)].s, m);
    auto list = m;
    for (uint64_t x : list) {
      int k = fresh(x, n);
      t[size_t(n)].kids.push_back(k);
    }
    for (int u = n; u >= 0; u = t[size_t(u)].parent) {
      uint32_t phi = kInf, delta = 0;
      for (int k : t[size_t(u)].kids) {
        phi = std::min(phi, t[size_t(k)].delta);
        delta = std::min(kInf, delta + t[size_t(k)].phi);
      }
      if (u != n && phi == t[size_t(u)].phi && delta == t[size_t(u)].delta) break;
      t[size_t(u)].phi = phi;
      t[size_t(u)].delta = delta;
    }
  }
  return {t[0].phi == 0, t.size()};
}

// --- Monte Carlo tree search ------------------------------------------------------
MctsResult mcts(const Board& b, uint64_t root, const MctsOptions& o) {
  struct N {
    uint64_t s;
    long visits = 0;
    double total = 0;  // value for the player to move at this node
    double prior = 1;
    std::vector<int> kids;
    bool open = false;
    std::optional<int> end;
  };
  Rng rng(o.seed);
  std::vector<N> t;
  auto add = [&](uint64_t s) {
    N n;
    n.s = s;
    n.end = b.result(s);
    t.push_back(std::move(n));
    return int(t.size()) - 1;
  };
  add(root);
  std::vector<uint64_t> m, m2;
  auto expand = [&](int n) {
    b.moves(t[size_t(n)].s, m);
    auto list = m;
    double sum = 0;
    for (uint64_t x : list) {
      int k = add(x);
      double pr;
      if (t[size_t(k)].end) {
        pr = *t[size_t(k)].end < 0 ? 20 : *t[size_t(k)].end > 0 ? 0.05 : 1;
      } else {
        b.moves(x, m2);
        pr = 1.0 / (1.0 + double(m2.size()));
      }
      t[size_t(k)].prior = pr;
      sum += pr;
      t[size_t(n)].kids.push_back(k);
    }
    for (int k : t[size_t(n)].kids) t[size_t(k)].prior /= sum;
    t[size_t(n)].open = true;
  };
  auto rollout = [&](uint64_t s) {
    double sign = 1;
    for (int d = 0; d < 400; ++d) {
      if (auto r = b.result(s)) return sign * *r;
      b.moves(s, m);
      s = m[size_t(rng.below(m.size()))];
      sign = -sign;
    }
    return 0.0;
  };
  for (long it = 0; it < o.simulations; ++it) {
    std::vector<int> path{0};
    int n = 0;
    while (!t[size_t(n)].end && t[size_t(n)].open) {
      double best = -std::numeric_limits<double>::infinity();
      int pick = -1;
      for (int k : t[size_t(n)].kids) {
        const N& c = t[size_t(k)];
        double q = c.visits ? -c.total / double(c.visits) : 0, u;
        if (o.puct) u = o.c * c.prior * std::sqrt(double(t[size_t(n)].visits)) / (1 + double(c.visits));
        else u = c.visits ? o.c * std::sqrt(std::log(double(t[size_t(n)].visits)) / double(c.visits)) : 1e9;
        if (q + u > best) {
          best = q + u;
          pick = k;
        }
      }
      n = pick;
      path.push_back(n);
    }
    double v;
    if (t[size_t(n)].end) v = *t[size_t(n)].end;
    else {
      expand(n);
      v = rollout(t[size_t(n)].s);
    }
    for (size_t i = path.size(); i-- > 0; v = -v) {
      ++t[size_t(path[i])].visits;
      t[size_t(path[i])].total += v;
    }
  }
  MctsResult r;
  long most = -1;
  for (int k : t[0].kids) {
    r.visits.push_back({t[size_t(k)].s, t[size_t(k)].visits});
    if (t[size_t(k)].visits > most) {
      most = t[size_t(k)].visits;
      r.best = t[size_t(k)].s;
    }
  }
  r.value = t[0].visits ? t[0].total / double(t[0].visits) : 0;
  return r;
}

// --- retrograde analysis --------------------------------------------------------
Tablebase build_tablebase(const Board& b, const std::vector<uint64_t>& roots, size_t limit) {
  Tablebase tb;
  auto touch = [&](uint64_t s) {
    auto [it, fresh] = tb.index.try_emplace(s, int(tb.states.size()));
    if (fresh) {
      if (tb.states.size() >= limit) throw std::runtime_error("tablebase larger than " + std::to_string(limit) + " positions");
      tb.states.push_back(s);
    }
    return it->second;
  };
  for (uint64_t r : roots) touch(r);
  std::vector<std::vector<int>> pred;
  std::vector<int> left;
  std::vector<int> queue;
  std::vector<uint64_t> m;
  for (size_t i = 0; i < tb.states.size(); ++i) {
    pred.resize(std::max(pred.size(), i + 1));
    left.push_back(0);
    tb.value.push_back(0);
    tb.depth.push_back(-1);
    if (auto r = b.result(tb.states[i])) {
      tb.value[i] = int8_t(*r > 0 ? 1 : *r < 0 ? -1 : 0);
      if (*r) {
        tb.depth[i] = 0;
        queue.push_back(int(i));
      }
      continue;
    }
    b.moves(tb.states[i], m);
    left[i] = int(m.size());
    for (uint64_t x : m) {
      size_t k = size_t(touch(x));
      if (pred.size() <= k) pred.resize(k + 1);
      pred[k].push_back(int(i));
    }
  }
  // Breadth-first from decided positions, so depths are shortest for wins and
  // longest for losses.
  for (size_t h = 0; h < queue.size(); ++h) {
    size_t s = size_t(queue[h]);
    for (int pi : pred[s]) {
      size_t p = size_t(pi);
      if (tb.value[p]) continue;
      if (tb.value[s] < 0) {
        tb.value[p] = 1;
      } else if (--left[p] == 0) {
        tb.value[p] = -1;
      } else {
        continue;
      }
      tb.depth[p] = tb.depth[s] + 1;
      queue.push_back(pi);
    }
  }
  return tb;
}

Induction backward_induction(const Game& g) {
  for (const auto& i : g.infos)
    if (i.nodes.size() > 1) throw std::runtime_error("not a perfect-information game: [" + i.label + "] has several nodes");
  size_t np = g.players.size();
  Induction r;
  r.choice.assign(g.infos.size(), -1);
  std::vector<Rat> v(g.nodes.size() * np);
  for (size_t n = g.nodes.size(); n-- > 0;) {
    const Node& nd = g.nodes[n];
    if (nd.player == kTerminal) {
      for (size_t p = 0; p < np; ++p) v[n * np + p] = g.payoff(int(n), int(p));
    } else if (nd.player == kChance) {
      for (int a = 0; a < nd.count; ++a)
        for (size_t p = 0; p < np; ++p) v[n * np + p] += g.prob[size_t(nd.first + a)] * v[size_t(g.kid(int(n), a)) * np + p];
    } else {
      int best = 0;
      for (int a = 1; a < nd.count; ++a)
        if (v[size_t(g.kid(int(n), a)) * np + size_t(nd.player)] > v[size_t(g.kid(int(n), best)) * np + size_t(nd.player)]) best = a;
      r.choice[size_t(nd.info)] = best;
      for (size_t p = 0; p < np; ++p) v[n * np + p] = v[size_t(g.kid(int(n), best)) * np + p];
    }
  }
  r.value.assign(v.begin(), v.begin() + long(np));
  return r;
}

}  // namespace fw
