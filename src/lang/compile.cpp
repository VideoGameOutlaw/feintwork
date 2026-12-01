#include "lang/compile.hpp"

#include <fstream>
#include <sstream>
#include <unordered_map>

#include "lang/value.hpp"

namespace fw::lang {
namespace {

struct Op {
  enum Kind { Plain, Branch, Jump, JumpIfFalse, ForInit, ForNext, TogetherBegin, TogetherEnd } kind;
  const Stmt* st;
  int target = 0;
};

struct State {
  int pc = 0;
  Slots slots;
  std::vector<int> obs;  // per player: interned observation history
  bool together = false;
  std::vector<std::pair<unsigned, std::string>> deferred;
};

class Builder {
 public:
  Builder(const Program& p, int slots, const Options& opt)
      : prog_(p), opt_(opt), ev_(p, opt.max_steps), slot_count_(size_t(slots)) {}

  Game run() {
    flatten(prog_.body, false);
    State s;
    s.slots.resize(slot_count_);
    size_t np = prog_.players.size();
    for (size_t i = 0; i < np; ++i) s.slots[i] = Value::number(Rat(static_cast<long long>(i)));
    for (const auto& [name, v] : opt_.params) {
      (void)v;
      bool known = false;
      for (const auto& q : prog_.params) known = known || q.name == name;
      if (!known) throw Error({}, "there is no parameter called '" + name + "'");
    }
    for (size_t i = 0; i < prog_.params.size(); ++i) {
      const Param& q = prog_.params[i];
      auto it = opt_.params.find(q.name);
      s.slots[np + i] = it != opt_.params.end() ? Value::number(it->second) : ev_.eval(*q.value, s.slots);
    }
    s.obs.assign(np, 0);
    trie_.push_back({-1, ""});
    g_.name = prog_.name;
    g_.players = prog_.players;
    grow(std::move(s), -1, -1, 0);
    g_.finish();
    return std::move(g_);
  }

 private:
  struct TrieNode {
    int parent;
    std::string text;
  };
  const Program& prog_;
  const Options& opt_;
  Evaluator ev_;
  size_t slot_count_;
  Game g_;
  std::vector<Op> ops_;
  std::vector<TrieNode> trie_;
  std::unordered_map<std::string, int> trie_index_;
  std::unordered_map<std::string, int> info_index_;
  std::vector<Pos> info_pos_;

  int emit(Op::Kind k, const Stmt* s) {
    ops_.push_back({k, s, 0});
    return int(ops_.size()) - 1;
  }
  void flatten(const Block& b, bool together) {
    for (const auto& sp : b) {
      const Stmt* s = sp.get();
      switch (s->kind) {
        case Stmt::Draw:
        case Stmt::Choose: emit(Op::Branch, s); break;
        case Stmt::If: {
          int j = emit(Op::JumpIfFalse, s);
          flatten(s->body, together);
          int k = emit(Op::Jump, s);
          ops_[size_t(j)].target = int(ops_.size());
          flatten(s->other, together);
          ops_[size_t(k)].target = int(ops_.size());
          break;
        }
        case Stmt::While: {
          int top = emit(Op::JumpIfFalse, s);
          flatten(s->body, together);
          int k = emit(Op::Jump, s);
          ops_[size_t(k)].target = top;
          ops_[size_t(top)].target = int(ops_.size());
          break;
        }
        case Stmt::For: {
          emit(Op::ForInit, s);
          int top = emit(Op::ForNext, s);
          flatten(s->body, together);
          int k = emit(Op::Jump, s);
          ops_[size_t(k)].target = top;
          ops_[size_t(top)].target = int(ops_.size());
          break;
        }
        case Stmt::Together:
          if (together) throw Error(s->pos, "'together' blocks cannot be nested");
          emit(Op::TogetherBegin, s);
          flatten(s->body, true);
          emit(Op::TogetherEnd, s);
          break;
        default: emit(Op::Plain, s);
      }
    }
  }
  int intern(int parent, const std::string& text) {
    std::string key = std::to_string(parent) + "/" + text;
    auto [it, fresh] = trie_index_.try_emplace(std::move(key), int(trie_.size()));
    if (fresh) trie_.push_back({parent, text});
    return it->second;
  }
  std::string history(int id) const {
    std::vector<const std::string*> parts;
    for (; id > 0; id = trie_[size_t(id)].parent) parts.push_back(&trie_[size_t(id)].text);
    std::string s;
    for (size_t i = parts.size(); i-- > 0;) {
      if (!s.empty()) s += ' ';
      s += *parts[i];
    }
    return s;
  }
  void observe(State& s, unsigned mask, const std::string& text) {
    if (s.together) {
      s.deferred.emplace_back(mask, text);
      return;
    }
    for (size_t p = 0; p < s.obs.size(); ++p)
      if (mask >> p & 1) s.obs[p] = intern(s.obs[p], text);
  }
  unsigned everyone() const { return (1u << prog_.players.size()) - 1; }
  unsigned observers(const Stmt& st, State& s) {
    unsigned m = 0;
    for (const auto& e : st.list) m |= 1u << player(*e, s);
    return m;
  }
  int player(const Expr& e, State& s) {
    Rat r = ev_.number(e, s.slots, "a player");
    if (!r.is_int() || r.sign() < 0 || r >= Rat(static_cast<long long>(prog_.players.size())))
      throw Error(e.pos, "player number " + r.str() + " does not exist");
    return int(r.num().small());
  }
  int new_node(int parent, int act, Pos at) {
    if (g_.nodes.size() >= opt_.max_nodes)
      throw Error(at, "the game tree has more than " + std::to_string(opt_.max_nodes) + " nodes");
    Node n;
    n.parent = parent;
    n.parent_act = act;
    g_.nodes.push_back(n);
    int id = int(g_.nodes.size()) - 1;
    if (parent >= 0) g_.child[size_t(g_.nodes[size_t(parent)].first + act)] = id;
    return id;
  }
  void open_children(int node, int count) {
    g_.nodes[size_t(node)].first = int(g_.child.size());
    g_.nodes[size_t(node)].count = count;
    g_.child.resize(g_.child.size() + size_t(count), -1);
    g_.prob.resize(g_.child.size());
    g_.edge.resize(g_.child.size());
  }

  void grow(State s, int parent, int act, int depth) {
    while (true) {
      if (s.pc >= int(ops_.size())) {
        Pos at = ops_.empty() ? Pos{} : ops_.back().st->pos;
        throw Error(at, "this branch runs past the last statement without reaching 'end'");
      }
      const Op& op = ops_[size_t(s.pc)];
      const Stmt& st = *op.st;
      ev_.tick(st.pos);
      if (depth > opt_.max_depth) throw Error(st.pos, "a branch is longer than " + std::to_string(opt_.max_depth) + " moves");
      ++s.pc;
      switch (op.kind) {
        case Op::Jump: s.pc = op.target; break;
        case Op::JumpIfFalse:
          if (!ev_.truth(*st.a, s.slots)) s.pc = op.target;
          break;
        case Op::ForInit:
          s.slots[size_t(st.slot + 1)] = Value::make_list(ev_.list(*st.a, s.slots, "the range of a for loop"));
          s.slots[size_t(st.slot + 2)] = Value::number(Rat(0));
          break;
        case Op::ForNext: {
          const auto& l = *s.slots[size_t(st.slot + 1)].list;
          Rat& i = s.slots[size_t(st.slot + 2)].num;
          size_t k = size_t(i.num().small());
          if (k >= l.size()) {
            s.pc = op.target;
          } else {
            Value v = l[k];
            i += Rat(1);
            s.slots[size_t(st.slot)] = std::move(v);
          }
          break;
        }
        case Op::TogetherBegin: s.together = true; break;
        case Op::TogetherEnd: {
          s.together = false;
          auto d = std::move(s.deferred);
          s.deferred.clear();
          for (auto& [m, t] : d) observe(s, m, t);
          break;
        }
        case Op::Plain:
          if (st.kind == Stmt::End) {
            finish_leaf(st, s, parent, act);
            return;
          }
          plain(st, s);
          break;
        case Op::Branch:
          if (st.kind == Stmt::Draw) draw(st, s, parent, act, depth);
          else choose(st, s, parent, act, depth);
          return;
      }
    }
  }
  void plain(const Stmt& st, State& s) {
    if (st.kind == Stmt::Let || st.kind == Stmt::Assign) {
      s.slots[size_t(st.slot)] = ev_.eval(*st.a, s.slots);
    } else if (st.kind == Stmt::Show) {
      unsigned m = st.list.empty() ? everyone() : observers(st, s);
      observe(s, m, ev_.eval(*st.a, s.slots).str());
    } else if (st.kind == Stmt::Forget) {
      s.obs[size_t(player(*st.a, s))] = 0;
    }
  }
  void finish_leaf(const Stmt& st, State& s, int parent, int act) {
    if (st.list.size() != prog_.players.size())
      throw Error(st.pos, "'end' needs one payoff per player (" + std::to_string(prog_.players.size()) + "), found " +
                              std::to_string(st.list.size()));
    int n = new_node(parent, act, st.pos);
    g_.nodes[size_t(n)].player = kTerminal;
    g_.nodes[size_t(n)].pay = int(g_.pay.size());
    for (const auto& e : st.list) g_.pay.push_back(ev_.number(*e, s.slots, "a payoff"));
  }
  void draw(const Stmt& st, State& s, int parent, int act, int depth) {
    auto items = ev_.list(*st.a, s.slots, "the outcomes of a draw");
    if (items.empty()) throw Error(st.a->pos, "cannot draw from an empty list");
    std::vector<Rat> w(items.size(), Rat(1));
    if (st.b) {
      auto ws = ev_.list(*st.b, s.slots, "weights");
      if (ws.size() != items.size())
        throw Error(st.b->pos, std::to_string(items.size()) + " outcomes but " + std::to_string(ws.size()) + " weights");
      for (size_t i = 0; i < ws.size(); ++i) {
        if (ws[i].kind != Value::Num || ws[i].num.sign() < 0)
          throw Error(st.b->pos, "weights must be numbers that are not negative");
        w[i] = ws[i].num;
      }
    }
    // Merge equal outcomes and drop impossible ones.
    std::vector<Value> outs;
    std::vector<Rat> ps;
    Rat total(0);
    for (size_t i = 0; i < items.size(); ++i) {
      total += w[i];
      if (w[i].is_zero()) continue;
      size_t k = 0;
      while (k < outs.size() && !equal(outs[k], items[i])) ++k;
      if (k == outs.size()) {
        outs.push_back(items[i]);
        ps.push_back(w[i]);
      } else {
        ps[k] += w[i];
      }
    }
    if (total.is_zero()) throw Error(st.pos, "all weights are zero");
    unsigned mask = observers(st, s);
    if (outs.size() == 1) {  // no real branching
      apply_result(st, s, outs[0]);
      if (mask) observe(s, mask, outs[0].str());
      grow(std::move(s), parent, act, depth + 1);
      return;
    }
    int n = new_node(parent, act, st.pos);
    g_.nodes[size_t(n)].player = kChance;
    open_children(n, int(outs.size()));
    size_t f = size_t(g_.nodes[size_t(n)].first);
    for (size_t i = 0; i < outs.size(); ++i) {
      g_.prob[f + i] = ps[i] / total;
      g_.edge[f + i] = outs[i].str();
    }
    for (size_t i = 0; i < outs.size(); ++i) {
      State t = s;
      apply_result(st, t, outs[i]);
      if (mask) observe(t, mask, outs[i].str());
      grow(std::move(t), n, int(i), depth + 1);
    }
  }
  static void apply_result(const Stmt& st, State& s, const Value& v) {
    if (st.slot >= 0) s.slots[size_t(st.slot)] = v;
  }
  void choose(const Stmt& st, State& s, int parent, int act, int depth) {
    int p = player(*st.a, s);
    auto items = ev_.list(*st.b, s.slots, "the options of a choice");
    if (items.empty()) throw Error(st.b->pos, prog_.players[size_t(p)] + " has no options here");
    std::vector<std::string> names;
    for (const auto& v : items) {
      names.push_back(v.str());
      for (size_t i = 0; i + 1 < names.size(); ++i)
        if (names[i] == names.back()) throw Error(st.b->pos, "option " + names.back() + " is listed twice");
    }
    std::string label, key = std::to_string(p) + "|";
    if (st.c) {
      label = "knowing " + ev_.eval(*st.c, s.slots).str();
      key += label;
    } else {
      label = history(s.obs[size_t(p)]);
      key += "#" + std::to_string(s.obs[size_t(p)]);
      // Two textually different decisions with the same history are still
      // different only if the player can tell them apart, so position in the
      // program is deliberately not part of the key.
    }
    auto [it, fresh] = info_index_.try_emplace(key, int(g_.infos.size()));
    int info = it->second;
    if (fresh) {
      Infoset is;
      is.player = p;
      is.label = label;
      is.actions = names;
      g_.infos.push_back(std::move(is));
      info_pos_.push_back(st.pos);
    } else if (g_.infos[size_t(info)].actions != names) {
      auto join = [](const std::vector<std::string>& v) {
        std::string r;
        for (const auto& x : v) r += (r.empty() ? "" : ", ") + x;
        return "{" + r + "}";
      };
      Pos q = info_pos_[size_t(info)];
      throw Error(st.pos, prog_.players[size_t(p)] + " cannot tell this decision from the one at line " +
                              std::to_string(q.line) + " (both look like [" + label + "]) but the options differ: " +
                              join(names) + " here, " + join(g_.infos[size_t(info)].actions) + " there");
    }
    int n = new_node(parent, act, st.pos);
    g_.nodes[size_t(n)].player = p;
    g_.nodes[size_t(n)].info = info;
    open_children(n, int(items.size()));
    for (size_t i = 0; i < items.size(); ++i) {
      State t = s;
      apply_result(st, t, items[i]);
      t.obs[size_t(p)] = intern(t.obs[size_t(p)], "=" + names[i]);
      unsigned others = everyone() & ~(1u << p);
      if (!st.secret) observe(t, others, prog_.players[size_t(p)] + ":" + names[i]);
      grow(std::move(t), n, int(i), depth + 1);
    }
  }
};

}  // namespace

Game compile(const std::string& source, const Options& opt) {
  if (source.size() > 1000000) throw Error({}, "source file larger than 1 MB");
  Program p = parse(source);
  int slots = resolve(p);
  return Builder(p, slots, opt).run();
}
Game load_file(const std::string& path, const Options& opt) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  std::string src = ss.str();
  try {
    return compile(src, opt);
  } catch (const Error& e) {
    throw std::runtime_error(e.render(path, src));
  }
}

}  // namespace fw::lang
