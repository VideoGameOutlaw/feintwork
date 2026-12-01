#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "efg/solvers.hpp"

namespace fw {

Cfr::Cfr(const Game& g, CfrOptions o) : g_(g), o_(std::move(o)) {
  size_t ni = g.infos.size();
  base_.resize(ni);
  block_of_.resize(ni);
  if (o_.bucket.empty()) {
    for (size_t i = 0; i < ni; ++i) {
      base_[i] = g.infos[i].offset;
      block_of_[i] = int(i);
      block_base_.push_back(g.infos[i].offset);
      owner_.push_back(g.infos[i].player);
      size_.push_back(g.infos[i].size());
    }
  } else {
    if (o_.bucket.size() != ni) throw std::invalid_argument("one bucket per information set is required");
    int nb = 0;
    for (int b : o_.bucket) nb = std::max(nb, b + 1);
    size_.assign(size_t(nb), 0);
    owner_.assign(size_t(nb), -1);
    for (size_t i = 0; i < ni; ++i) {
      size_t b = size_t(o_.bucket[i]);
      if (owner_[b] >= 0 && (owner_[b] != g.infos[i].player || size_[b] != g.infos[i].size()))
        throw std::invalid_argument("a bucket mixes players or option counts");
      owner_[b] = g.infos[i].player;
      size_[b] = g.infos[i].size();
      block_of_[i] = int(b);
    }
    int off = 0;
    for (int s : size_) {
      block_base_.push_back(off);
      off += s;
    }
    for (size_t i = 0; i < ni; ++i) base_[i] = block_base_[size_t(o_.bucket[i])];
  }
  size_t total = 0;
  for (int s : size_) total += size_t(s);
  regret_.assign(total, 0);
  pred_.assign(total, 0);
  sum_.assign(total, 0);
  cur_.assign(total, 0);
  inst_.assign(total, 0);
  refresh(-1);
  chance_.resize(g.nodes.size());
  reach_.resize(g.nodes.size() * g.players.size());
  value_.resize(g.nodes.size() * g.players.size());
}

void Cfr::refresh(int player) {
  bool predictive = o_.variant == CfrOptions::Predictive;
  for (size_t b = 0; b < size_.size(); ++b) {
    if (player >= 0 && owner_[b] != player) continue;
    size_t k = size_t(block_base_[b]);
    double tot = 0;
    for (int a = 0; a < size_[b]; ++a) {
      double r = regret_[k + size_t(a)] + (predictive ? pred_[k + size_t(a)] : 0);
      tot += cur_[k + size_t(a)] = std::max(0.0, r);
    }
    for (int a = 0; a < size_[b]; ++a) {
      double& c = cur_[k + size_t(a)];
      c = tot > 0 ? c / tot : 1.0 / size_[b];
    }
  }
}

void Cfr::update(int player) {
  size_t np = g_.players.size();
  // Forward: reach[n*np+p] is player p's own contribution; chance is folded
  // into a separate scalar stored through counterfactual products below.
  for (size_t p = 0; p < np; ++p) reach_[p] = 1;
  std::vector<double>&val = value_, &chance = chance_;
  chance[0] = 1;
  for (size_t n = 0; n < g_.nodes.size(); ++n) {
    const Node& nd = g_.nodes[n];
    for (int a = 0; a < nd.count; ++a) {
      size_t c = size_t(g_.child[size_t(nd.first + a)]);
      for (size_t p = 0; p < np; ++p) reach_[c * np + p] = reach_[n * np + p];
      chance[c] = chance[n];
      if (nd.player == kChance) chance[c] *= g_.probd[size_t(nd.first + a)];
      else reach_[c * np + size_t(nd.player)] *= cur_[slot(nd.info) + size_t(a)];
    }
  }
  std::fill(inst_.begin(), inst_.end(), 0.0);
  for (size_t n = g_.nodes.size(); n-- > 0;) {
    const Node& nd = g_.nodes[n];
    if (nd.player == kTerminal) {
      for (size_t p = 0; p < np; ++p) val[n * np + p] = g_.payd[size_t(nd.pay) + p];
      continue;
    }
    for (size_t p = 0; p < np; ++p) val[n * np + p] = 0;
    for (int a = 0; a < nd.count; ++a) {
      size_t c = size_t(g_.child[size_t(nd.first + a)]);
      double w = nd.player == kChance ? g_.probd[size_t(nd.first + a)] : cur_[slot(nd.info) + size_t(a)];
      for (size_t p = 0; p < np; ++p) val[n * np + p] += w * val[c * np + p];
    }
    if (nd.player < 0 || (player >= 0 && nd.player != player)) continue;
    size_t me = size_t(nd.player);
    double cf = chance[n];
    for (size_t p = 0; p < np; ++p)
      if (p != me) cf *= reach_[n * np + p];
    for (int a = 0; a < nd.count; ++a) {
      size_t c = size_t(g_.child[size_t(nd.first + a)]);
      inst_[slot(nd.info) + size_t(a)] += cf * (val[c * np + me] - val[n * np + me]);
    }
  }
  double t = t_ + 1;
  double avg_w = 1, pos_w = 1, neg_w = 1;
  switch (o_.variant) {
    case CfrOptions::Vanilla: break;
    case CfrOptions::Plus: avg_w = t; break;
    case CfrOptions::Predictive: avg_w = t * t; break;
    case CfrOptions::Linear: pos_w = neg_w = avg_w = t / (t + 1); break;
    case CfrOptions::Discounted:
      pos_w = std::pow(t, o_.alpha) / (std::pow(t, o_.alpha) + 1);
      neg_w = std::pow(t, o_.beta) / (std::pow(t, o_.beta) + 1);
      avg_w = std::pow(t / (t + 1), o_.gamma);
      break;
  }
  bool decay = o_.variant == CfrOptions::Linear || o_.variant == CfrOptions::Discounted;
  bool clip = o_.variant == CfrOptions::Plus || o_.variant == CfrOptions::Predictive;
  // Averages use the strategies that were just played.
  for (size_t i = 0; i < g_.infos.size(); ++i) {
    const auto& is = g_.infos[i];
    if (player >= 0 && is.player != player) continue;
    double own;
    if (o_.bucket.empty()) {
      own = reach_[size_t(is.nodes[0]) * np + size_t(is.player)];
    } else {  // own reach may differ between nodes of a merged set
      own = 0;
      for (int n : is.nodes) own += reach_[size_t(n) * np + size_t(is.player)] * chance[size_t(n)];
    }
    for (int a = 0; a < is.size(); ++a) sum_[slot(int(i)) + size_t(a)] += (decay ? 1 : avg_w) * own * cur_[slot(int(i)) + size_t(a)];
  }
  for (size_t b = 0; b < size_.size(); ++b) {
    if (player >= 0 && owner_[b] != player) continue;
    for (int a = 0; a < size_[b]; ++a) {
      size_t k = size_t(block_base_[b] + a);
      regret_[k] += inst_[k];
      if (clip) regret_[k] = std::max(0.0, regret_[k]);
      if (decay) {
        regret_[k] *= regret_[k] > 0 ? pos_w : neg_w;
        sum_[k] *= avg_w;
      }
      pred_[k] = inst_[k];
    }
  }
  refresh(player);
}
void Cfr::run(int iterations) {
  for (int i = 0; i < iterations; ++i) {
    if (o_.alternating)
      for (int p = 0; p < g_.num_players(); ++p) update(p);
    else update(-1);
    ++t_;
  }
}
Strategy Cfr::average() const {
  Strategy s(static_cast<size_t>(g_.strategy_size));
  for (size_t i = 0; i < g_.infos.size(); ++i) {
    const auto& is = g_.infos[i];
    double tot = 0;
    for (int a = 0; a < is.size(); ++a) tot += sum_[slot(int(i)) + size_t(a)];
    for (int a = 0; a < is.size(); ++a)
      s[size_t(is.offset + a)] = tot > 0 ? sum_[slot(int(i)) + size_t(a)] / tot : 1.0 / is.size();
  }
  return s;
}
Strategy Cfr::current() const {
  Strategy s(static_cast<size_t>(g_.strategy_size));
  for (size_t i = 0; i < g_.infos.size(); ++i)
    for (int a = 0; a < g_.infos[i].size(); ++a) s[size_t(g_.infos[i].offset + a)] = cur_[slot(int(i)) + size_t(a)];
  return s;
}
double Cfr::regret_bound(int player) const {
  double t = 0;
  for (size_t b = 0; b < size_.size(); ++b) {
    if (owner_[b] != player) continue;
    double m = 0;
    for (int a = 0; a < size_[b]; ++a) m = std::max(m, regret_[size_t(block_base_[b] + a)]);
    t += m;
  }
  return t;
}
double cfr_bound(const Game& g, int t) {
  double total = 0, delta = g.payoff_range();
  for (int p = 0; p < g.num_players(); ++p) {
    double n = 0, mx = 0;
    for (const auto& i : g.infos)
      if (i.player == p) {
        ++n;
        mx = std::max(mx, double(i.size()));
      }
    total += delta * n * std::sqrt(mx) / std::sqrt(double(t));
  }
  return total;
}

// --- Monte Carlo variants -----------------------------------------------------

Mccfr::Mccfr(const Game& g, McOptions o)
    : g_(g), o_(o), rng_(o.seed), regret_(size_t(g.strategy_size), 0), sum_(size_t(g.strategy_size), 0) {
  if (o_.scheme == McOptions::Outcome && g.num_players() != 2)
    throw std::runtime_error("outcome sampling here supports two players");
  if (o_.baseline && !g.zero_sum()) throw std::runtime_error("baselines need a zero-sum game");
  if (o_.baseline) {
    base_.assign(g.child.size(), 0);
    base_n_.assign(g.child.size(), 0);
  }
  if (o_.scheme == McOptions::Chance) {
    picked_.assign(g.nodes.size(), -1);
    stamp_.assign(g.infos.size(), 0);
    frozen_.assign(size_t(g.strategy_size), 0);
  }
}
void Mccfr::match(int info, std::vector<double>& out) const {
  const auto& is = g_.infos[size_t(info)];
  out.resize(size_t(is.size()));
  double tot = 0;
  for (int a = 0; a < is.size(); ++a) tot += out[size_t(a)] = std::max(0.0, regret_[size_t(is.offset + a)]);
  for (auto& v : out) v = tot > 0 ? v / tot : 1.0 / is.size();
}
void Mccfr::note(double v) {
  ++count_;
  double d = v - mean_;
  mean_ += d / double(count_);
  m2_ += d * (v - mean_);
}
double Mccfr::external(int node, int player) {
  const Node& nd = g_.nodes[size_t(node)];
  if (nd.player == kTerminal) return g_.payoffd(node, player);
  if (nd.player == kChance) {
    std::vector<double> p(g_.probd.begin() + nd.first, g_.probd.begin() + nd.first + nd.count);
    return external(g_.kid(node, rng_.sample(p)), player);
  }
  const auto& is = g_.infos[size_t(nd.info)];
  std::vector<double> s;
  match(nd.info, s);
  if (nd.player != player) {
    // Stochastically weighted averaging, done at the opponent's nodes.
    if (nd.player == (player + 1) % g_.num_players())
      for (int a = 0; a < is.size(); ++a) sum_[size_t(is.offset + a)] += s[size_t(a)];
    return external(g_.kid(node, rng_.sample(s)), player);
  }
  std::vector<double> v(static_cast<size_t>(nd.count));
  double ev = 0;
  for (int a = 0; a < nd.count; ++a) {
    v[size_t(a)] = external(g_.kid(node, a), player);
    ev += s[size_t(a)] * v[size_t(a)];
  }
  for (int a = 0; a < nd.count; ++a) regret_[size_t(is.offset + a)] += v[size_t(a)] - ev;
  return ev;
}
// Outcome sampling. `own`, `opp` (including chance) are reach products and
// `sample` the probability of sampling this node. Returns the baseline-corrected
// estimate of the node's value for `player`.
double Mccfr::outcome(int node, int player, double own, double opp, double sample) {
  const Node& nd = g_.nodes[size_t(node)];
  if (nd.player == kTerminal) return g_.payoffd(node, player);
  std::vector<double> s;
  double sign = player == 0 ? 1 : -1;  // baselines are stored for player 0
  if (nd.player == kChance) {
    s.assign(g_.probd.begin() + nd.first, g_.probd.begin() + nd.first + nd.count);
  } else {
    match(nd.info, s);
  }
  std::vector<double> q = s;
  if (nd.player == player)
    for (auto& x : q) x = o_.epsilon / nd.count + (1 - o_.epsilon) * x;
  int a = rng_.sample(q);
  size_t k = size_t(nd.first + a);
  bool mine = nd.player == player;
  double r = outcome(g_.kid(node, a), player, mine ? own * s[size_t(a)] : own, mine ? opp : opp * s[size_t(a)],
                      sample * q[size_t(a)]);
  auto estimate = [&](int b) {
    double bl = o_.baseline ? sign * base_[size_t(nd.first + b)] : 0;
    return b == a ? bl + (r - bl) / q[size_t(a)] : bl;
  };
  double ev = 0;
  for (int b = 0; b < nd.count; ++b) ev += s[size_t(b)] * estimate(b);
  if (mine) {
    const auto& is = g_.infos[size_t(nd.info)];
    double w = opp / sample;
    for (int b = 0; b < nd.count; ++b) {
      regret_[size_t(is.offset + b)] += w * (estimate(b) - ev);
      sum_[size_t(is.offset + b)] += own / sample * s[size_t(b)];
    }
  }
  if (o_.baseline) {
    int& n = base_n_[k];
    if (n < 50) ++n;  // exponential average with a long warm-up
    base_[k] += (sign * r - base_[k]) / n;
  }
  return ev;
}
// Chance sampling: one outcome per chance node per iteration, players full width.
double Mccfr::chance_vector(int node, int player, double own, double opp) {
  const Node& nd = g_.nodes[size_t(node)];
  if (nd.player == kTerminal) return g_.payoffd(node, player);
  if (nd.player == kChance) {
    int& pk = picked_[size_t(node)];
    if (pk < 0) {
      std::vector<double> p(g_.probd.begin() + nd.first, g_.probd.begin() + nd.first + nd.count);
      pk = rng_.sample(p);
    }
    return chance_vector(g_.kid(node, pk), player, own, opp);
  }
  const auto& is = g_.infos[size_t(nd.info)];
  // The strategy is frozen at the first visit of an iteration, because one
  // information set can be reached through several nodes.
  if (stamp_[size_t(nd.info)] != epoch_) {
    stamp_[size_t(nd.info)] = epoch_;
    std::vector<double> m;
    match(nd.info, m);
    std::copy(m.begin(), m.end(), frozen_.begin() + is.offset);
  }
  const double* s = &frozen_[size_t(is.offset)];
  double ev = 0;
  std::vector<double> v(static_cast<size_t>(nd.count));
  bool mine = nd.player == player;
  for (int a = 0; a < nd.count; ++a) {
    v[size_t(a)] = chance_vector(g_.kid(node, a), player, mine ? own * s[a] : own, mine ? opp : opp * s[a]);
    ev += s[size_t(a)] * v[size_t(a)];
  }
  if (mine)
    for (int a = 0; a < nd.count; ++a) {
      regret_[size_t(is.offset + a)] += opp * (v[size_t(a)] - ev);
      sum_[size_t(is.offset + a)] += own * s[a];
    }
  return ev;
}
void Mccfr::run(long iterations) {
  for (long i = 0; i < iterations; ++i) {
    if (o_.scheme == McOptions::Chance) std::fill(picked_.begin(), picked_.end(), -1);
    for (int p = 0; p < g_.num_players(); ++p) {
      double v = 0;
      ++epoch_;
      if (o_.scheme == McOptions::External) v = external(0, p);
      else if (o_.scheme == McOptions::Outcome) v = outcome(0, p, 1, 1, 1);
      else v = chance_vector(0, p, 1, 1);
      if (p == 0) note(v);
    }
    ++t_;
  }
}
Strategy Mccfr::average() const {
  Strategy s(static_cast<size_t>(g_.strategy_size));
  for (const auto& is : g_.infos) {
    double tot = 0;
    for (int a = 0; a < is.size(); ++a) tot += sum_[size_t(is.offset + a)];
    for (int a = 0; a < is.size(); ++a) s[size_t(is.offset + a)] = tot > 0 ? sum_[size_t(is.offset + a)] / tot : 1.0 / is.size();
  }
  return s;
}

}  // namespace fw
