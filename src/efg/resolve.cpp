// Subgame decomposition with safe (gadget) and unsafe re-solving, all exact.
#include <algorithm>
#include <map>
#include <numeric>
#include <stdexcept>

#include "efg/solvers.hpp"

namespace fw {
namespace {

struct Dsu {
  std::vector<int> p;
  explicit Dsu(size_t n) : p(n) { std::iota(p.begin(), p.end(), 0); }
  int find(int x) {
    while (p[size_t(x)] != x) x = p[size_t(x)] = p[size_t(p[size_t(x)])];
    return x;
  }
  void join(int a, int b) { p[size_t(find(a))] = find(b); }
};

// Builds small games out of copies of subtrees.
class Assembler {
 public:
  explicit Assembler(const Game& src) : src_(src) {
    g_.name = src.name + " (part)";
    g_.players = src.players;
  }
  int node(int parent, int act) {
    Node n;
    n.parent = parent;
    n.parent_act = act;
    g_.nodes.push_back(n);
    int id = int(g_.nodes.size()) - 1;
    if (parent >= 0) g_.child[size_t(g_.nodes[size_t(parent)].first + act)] = id;
    return id;
  }
  void open(int n, int player, int info, int count) {
    Node& nd = g_.nodes[size_t(n)];
    nd.player = player;
    nd.info = info;
    nd.first = int(g_.child.size());
    nd.count = count;
    g_.child.resize(g_.child.size() + size_t(count), -1);
    g_.prob.resize(g_.child.size());
    g_.edge.resize(g_.child.size());
  }
  void set_prob(int n, int act, Rat p) { g_.prob[size_t(g_.nodes[size_t(n)].first + act)] = std::move(p); }
  void leaf(int n, const RVec& pay) {
    g_.nodes[size_t(n)].pay = int(g_.pay.size());
    g_.pay.insert(g_.pay.end(), pay.begin(), pay.end());
  }
  int info(int player, std::string label, std::vector<std::string> actions) {
    Infoset i;
    i.player = player;
    i.label = std::move(label);
    i.actions = std::move(actions);
    g_.infos.push_back(std::move(i));
    return int(g_.infos.size()) - 1;
  }
  void copy(int from, int parent, int act) {
    int id = node(parent, act);
    const Node& nd = src_.nodes[size_t(from)];
    if (nd.player == kTerminal) {
      RVec pay;
      for (int p = 0; p < src_.num_players(); ++p) pay.push_back(src_.payoff(from, p));
      leaf(id, pay);
      return;
    }
    int inf = -1;
    if (nd.player >= 0) {
      auto [it, fresh] = map_.try_emplace(nd.info, 0);
      if (fresh) it->second = info(nd.player, src_.infos[size_t(nd.info)].label, src_.infos[size_t(nd.info)].actions);
      inf = it->second;
    }
    open(id, nd.player, inf, nd.count);
    for (int a = 0; a < nd.count; ++a) {
      if (nd.player == kChance) set_prob(id, a, src_.prob[size_t(nd.first + a)]);
      copy(src_.kid(from, a), id, a);
    }
  }
  const std::map<int, int>& mapping() const { return map_; }
  Game& finish() {
    g_.finish();
    return g_;
  }

 private:
  const Game& src_;
  Game g_;
  std::map<int, int> map_;
};

}  // namespace

std::vector<Subgame> find_subgames(const Game& g, int depth, int resolver) {
  std::vector<int> dep(g.nodes.size(), 0), root(g.nodes.size(), -1), roots;
  for (size_t n = 0; n < g.nodes.size(); ++n) {
    const Node& nd = g.nodes[n];
    if (nd.parent >= 0) {
      dep[n] = dep[size_t(nd.parent)] + 1;
      root[n] = root[size_t(nd.parent)];
    }
    if (dep[n] == depth && nd.player != kTerminal) {
      root[n] = int(roots.size());
      roots.push_back(int(n));
    }
  }
  Dsu all(roots.size()), opp(roots.size());
  for (const auto& i : g.infos) {
    int first = root[size_t(i.nodes[0])];
    for (int n : i.nodes) {
      int r = root[size_t(n)];
      if ((r < 0) != (first < 0)) throw std::runtime_error("the cut at this depth splits information set [" + i.label + "]");
      if (r < 0) continue;
      all.join(first, r);
      if (i.player != resolver) opp.join(first, r);
    }
  }
  std::map<int, size_t> id;
  std::vector<Subgame> out;
  for (size_t r = 0; r < roots.size(); ++r) {
    auto [it, fresh] = id.try_emplace(all.find(int(r)), out.size());
    if (fresh) out.emplace_back();
    out[it->second].roots.push_back(roots[r]);
  }
  for (auto& sg : out) {
    std::map<int, size_t> gid;
    for (int n : sg.roots) {
      int r = root[size_t(n)];
      auto [it, fresh] = gid.try_emplace(opp.find(r), sg.groups.size());
      if (fresh) sg.groups.emplace_back();
      sg.groups[it->second].push_back(n);
    }
  }
  for (size_t i = 0; i < g.infos.size(); ++i) {
    int r = root[size_t(g.infos[i].nodes[0])];
    if (r >= 0) out[id[all.find(r)]].infos.push_back(int(i));
  }
  return out;
}

RVec resolve_subgame(const Game& g, const RVec& blue, const Subgame& sg, int resolver, bool safe) {
  if (!g.zero_sum()) throw std::runtime_error("re-solving needs a two-player zero-sum game");
  int opp = 1 - resolver;
  std::vector<Rat> reach(g.nodes.size(), Rat(1));  // everyone, or everyone but the opponent
  for (size_t n = 0; n < g.nodes.size(); ++n) {
    const Node& nd = g.nodes[n];
    for (int a = 0; a < nd.count; ++a) {
      Rat& r = reach[size_t(g.kid(int(n), a))];
      r = reach[n];
      if (nd.player == kChance) r *= g.prob[size_t(nd.first + a)];
      else if (nd.player == resolver || !safe) r *= blue[size_t(g.infos[size_t(nd.info)].offset + a)];
    }
  }
  Rat z;
  for (int r : sg.roots) z += reach[size_t(r)];
  if (z.is_zero()) return blue;
  Assembler as(g);
  int top = as.node(-1, -1);
  std::vector<std::pair<int, int>> live;  // root, group
  for (size_t k = 0; k < sg.groups.size(); ++k)
    for (int r : sg.groups[k])
      if (!reach[size_t(r)].is_zero()) live.push_back({r, int(k)});
  as.open(top, kChance, -1, int(live.size()));
  std::vector<int> group_info(sg.groups.size(), -1);
  RVec group_value(sg.groups.size());
  if (safe)
    for (size_t k = 0; k < sg.groups.size(); ++k) {
      Rat tot;
      std::vector<int> rs;
      for (int r : sg.groups[k])
        if (!reach[size_t(r)].is_zero()) {
          tot += reach[size_t(r)];
          rs.push_back(r);
        }
      if (rs.empty()) continue;
      // Opponent's best-response value inside this group against the blueprint.
      Assembler part(g);
      int t = part.node(-1, -1);
      part.open(t, kChance, -1, int(rs.size()));
      for (size_t i = 0; i < rs.size(); ++i) {
        part.set_prob(t, int(i), reach[size_t(rs[i])] / tot);
        part.copy(rs[i], t, int(i));
      }
      Game& pg = part.finish();
      RVec s(static_cast<size_t>(pg.strategy_size));
      for (auto [from, to] : part.mapping())
        for (int a = 0; a < g.infos[size_t(from)].size(); ++a)
          s[size_t(pg.infos[size_t(to)].offset + a)] = blue[size_t(g.infos[size_t(from)].offset + a)];
      group_value[k] = best_response_value_exact(pg, s, opp);
      group_info[k] = as.info(opp, "gadget " + std::to_string(k), {"stop", "enter"});
    }
  for (size_t i = 0; i < live.size(); ++i) {
    auto [r, k] = live[i];
    as.set_prob(top, int(i), reach[size_t(r)] / z);
    if (!safe) {
      as.copy(r, top, int(i));
      continue;
    }
    int c = as.node(top, int(i));
    as.open(c, opp, group_info[size_t(k)], 2);
    int stop = as.node(c, 0);
    RVec pay(2);
    pay[size_t(opp)] = group_value[size_t(k)];
    pay[size_t(resolver)] = -group_value[size_t(k)];
    as.leaf(stop, pay);
    as.copy(r, c, 1);
  }
  Game& gg = as.finish();
  ExactSolution sol = solve_sequence_form(gg);
  RVec out = blue;
  for (auto [from, to] : as.mapping()) {
    const auto& is = g.infos[size_t(from)];
    if (is.player != resolver) continue;
    for (int a = 0; a < is.size(); ++a)
      out[size_t(is.offset + a)] = sol.strategy[size_t(gg.infos[size_t(to)].offset + a)];
  }
  return out;
}

}  // namespace fw
