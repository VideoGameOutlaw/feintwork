// cgt, board, match, auction, coop, vote
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cgt/cgt.hpp"
#include "cli/cli.hpp"
#include "cli/svg.hpp"
#include "coop/coop.hpp"
#include "pi/search.hpp"

namespace fw::cli {
namespace {

Json value_json(Pool& p, Gid g) {
  auto t = p.thermograph(g);
  Json j = Json::object();
  j.set("value", p.name(g)).set("outcome", p.outcome(g));
  j.set("left_stop", p.left_stop(g)).set("right_stop", p.right_stop(g));
  j.set("mean", t.mean).set("temperature", t.temperature).set("birthday", p.birthday(g));
  Json l = Json::array(), r = Json::array();
  for (Gid x : p.left(g)) l.push(p.name(x));
  for (Gid x : p.right(g)) r.push(p.name(x));
  return j.set("left_options", l).set("right_options", r);
}
Prefs read_prefs(const Json& j) {
  Prefs p;
  for (const auto& r : j.items()) {
    p.emplace_back();
    for (const auto& x : r.items()) p.back().push_back(x.integer());
  }
  if (p.size() > 500) throw std::runtime_error("at most 500 participants per side");
  return p;
}
RVec read_vec(const Json& j) {
  RVec v;
  for (const auto& x : j.items()) v.push_back(x.rat());
  return v;
}
int file_command(Args& a, int (*run)(const Json&)) {
  std::string path = a.positional(0, "a JSON file");
  a.finish();
  return run(Json::parse(read_file(path)));
}

}  // namespace

int cmd_cgt(Args& a) {
  Json out = Json::object();
  if (auto code = a.get("octal")) {
    int n = int(a.integer("n", 100, 1, 5000));
    a.finish();
    out.set("code", *code).set("grundy", octal_grundy(*code, n));
    if (auto p = octal_period(*code, n))
      out.set("period", p->period).set("preperiod", p->preperiod).set("exceptions", p->exceptions);
    else
      out.set("period", Json());
    emit(out);
    return 0;
  }
  Pool p;
  Gid total = 0;
  auto rules = a.get("rules");
  auto svg = a.get("svg");
  a.finish();
  if (rules) {
    const Ruleset& r = ruleset(*rules);
    Json parts = Json::array();
    a.positional(0, "a position");
    for (size_t i = 0; i < a.positionals(); ++i) {
      std::string pos = a.positional(i, "a position");
      Gid g = position_value(p, r, pos);
      total = p.add(total, g);
      Json best[2] = {Json::array(), Json::array()};
      Json part = Json::object();
      part.set("position", pos);
      Json value = value_json(p, g);
      for (const auto& f : value.fields()) part.set(f.first, f.second);
      for (int left = 1; left >= 0; --left)
        for (const auto& m : r.moves(pos, left))
          best[left].push(Json::object().set("to", m).set("value", p.name(position_value(p, r, m))));
      part.set("left_moves", best[1]).set("right_moves", best[0]);
      parts.push(part);
    }
    out.set("rules", r.name).set("positions", parts).set("sum", value_json(p, total));
  } else {
    total = parse_game(p, a.positional(0, "an expression"));
    out = value_json(p, total);
  }
  if (svg) write_file(*svg, svg::thermograph(p.name(total), p.thermograph(total)));
  emit(out);
  return 0;
}

int cmd_board(Args& a) {
  auto b = make_board(a.positional(0, "a board such as \"cinders 4x3\""));
  std::string method = a.get("method", "alphabeta");
  long sims = a.integer("sims", 5000, 1, 10000000);
  uint64_t seed = uint64_t(a.integer("seed", 1, 0, 1000000000));
  double c = a.real("c", 1.4);
  a.finish();
  Json out = Json::object();
  uint64_t s = b->start();
  out.set("start", b->show(s)).set("method", method);
  if (method == "alphabeta") {
    AlphaBeta ab(*b, 20);
    out.set("value", ab.solve(s)).set("best_move", b->show(ab.best_move(s))).set("nodes", ab.nodes).set("table_hits", ab.hits);
  } else if (method == "minimax") {
    std::unordered_map<uint64_t, int> memo;
    out.set("value", minimax(*b, s, memo)).set("positions", memo.size());
  } else if (method == "pns") {
    auto r = proof_number_search(*b, s, 5000000);
    out.set("win", r.win ? Json(*r.win) : Json()).set("nodes", r.nodes);
  } else if (method == "mcts" || method == "puct") {
    MctsOptions o;
    o.puct = method == "puct";
    o.c = c;
    o.simulations = sims;
    o.seed = seed;
    auto r = mcts(*b, s, o);
    Json v = Json::array();
    for (auto [t, n] : r.visits) v.push(Json::object().set("to", b->show(t)).set("visits", n));
    out.set("value_estimate", r.value).set("best_move", b->show(r.best)).set("visits", v);
  } else if (method == "tablebase") {
    auto t = build_tablebase(*b, {s});
    long n[3] = {0, 0, 0};
    int deep = 0;
    for (size_t i = 0; i < t.states.size(); ++i) {
      ++n[t.value[i] + 1];
      deep = std::max(deep, t.depth[i]);
    }
    out.set("value", t.get(s)).set("positions", t.states.size()).set("won", n[2]).set("drawn", n[1]).set("lost", n[0]).set("deepest", deep);
  } else {
    throw Usage("unknown method '" + method + "'");
  }
  emit(out);
  return 0;
}

int cmd_match(Args& a) {
  return file_command(a, [](const Json& j) {
    Json out = Json::object();
    if (const Json* r = j.find("roommates")) {
      Prefs p = read_prefs(*r);
      auto m = stable_roommates(p);
      out.set("kind", "roommates").set("matching", m ? Json(*m) : Json());
    } else if (const Json* h = j.find("houses")) {
      out.set("kind", "houses").set("allocation", top_trading_cycles(read_prefs(*h)));
    } else {
      Prefs x = read_prefs(j.at("proposers")), y = read_prefs(j.at("receivers"));
      std::vector<Proposal> log;
      auto m = gale_shapley(x, y, &log);
      auto back = gale_shapley(y, x);
      std::vector<int> other(x.size(), -1);
      for (size_t k = 0; k < back.size(); ++k)
        if (back[k] >= 0) other[size_t(back[k])] = int(k);
      out.set("kind", "marriage").set("proposer_optimal", m).set("receiver_optimal", other).set("stable", is_stable(x, y, m)).set("unique", m == other);
      Json steps = Json::array();
      for (const auto& s : log)
        steps.push(Json::object().set("from", s.from).set("to", s.to).set("accepted", s.accepted).set("displaced", s.displaced));
      out.set("proposals", steps);
    }
    emit(out);
    return 0;
  });
}

int cmd_auction(Args& a) {
  if (a.positionals() == 0) {
    int n = int(a.integer("bidders", 2, 2, 100));
    double k = a.real("shape", 1);
    a.finish();
    auto s = auction_revenue(n, k);
    Json bids = Json::array();
    for (int i = 1; i <= 10; ++i)
      bids.push(Json::object().set("value", i / 10.0).set("first_price", first_price_bid(n, k, i / 10.0)).set("all_pay", all_pay_bid(n, k, i / 10.0)));
    emit(Json::object()
             .set("bidders", n)
             .set("shape", k)
             .set("revenue", Json::object()
                                 .set("first_price", s.first_price)
                                 .set("second_price", s.second_price)
                                 .set("all_pay", s.all_pay)
                                 .set("closed_form", s.closed_form))
             .set("optimal_reserve", s.optimal_reserve)
             .set("optimal_revenue", s.optimal_revenue)
             .set("equilibrium_bids", bids));
    return 0;
  }
  return file_command(a, [](const Json& j) {
    int items = j.at("items").integer();
    RMat v;
    for (const auto& r : j.at("values").items()) v.push_back(read_vec(r));
    auto r = vcg(v, items);
    emit(Json::object().set("owner", r.owner).set("payments", r.pay).set("utilities", r.utility).set("welfare", r.welfare));
    return 0;
  });
}

int cmd_coop(Args& a) {
  return file_command(a, [](const Json& j) {
    Json out = Json::object();
    if (const Json* pts = j.find("points")) {
      std::vector<Bargain> p;
      auto point = [](const Json& x) {
        auto v = read_vec(x);
        if (v.size() != 2) throw std::runtime_error("a bargaining point has two coordinates");
        return Bargain{v[0], v[1]};
      };
      for (const auto& x : pts->items()) p.push_back(point(x));
      Bargain d = point(j.at("threat"));
      auto show = [](const Bargain& b) { return Json::array().push(b.x).push(b.y); };
      out.set("nash", show(nash_bargain(p, d))).set("kalai_smorodinsky", show(kalai_smorodinsky(p, d))).set("egalitarian", show(egalitarian(p, d)));
    } else {
      Coalitional g;
      g.n = j.at("players").integer();
      g.v = read_vec(j.at("values"));
      auto c = least_core(g);
      auto nu = nucleolus(g);
      out.set("shapley", shapley(g)).set("banzhaf", banzhaf(g)).set("core_nonempty", c.nonempty);
      out.set("least_core_point", c.point).set("least_core_excess", c.least_excess).set("nucleolus", nu).set("kohlberg", kohlberg(g, nu));
    }
    emit(out);
    return 0;
  });
}

int cmd_vote(Args& a) {
  return file_command(a, [](const Json& j) {
    int c = j.at("candidates").integer();
    Ballots b = read_prefs(j.at("ballots"));
    Json rules = Json::array();
    for (const auto& r : voting_rules()) {
      Json o = Json::object().set("rule", r).set("winner", vote(r, b, c));
      if (auto m = find_manipulation(r, b, c))
        o.set("manipulation", Json::object().set("voter", m->voter).set("ballot", m->ballot).set("new_winner", m->after));
      rules.push(o);
    }
    auto w = condorcet_winner(b, c);
    emit(Json::object().set("condorcet", w ? Json(*w) : Json()).set("rules", rules));
    return 0;
  });
}

}  // namespace fw::cli
