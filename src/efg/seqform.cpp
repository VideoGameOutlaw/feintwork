#include <algorithm>
#include <map>
#include <stdexcept>

#include "efg/solvers.hpp"

namespace fw {

SequenceForm sequence_form(const Game& g) {
  if (g.num_players() != 2) throw std::runtime_error("the sequence form here needs exactly two players");
  auto rec = check_perfect_recall(g);
  if (!rec.perfect) throw std::runtime_error("perfect recall required: " + rec.why);
  SequenceForm f;
  auto parent = infoset_parent_seq(g);
  f.first_seq.assign(g.infos.size(), -1);
  f.parent_seq.assign(g.infos.size(), 0);
  std::vector<int> seq_of(static_cast<size_t>(g.strategy_size), -1);
  for (auto& s : f.seqs) s.push_back({});
  for (size_t i = 0; i < g.infos.size(); ++i) {
    const auto& is = g.infos[i];
    f.infos[is.player].push_back(int(i));
    f.first_seq[i] = int(f.seqs[is.player].size());
    for (int a = 0; a < is.size(); ++a) {
      seq_of[size_t(is.offset + a)] = int(f.seqs[is.player].size());
      f.seqs[is.player].push_back({int(i), a, 0});
    }
  }
  for (size_t i = 0; i < g.infos.size(); ++i) {
    int ps = parent[i] < 0 ? 0 : seq_of[size_t(parent[i])];
    f.parent_seq[i] = ps;
    for (int a = 0; a < g.infos[i].size(); ++a) f.seqs[g.infos[i].player][size_t(f.first_seq[i] + a)].parent = ps;
  }
  std::vector<int> s0(g.nodes.size(), 0), s1(g.nodes.size(), 0);
  std::vector<Rat> reach(g.nodes.size(), Rat(1));
  std::map<std::pair<int, int>, Rat> acc;
  for (size_t n = 0; n < g.nodes.size(); ++n) {
    const Node& nd = g.nodes[n];
    if (nd.player == kTerminal) {
      const Rat& u = g.payoff(int(n), 0);
      if (!u.is_zero()) acc[{s0[n], s1[n]}] += reach[n] * u;
      continue;
    }
    for (int a = 0; a < nd.count; ++a) {
      size_t c = size_t(g.kid(int(n), a));
      s0[c] = s0[n];
      s1[c] = s1[n];
      reach[c] = reach[n];
      if (nd.player == kChance) reach[c] *= g.prob[size_t(nd.first + a)];
      else (nd.player == 0 ? s0 : s1)[c] = f.first_seq[size_t(nd.info)] + a;
    }
  }
  for (auto& [k, w] : acc)
    if (!w.is_zero()) f.entries.push_back({k.first, k.second, w});
  return f;
}

namespace {

// Behavioural strategy of one player from a realisation plan.
void to_behaviour(const Game& g, const SequenceForm& f, int player, const RVec& plan, RVec& out) {
  for (int i : f.infos[player]) {
    const auto& is = g.infos[size_t(i)];
    Rat total;
    for (int a = 0; a < is.size(); ++a) total += plan[size_t(f.first_seq[size_t(i)] + a)];
    for (int a = 0; a < is.size(); ++a)
      out[size_t(is.offset + a)] =
          total.is_zero() ? Rat(Int(1), Int(is.size())) : plan[size_t(f.first_seq[size_t(i)] + a)] / total;
  }
}

// Player 0's program, after merging sequences and infosets into classes:
//   max p_root  s.t.  x(empty)=1, flow at each infoset of player 0,
//   p(I(s1)) - sum p(children of s1) - sum_s0 A[s0,s1] x(s0) <= 0 for each s1.
// Class sizes weight the sums; identity classes give the plain program.
struct Classes {
  std::vector<int> s[2];  // per sequence
  std::vector<int> i[2];  // per position in f.infos[p]
  int ns[2] = {0, 0}, ni[2] = {0, 0};
};

void solve_classes(const Game& g, const SequenceForm& f, const Classes& c, ExactSolution& out) {
  size_t nx = size_t(c.ns[0]), np = size_t(c.ni[1]) + 1;
  std::vector<int> size_s[2], size_i[2], rep_s[2], rep_i[2];
  for (int p = 0; p < 2; ++p) {
    size_s[p].assign(size_t(c.ns[p]), 0);
    rep_s[p].assign(size_t(c.ns[p]), -1);
    size_i[p].assign(size_t(c.ni[p]), 0);
    rep_i[p].assign(size_t(c.ni[p]), -1);
    for (size_t k = 0; k < c.s[p].size(); ++k) {
      ++size_s[p][size_t(c.s[p][k])];
      rep_s[p][size_t(c.s[p][k])] = int(k);
    }
    for (size_t k = 0; k < c.i[p].size(); ++k) {
      ++size_i[p][size_t(c.i[p][k])];
      rep_i[p][size_t(c.i[p][k])] = int(k);
    }
  }
  Lp lp(nx + np);
  for (size_t k = 0; k < np; ++k) lp.free[nx + k] = 1;
  size_t root = nx + np - 1;
  lp.c[root] = Rat(1);
  std::vector<int> pos1(g.infos.size(), -1);
  for (size_t k = 0; k < f.infos[1].size(); ++k) pos1[size_t(f.infos[1][k])] = int(k);
  // One row per class of player 1 sequences, written for a representative.
  size_t row1 = 0;
  std::vector<std::vector<std::pair<int, const Rat*>>> by1(f.seqs[1].size());
  for (const auto& e : f.entries) by1[size_t(e.s1)].push_back({e.s0, &e.w});
  std::vector<std::vector<int>> kids1(f.seqs[1].size());
  for (int i : f.infos[1]) kids1[size_t(f.parent_seq[size_t(i)])].push_back(i);
  for (int k = 0; k < c.ns[1]; ++k) {
    int s = rep_s[1][size_t(k)];
    auto& r = lp.row(Rel::Le, Rat(0));
    if (s == 0) r[root] += Rat(1);
    else r[nx + size_t(c.i[1][size_t(pos1[size_t(f.seqs[1][size_t(s)].info)])])] += Rat(1);
    for (int i : kids1[size_t(s)]) r[nx + size_t(c.i[1][size_t(pos1[size_t(i)])])] -= Rat(1);
    for (auto [s0, w] : by1[size_t(s)]) r[size_t(c.s[0][size_t(s0)])] -= *w;
  }
  row1 = lp.a.size();
  lp.row(Rel::Eq, Rat(1))[size_t(c.s[0][0])] = Rat(1);
  for (int k = 0; k < c.ni[0]; ++k) {
    int i = f.infos[0][size_t(rep_i[0][size_t(k)])];
    auto& r = lp.row(Rel::Eq, Rat(0));
    for (int a = 0; a < g.infos[size_t(i)].size(); ++a) r[size_t(c.s[0][size_t(f.first_seq[size_t(i)] + a)])] += Rat(1);
    r[size_t(c.s[0][size_t(f.parent_seq[size_t(i)])])] -= Rat(1);
  }
  LpResult res = solve_lp(lp);
  if (res.status != LpResult::Optimal) throw std::logic_error("sequence-form program has no optimum");
  out.value = res.value;
  out.pivots = res.pivots;
  out.rows = lp.a.size();
  out.cols = lp.vars();
  RVec x(f.seqs[0].size()), y(f.seqs[1].size());
  for (size_t k = 0; k < x.size(); ++k) x[k] = res.x[size_t(c.s[0][k])];
  // A class row stands for all of its members, so its dual is shared equally.
  for (size_t k = 0; k < y.size(); ++k) {
    size_t cl = size_t(c.s[1][k]);
    y[k] = res.dual[cl] / Rat(size_s[1][cl]);
  }
  (void)row1;
  out.strategy.assign(size_t(g.strategy_size), Rat());
  to_behaviour(g, f, 0, x, out.strategy);
  to_behaviour(g, f, 1, y, out.strategy);
  out.certified = best_response_value_exact(g, out.strategy, 0) == out.value &&
                  best_response_value_exact(g, out.strategy, 1) == -out.value;
}

Classes identity(const SequenceForm& f) {
  Classes c;
  for (int p = 0; p < 2; ++p) {
    c.ns[p] = int(f.seqs[p].size());
    c.ni[p] = int(f.infos[p].size());
    for (int k = 0; k < c.ns[p]; ++k) c.s[p].push_back(k);
    for (int k = 0; k < c.ni[p]; ++k) c.i[p].push_back(k);
  }
  return c;
}

// Coarsest equitable partition of the program's rows and columns: two
// sequences (or infosets) share a class only if they see every other class
// with the same total coefficient. Averaging an optimal solution over such
// classes keeps it feasible and optimal, so the reduction is lossless.
Classes refine(const Game& g, const SequenceForm& f) {
  Classes c;
  for (int p = 0; p < 2; ++p) {
    c.s[p].assign(f.seqs[p].size(), 1);
    c.s[p][0] = 0;
    c.ns[p] = f.seqs[p].size() > 1 ? 2 : 1;
    c.i[p].assign(f.infos[p].size(), 0);
    c.ni[p] = f.infos[p].empty() ? 0 : 1;
  }
  std::vector<int> pos(g.infos.size());
  for (int p = 0; p < 2; ++p)
    for (size_t k = 0; k < f.infos[p].size(); ++k) pos[size_t(f.infos[p][k])] = int(k);
  std::vector<std::vector<std::pair<int, const Rat*>>> adj[2];
  adj[0].resize(f.seqs[0].size());
  adj[1].resize(f.seqs[1].size());
  for (const auto& e : f.entries) {
    adj[0][size_t(e.s0)].push_back({e.s1, &e.w});
    adj[1][size_t(e.s1)].push_back({e.s0, &e.w});
  }
  std::vector<std::vector<int>> kids[2];
  for (int p = 0; p < 2; ++p) {
    kids[p].resize(f.seqs[p].size());
    for (int i : f.infos[p]) kids[p][size_t(f.parent_seq[size_t(i)])].push_back(pos[size_t(i)]);
  }
  while (true) {
    int before = c.ns[0] + c.ns[1] + c.ni[0] + c.ni[1];
    Classes d = c;
    for (int p = 0; p < 2; ++p) {
      using Key = std::pair<std::vector<int>, std::vector<std::pair<int, Rat>>>;
      std::map<Key, int> ids;
      for (size_t k = 0; k < f.seqs[p].size(); ++k) {
        Key key;
        key.first.push_back(c.s[p][k]);
        key.first.push_back(k ? c.i[p][size_t(pos[size_t(f.seqs[p][k].info)])] : -1);
        std::vector<int> ch;
        for (int i : kids[p][k]) ch.push_back(c.i[p][size_t(i)]);
        std::sort(ch.begin(), ch.end());
        key.first.insert(key.first.end(), ch.begin(), ch.end());
        std::map<int, Rat> w;
        for (auto [o, r] : adj[p][k]) w[c.s[1 - p][size_t(o)]] += *r;
        for (auto& [cl, r] : w)
          if (!r.is_zero()) key.second.emplace_back(cl, r);
        d.s[p][k] = ids.try_emplace(std::move(key), int(ids.size())).first->second;
      }
      d.ns[p] = int(ids.size());
      std::map<std::vector<int>, int> iid;
      for (size_t k = 0; k < f.infos[p].size(); ++k) {
        int i = f.infos[p][k];
        std::vector<int> key;
        for (int a = 0; a < g.infos[size_t(i)].size(); ++a) key.push_back(c.s[p][size_t(f.first_seq[size_t(i)] + a)]);
        std::sort(key.begin(), key.end());
        key.push_back(c.s[p][size_t(f.parent_seq[size_t(i)])]);
        key.push_back(c.i[p][k]);
        d.i[p][k] = iid.try_emplace(std::move(key), int(iid.size())).first->second;
      }
      d.ni[p] = int(iid.size());
    }
    c = std::move(d);
    if (c.ns[0] + c.ns[1] + c.ni[0] + c.ni[1] == before) return c;
  }
}

void need_zero_sum(const Game& g) {
  if (!g.zero_sum()) throw std::runtime_error("this method needs a two-player zero-sum game");
}

}  // namespace

ExactSolution solve_sequence_form(const Game& g) {
  need_zero_sum(g);
  SequenceForm f = sequence_form(g);
  ExactSolution out;
  solve_classes(g, f, identity(f), out);
  return out;
}
ReducedSolution solve_symmetry_reduced(const Game& g) {
  need_zero_sum(g);
  SequenceForm f = sequence_form(g);
  Classes c = refine(g, f);
  ReducedSolution out;
  out.classes0 = size_t(c.ns[0]);
  out.classes1 = size_t(c.ns[1]);
  out.seqs0 = f.seqs[0].size();
  out.seqs1 = f.seqs[1].size();
  solve_classes(g, f, c, out);
  return out;
}

}  // namespace fw
