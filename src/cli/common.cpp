#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

#include "cli/cli.hpp"
#include "lang/compile.hpp"

namespace fw::cli {

Args::Args(int argc, char** argv, int from) {
  auto is_flag = [](const std::string& k) { return k == "sequential" || k == "compact"; };
  bool only_pos = false;
  for (int i = from; i < argc; ++i) {
    std::string s = argv[i];
    if (only_pos || s.rfind("--", 0) != 0) {
      pos_.push_back(s);
    } else if (s == "--") {
      only_pos = true;
    } else {
      std::string k = s.substr(2), v;
      size_t eq = k.find('=');
      if (eq != std::string::npos && k.rfind("set", 0) != 0) {
        v = k.substr(eq + 1);
        k = k.substr(0, eq);
      } else if (!is_flag(k)) {
        if (i + 1 >= argc) throw Usage("option --" + k + " needs a value");
        v = argv[++i];
      }
      opt_.emplace_back(k, v);
      used_[k] = k == "set";
    }
  }
}
std::string Args::positional(size_t i, const char* what) const {
  if (i >= pos_.size()) throw Usage("missing " + std::string(what));
  return pos_[i];
}
std::optional<std::string> Args::get(const std::string& k) {
  used_[k] = true;
  for (const auto& o : opt_)
    if (o.first == k) return o.second;
  return std::nullopt;
}
std::string Args::get(const std::string& k, const std::string& d) { return get(k).value_or(d); }
long Args::integer(const std::string& k, long d, long lo, long hi) {
  auto v = get(k);
  if (!v) return d;
  try {
    size_t used;
    long x = std::stol(*v, &used);
    if (used == v->size() && x >= lo && x <= hi) return x;
  } catch (const std::logic_error&) {
  }
  throw Usage("--" + k + " must be an integer from " + std::to_string(lo) + " to " + std::to_string(hi));
}
double Args::real(const std::string& k, double d) {
  auto v = get(k);
  if (!v) return d;
  try {
    size_t used;
    double x = std::stod(*v, &used);
    if (used == v->size() && std::isfinite(x)) return x;
  } catch (const std::logic_error&) {
  }
  throw Usage("--" + k + " must be a number");
}
bool Args::flag(const std::string& k) { return get(k).has_value(); }
std::map<std::string, Rat> Args::params() const {
  std::map<std::string, Rat> r;
  for (const auto& o : opt_) {
    if (o.first != "set") continue;
    size_t eq = o.second.find('=');
    if (eq == std::string::npos) throw Usage("--set expects name=value");
    try {
      r[o.second.substr(0, eq)] = Rat::parse(o.second.substr(eq + 1));
    } catch (const std::logic_error&) {
      throw Usage("--set " + o.second + ": the value is not a number");
    }
  }
  return r;
}
void Args::finish() const {
  for (const auto& [k, u] : used_)
    if (!u) throw Usage("unknown option --" + k);
}

std::string read_file(const std::string& path) {
  std::stringstream ss;
  if (path == "-") {
    ss << std::cin.rdbuf();
    return ss.str();
  }
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open " + path);
  ss << f.rdbuf();
  return ss.str();
}
void write_file(const std::string& path, const std::string& text) {
  std::ofstream f(path, std::ios::binary);
  f << text;
  f.close();
  if (!f) throw std::runtime_error("cannot write " + path);
}
Game load_game(Args& a) {
  lang::Options o;
  o.params = a.params();
  return lang::load_file(a.positional(0, "a game file"), o);
}
Bimatrix load_matrix(const std::string& path) {
  Json j = Json::parse(read_file(path));
  auto mat = [](const Json& m, const char* name) {
    RMat r;
    for (const auto& row : m.items()) {
      RVec v;
      for (const auto& x : row.items()) v.push_back(x.rat());
      if (v.empty() || (!r.empty() && v.size() != r[0].size())) throw std::runtime_error(std::string("matrix \"") + name + "\" is not rectangular");
      r.push_back(std::move(v));
    }
    if (r.empty()) throw std::runtime_error(std::string("matrix \"") + name + "\" is empty");
    return r;
  };
  Bimatrix g;
  if (const Json* z = j.find("zero_sum")) {
    g.a = mat(*z, "zero_sum");
    g.b = g.a;
    for (auto& r : g.b)
      for (auto& v : r) v = -v;
  } else {
    g.a = mat(j.at("a"), "a");
    g.b = mat(j.at("b"), "b");
  }
  if (g.a.size() != g.b.size() || g.a[0].size() != g.b[0].size()) throw std::runtime_error("matrices \"a\" and \"b\" differ in shape");
  if (g.m() > 30 || g.n() > 30) throw std::runtime_error("matrices up to 30x30 are supported");
  return g;
}
Json strategy_json(const Game& g, const Strategy& s) {
  Json out = Json::object();
  for (int p = 0; p < g.num_players(); ++p) {
    Json me = Json::object();
    for (const auto& i : g.infos) {
      if (i.player != p) continue;
      Json row = Json::object();
      for (int a = 0; a < i.size(); ++a) row.set(i.actions[size_t(a)], Json(s[size_t(i.offset + a)]));
      me.set(i.label, row);
    }
    out.set(g.players[size_t(p)], me);
  }
  return out;
}
Strategy read_strategy(const Game& g, const std::string& path) {
  Json j = Json::parse(read_file(path));
  if (const Json* s = j.find("strategy")) {
    Json inner = *s;  // copy first: s points into j
    j = std::move(inner);
  }
  Strategy out(static_cast<size_t>(g.strategy_size));
  for (const auto& i : g.infos) {
    std::string where = g.players[size_t(i.player)] + " at [" + i.label + "]";
    const Json* me = j.find(g.players[size_t(i.player)]);
    const Json* row = me ? me->find(i.label) : nullptr;
    if (!row) throw std::runtime_error("the strategy file has nothing for " + where);
    double tot = 0;
    for (int a = 0; a < i.size(); ++a) {
      const Json* x = row->find(i.actions[size_t(a)]);
      double v = x ? x->rat().to_double() : 0;
      if (v < 0) throw std::runtime_error("negative probability for " + where);
      tot += out[size_t(i.offset + a)] = v;
    }
    for (const auto& f : row->fields()) {
      bool known = false;
      for (const auto& n : i.actions) known = known || n == f.first;
      if (!known) throw std::runtime_error("no action '" + f.first + "' for " + where);
    }
    if (std::fabs(tot - 1) > 1e-6) throw std::runtime_error("probabilities for " + where + " sum to " + std::to_string(tot));
    for (int a = 0; a < i.size(); ++a) out[size_t(i.offset + a)] /= tot;
  }
  return out;
}
Json game_json(const Game& g) {
  // Compact node encoding: {k:"t",u:[..]} / {k:"c",p:[..],e:[..],n:[..]} / {k:"d",i,n:[..]}
  Json j = Json::object();
  j.set("name", g.name).set("players", g.players);
  Json infos = Json::array();
  for (const auto& i : g.infos)
    infos.push(Json::object().set("player", i.player).set("label", i.label).set("actions", i.actions));
  j.set("infos", infos);
  Json nodes = Json::array();
  for (size_t n = 0; n < g.nodes.size(); ++n) {
    const Node& nd = g.nodes[n];
    Json o = Json::object();
    if (nd.player == kTerminal) {
      Json u = Json::array();
      for (int p = 0; p < g.num_players(); ++p) u.push(Json(g.payoffd(int(n), p)));
      o.set("u", u);
    } else {
      Json kids = Json::array(), p = Json::array(), e = Json::array();
      for (int a = 0; a < nd.count; ++a) {
        kids.push(Json(g.kid(int(n), a)));
        p.push(Json(g.probd[size_t(nd.first + a)]));
        e.push(Json(g.edge[size_t(nd.first + a)]));
      }
      if (nd.player == kChance) o.set("p", p).set("e", e);
      else o.set("i", nd.info);
      o.set("n", kids);
    }
    nodes.push(o);
  }
  return j.set("nodes", nodes);
}
void emit(const Json& j) { std::printf("%s\n", j.dump().c_str()); }

}  // namespace fw::cli
