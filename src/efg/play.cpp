// Fictitious play, tabular self-play, strategic form, clustering, purification.
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include "efg/solvers.hpp"

namespace fw {
namespace {

// Own-reach of every infoset under a behavioural profile.
std::vector<double> own_reach(const Game& g, const Strategy& s, const std::vector<int>& parent) {
  std::vector<double> seq(static_cast<size_t>(g.strategy_size), -1), r(g.infos.size());
  // Parents may have larger indices than children, so resolve on demand.
  std::vector<int> owner(static_cast<size_t>(g.strategy_size));
  for (size_t i = 0; i < g.infos.size(); ++i)
    for (int a = 0; a < g.infos[i].size(); ++a) owner[size_t(g.infos[i].offset + a)] = int(i);
  auto reach = [&](auto&& self, size_t i) -> double {
    int p = parent[i];
    if (p < 0) return 1;
    if (seq[size_t(p)] < 0) seq[size_t(p)] = self(self, size_t(owner[size_t(p)])) * s[size_t(p)];
    return seq[size_t(p)];
  };
  for (size_t i = 0; i < r.size(); ++i) r[i] = reach(reach, i);
  return r;
}

}  // namespace

Strategy fictitious_play(const Game& g, int iterations, const std::function<void(int, const Strategy&)>& probe) {
  Strategy avg = uniform_strategy(g);
  auto parent = infoset_parent_seq(g);
  for (int t = 1; t <= iterations; ++t) {
    Strategy br(avg.size(), 0);
    for (int p = 0; p < g.num_players(); ++p) {
      auto b = best_response(g, avg, p);
      for (size_t i = 0; i < g.infos.size(); ++i)
        if (g.infos[i].player == p) br[size_t(g.infos[i].offset + std::max(0, b.choice[i]))] = 1;
    }
    // Mixing realisation plans with weight 1/(t+1), expressed behaviourally.
    double w = 1.0 / (t + 1);
    auto ra = own_reach(g, avg, parent), rb = own_reach(g, br, parent);
    for (size_t i = 0; i < g.infos.size(); ++i) {
      double x = (1 - w) * ra[i], y = w * rb[i];
      if (x + y <= 0) continue;
      for (int a = 0; a < g.infos[i].size(); ++a) {
        size_t k = size_t(g.infos[i].offset + a);
        avg[k] = (x * avg[k] + y * br[k]) / (x + y);
      }
    }
    if (probe) probe(t, avg);
  }
  return avg;
}

Strategy tabular_nfsp(const Game& g, long episodes, uint64_t seed, double anticipatory) {
  Rng rng(seed);
  size_t k = size_t(g.strategy_size);
  std::vector<double> q(k, 0), count(k, 0), tries(k, 0);
  size_t np = g.players.size();
  struct Step {
    int info, act;
  };
  for (long e = 0; e < episodes; ++e) {
    double eps = 0.3 / std::sqrt(1.0 + double(e) / 2000.0);
    // Each player decides for the whole episode whether to play its greedy
    // response (and record it) or its average policy.
    std::vector<char> greedy(np);
    for (auto& x : greedy) x = rng.unit() < anticipatory;
    std::vector<std::vector<Step>> path(np);
    int n = 0;
    while (g.nodes[size_t(n)].player != kTerminal) {
      const Node& nd = g.nodes[size_t(n)];
      int a = 0;
      if (nd.player == kChance) {
        std::vector<double> p(g.probd.begin() + nd.first, g.probd.begin() + nd.first + nd.count);
        a = rng.sample(p);
      } else {
        const auto& is = g.infos[size_t(nd.info)];
        size_t o = size_t(is.offset);
        if (greedy[size_t(nd.player)]) {
          if (rng.unit() < eps) {
            a = int(rng.below(uint64_t(is.size())));
          } else {
            for (int b = 1; b < is.size(); ++b)
              if (q[o + size_t(b)] > q[o + size_t(a)]) a = b;
          }
          count[o + size_t(a)] += 1;
        } else {
          double tot = 0;
          std::vector<double> p(size_t(is.size()));
          for (int b = 0; b < is.size(); ++b) tot += p[size_t(b)] = count[o + size_t(b)];
          for (auto& x : p) x = tot > 0 ? x / tot : 1.0 / is.size();
          a = rng.sample(p);
        }
        path[size_t(nd.player)].push_back({nd.info, a});
      }
      n = g.kid(n, a);
    }
    for (size_t p = 0; p < np; ++p) {
      // Backward Q updates: the last step sees the payoff, earlier steps the
      // best current value of the next own infoset.
      double target = g.payoffd(n, int(p));
      for (size_t i = path[p].size(); i-- > 0;) {
        const auto& is = g.infos[size_t(path[p][i].info)];
        size_t x = size_t(is.offset + path[p][i].act);
        tries[x] += 1;
        q[x] += (target - q[x]) * std::max(0.02, 1.0 / tries[x]);
        target = q[size_t(is.offset)];
        for (int b = 1; b < is.size(); ++b) target = std::max(target, q[size_t(is.offset + b)]);
      }
    }
  }
  Strategy s(k);
  for (const auto& is : g.infos) {
    double tot = 0;
    for (int a = 0; a < is.size(); ++a) tot += count[size_t(is.offset + a)];
    for (int a = 0; a < is.size(); ++a) s[size_t(is.offset + a)] = tot > 0 ? count[size_t(is.offset + a)] / tot : 1.0 / is.size();
  }
  return s;
}

PureStrategies pure_strategies(const Game& g, int player, size_t limit) {
  auto parent = infoset_parent_seq(g);
  std::vector<int> mine;
  std::map<int, std::vector<int>> under;  // parent sequence -> infosets
  for (size_t i = 0; i < g.infos.size(); ++i)
    if (g.infos[i].player == player) under[parent[i]].push_back(int(i));
  PureStrategies out;
  std::vector<int> cur(g.infos.size(), -1);
  // Depth-first over pending infosets; unreached ones stay undecided.
  auto rec = [&](auto&& self, std::vector<int> pending) -> void {
    if (pending.empty()) {
      if (out.choice.size() >= limit) throw std::runtime_error("more than " + std::to_string(limit) + " pure strategies");
      out.choice.push_back(cur);
      return;
    }
    int i = pending.back();
    pending.pop_back();
    const auto& is = g.infos[size_t(i)];
    for (int a = 0; a < is.size(); ++a) {
      cur[size_t(i)] = a;
      auto next = pending;
      auto it = under.find(is.offset + a);
      if (it != under.end()) next.insert(next.end(), it->second.begin(), it->second.end());
      self(self, std::move(next));
    }
    cur[size_t(i)] = -1;
  };
  rec(rec, under.count(-1) ? under[-1] : std::vector<int>{});
  return out;
}
Rat pure_value(const Game& g, const RVec& s, int player, const std::vector<int>& choice) {
  RVec t = s;
  for (size_t i = 0; i < g.infos.size(); ++i) {
    if (g.infos[i].player != player) continue;
    for (int a = 0; a < g.infos[i].size(); ++a) t[size_t(g.infos[i].offset + a)] = Rat(a == std::max(0, choice[i]) ? 1 : 0);
  }
  return expected_values_exact(g, t)[size_t(player)];
}
NormalForm reduced_normal_form(const Game& g, size_t cell_limit) {
  auto rec = check_perfect_recall(g);
  if (!rec.perfect) throw std::runtime_error("perfect recall required: " + rec.why);
  size_t np = g.players.size();
  std::vector<PureStrategies> ps;
  NormalForm f;
  size_t cells = 1;
  for (size_t p = 0; p < np; ++p) {
    ps.push_back(pure_strategies(g, int(p)));
    f.sizes.push_back(int(ps[p].choice.size()));
    cells *= ps[p].choice.size();
    if (cells > cell_limit) throw std::runtime_error("the strategic form has more than " + std::to_string(cell_limit) + " cells");
  }
  f.pay.assign(np, RVec(cells));
  // For every leaf, find which pure strategies of each player allow it, then
  // add its payoff to the product of those sets.
  std::vector<Rat> reach(g.nodes.size(), Rat(1));
  for (size_t n = 0; n < g.nodes.size(); ++n) {
    const Node& nd = g.nodes[n];
    for (int a = 0; a < nd.count; ++a)
      reach[size_t(g.kid(int(n), a))] = nd.player == kChance ? reach[n] * g.prob[size_t(nd.first + a)] : reach[n];
    if (nd.player != kTerminal) continue;
    std::vector<std::vector<int>> ok(np);
    for (size_t p = 0; p < np; ++p)
      for (size_t k = 0; k < ps[p].choice.size(); ++k) {
        bool fits = true;
        for (int c = int(n), q = nd.parent; q >= 0 && fits; c = q, q = g.nodes[size_t(q)].parent) {
          const Node& pn = g.nodes[size_t(q)];
          if (pn.player == int(p)) fits = ps[p].choice[k][size_t(pn.info)] == g.nodes[size_t(c)].parent_act;
        }
        if (fits) ok[p].push_back(int(k));
      }
    std::vector<size_t> it(np, 0);
    bool any = true;
    for (const auto& v : ok) any = any && !v.empty();
    while (any) {
      size_t cell = 0;
      for (size_t p = 0; p < np; ++p) cell = cell * size_t(f.sizes[p]) + size_t(ok[p][it[p]]);
      for (size_t p = 0; p < np; ++p) f.pay[p][cell] += reach[n] * g.payoff(int(n), int(p));
      size_t p = np;
      while (p > 0 && ++it[p - 1] == ok[p - 1].size()) it[--p] = 0;
      if (p == 0) break;
    }
  }
  return f;
}

std::vector<int> cluster_infosets(const Game& g, int clusters) {
  Strategy u = uniform_strategy(g);
  size_t np = g.players.size();
  std::vector<double> val(g.nodes.size() * np), reach(g.nodes.size(), 1);
  for (size_t n = g.nodes.size(); n-- > 0;) {
    const Node& nd = g.nodes[n];
    for (size_t p = 0; p < np; ++p) {
      if (nd.player == kTerminal) val[n * np + p] = g.payoffd(int(n), int(p));
      for (int a = 0; a < nd.count; ++a) {
        double w = nd.player == kChance ? g.probd[size_t(nd.first + a)] : 1.0 / nd.count;
        val[n * np + p] += w * val[size_t(g.kid(int(n), a)) * np + p];
      }
    }
  }
  for (size_t n = 0; n < g.nodes.size(); ++n)
    for (int a = 0; a < g.nodes[n].count; ++a)
      reach[size_t(g.kid(int(n), a))] = reach[n] * (g.nodes[n].player == kChance ? g.probd[size_t(g.nodes[n].first + a)] : 1);
  std::map<std::pair<int, std::vector<std::string>>, std::vector<int>> shapes;
  for (size_t i = 0; i < g.infos.size(); ++i) shapes[{g.infos[i].player, g.infos[i].actions}].push_back(int(i));
  std::vector<int> bucket(g.infos.size());
  int next = 0;
  for (auto& [key, members] : shapes) {
    size_t d = key.second.size();
    std::vector<std::vector<double>> f;
    for (int i : members) {
      std::vector<double> v(d, 0);
      double tot = 0;
      for (int n : g.infos[size_t(i)].nodes) {
        tot += reach[size_t(n)];
        for (size_t a = 0; a < d; ++a) v[a] += reach[size_t(n)] * val[size_t(g.kid(n, int(a))) * np + size_t(key.first)];
      }
      for (auto& x : v) x /= tot;
      f.push_back(std::move(v));
    }
    auto dist = [&](const std::vector<double>& a, const std::vector<double>& b) {
      double s = 0;
      for (size_t k = 0; k < d; ++k) s += (a[k] - b[k]) * (a[k] - b[k]);
      return s;
    };
    // Farthest-point seeding keeps the result deterministic.
    std::vector<std::vector<double>> c{f[0]};
    while (int(c.size()) < clusters) {
      size_t best = 0;
      double bd = -1;
      for (size_t k = 0; k < f.size(); ++k) {
        double m = 1e300;
        for (const auto& x : c) m = std::min(m, dist(f[k], x));
        if (m > bd + 1e-12) {
          bd = m;
          best = k;
        }
      }
      if (bd < 1e-12) break;
      c.push_back(f[best]);
    }
    std::vector<int> as(f.size(), 0);
    for (int it = 0; it < 50; ++it) {
      bool moved = false;
      for (size_t k = 0; k < f.size(); ++k) {
        int b = 0;
        for (int j = 1; j < int(c.size()); ++j)
          if (dist(f[k], c[size_t(j)]) < dist(f[k], c[size_t(b)]) - 1e-12) b = j;
        moved = moved || as[k] != b;
        as[k] = b;
      }
      for (size_t j = 0; j < c.size(); ++j) {
        std::vector<double> m(d, 0);
        double w = 0;
        for (size_t k = 0; k < f.size(); ++k)
          if (as[k] == int(j)) {
            ++w;
            for (size_t a = 0; a < d; ++a) m[a] += f[k][a];
          }
        if (w > 0)
          for (size_t a = 0; a < d; ++a) c[j][a] = m[a] / w;
      }
      if (!moved) break;
    }
    std::vector<int> id(c.size(), -1);
    for (size_t k = 0; k < f.size(); ++k) {
      int& x = id[size_t(as[k])];
      if (x < 0) x = next++;
      bucket[size_t(members[k])] = x;
    }
  }
  return bucket;
}

Strategy purify(const Game& g, const Strategy& s, double threshold) {
  // threshold >= 1 keeps only the likeliest option; smaller values drop options
  // below the threshold and renormalise.
  Strategy r(s.size(), 0);
  for (const auto& is : g.infos) {
    size_t o = size_t(is.offset);
    int best = 0;
    double tot = 0;
    for (int a = 0; a < is.size(); ++a) {
      if (s[o + size_t(a)] > s[o + size_t(best)]) best = a;
      if (s[o + size_t(a)] >= threshold) tot += s[o + size_t(a)];
    }
    if (tot <= 0) {
      r[o + size_t(best)] = 1;
      continue;
    }
    for (int a = 0; a < is.size(); ++a)
      if (s[o + size_t(a)] >= threshold) r[o + size_t(a)] = s[o + size_t(a)] / tot;
  }
  return r;
}

}  // namespace fw
