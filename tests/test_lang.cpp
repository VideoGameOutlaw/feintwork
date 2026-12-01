// The game language: meaning, error messages and fuzzing.
#include <iterator>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "cgt/cgt.hpp"
#include "check.hpp"
#include "core/json.hpp"
#include "core/rng.hpp"
#include "efg/solvers.hpp"
#include "lang/compile.hpp"
using namespace fw;

namespace {

std::string render(const std::string& src) {
  try {
    lang::compile(src);
  } catch (const lang::Error& e) {
    return e.render("t.fw", src);
  }
  return "no error";
}
void err(const std::string& body, const std::string& part) {
  std::string src = "game \"T\" for A, B;\n" + body;
  std::string got = render(src);
  CHECK_MSG(got.find(part) != std::string::npos, "expected '" + part + "' in: " + got);
}
// Evaluates an expression as the payoff of a one-leaf game.
Rat value(const std::string& expr, const std::string& pre = "") {
  Game g = lang::compile("game \"T\" for A, B;\n" + pre + "end " + expr + ", 0;");
  CHECK(g.nodes.size() == 1);
  return g.payoff(0, 0);
}

void test_expressions() {
  struct {
    const char *e, *v;
  } rows[] = {{"1 + 2 * 3", "7"}, {"(1 + 2) * 3", "9"}, {"7 // 2", "3"}, {"-7 // 2", "-4"}, {"-7 % 3", "2"}, {"1/3 + 1/6", "1/2"},
              {"0.25 * 8", "2"}, {"len(1..5)", "5"}, {"len(3..2)", "0"}, {"sum([x * x for x in 1..4 if x != 2])", "26"},
              {"max(1, 5, 3) - min([4, 2])", "3"}, {"if 1 < 2 and not (2 < 1) then 10 else 20", "10"}, {"count([:a, :b, :a], :a)", "2"},
              {"index([4, 5, 6], 6)", "2"}, {"index([4], 9)", "-1"}, {"sort([3, 1, 2])[0]", "1"}, {"reverse(1..3)[0]", "3"},
              {"remove([1, 2, 1], 1)[0]", "2"}, {"append([1], 7)[1]", "7"}, {"set([1, 2], 1, 9)[1]", "9"}, {"len([1] ++ [2, 3])", "3"},
              {"abs(-4) + floor(7/2)", "7"}, {"if 3 in 1..4 or false then 1 else 0", "1"}, {"[[1, 2], [3, 4]][1][0]", "3"}, {"A + 10 * B", "10"},
              {"if [1, :x] == [1, :x] then 1 else 0", "1"}, {"- - 2", "2"}};
  for (auto& r : rows) CHECK_MSG(value(r.e) == Rat::parse(r.v), r.e);
  CHECK(value("f(5)", "fn f(n) { if n < 2 { return 1; } return n * f(n - 1); }\n") == Rat(120));
  CHECK(value("f(4)", "fn f(n) { let s = 0; for i in 1..n { s = s + i; } while s > 8 { s = s - 1; } return s; }\n") == Rat(8));
  CHECK(value("k", "param k = 3;\n") == Rat(3));
  lang::Options o;
  o.params["k"] = Rat(Int(5), Int(2));
  CHECK(lang::compile("game T for A; param k = 1; end k;", o).payoff(0, 0) == Rat(Int(5), Int(2)));
}

void test_information() {
  // Weights, merging of equal outcomes, observation of draws.
  Game g = lang::compile(R"(game "T" for A, B;
let d = draw from [1, 2, 2, 3] weights [1, 1, 1, 0] seen by A;
let x = choose A from [:l, :r] secretly;
let y = choose B from [:u, :d];
end d, -d;)");
  CHECK(g.nodes[0].count == 2);
  CHECK(g.prob[1] == Rat(Int(2), Int(3)));
  int a = 0, b = 0;
  for (const auto& i : g.infos) (i.player == 0 ? a : b)++;
  CHECK(a == 2 && b == 1);  // A sees the draw; B sees nothing
  CHECK(g.infos.back().nodes.size() == 4 || g.infos[1].nodes.size() == 4);
  // Simultaneous choices are hidden until the block ends, then public.
  g = lang::compile(R"(game "T" for A, B;
together { let x = choose A from [:l, :r]; let y = choose B from [:l, :r]; }
let z = choose B from [:stop, :go];
end 0, 0;)");
  for (const auto& i : g.infos) CHECK(i.nodes.size() == (i.label.empty() && i.player == 1 ? 2u : 1u));
  // Forgetting merges histories and breaks perfect recall.
  g = lang::compile(R"(game "T" for A;
let x = choose A from [:l, :r];
forget A; show :later;
let y = choose A from [:u, :d];
end 0;)");
  CHECK(!check_perfect_recall(g).perfect);
  CHECK(check_perfect_recall(g).why.find("'l'") != std::string::npos);
  // Show to one player only.
  g = lang::compile(R"(game "T" for A, B;
let d = draw from 1..3; show d % 2 to B;
let y = choose B from [:u, :d];
end 0, 0;)");
  CHECK(g.infos.size() == 2);
}

void test_errors() {
  err("end 1;", "t.fw:2:1: error: 'end' needs one payoff per player (2), found 1");
  err("let x = 1\nend 1, 1;", "t.fw:3:1: error: expected ';' but found 'end'");
  err("end x, 1;", "'x' is not declared here (a literal word is written :x)");
  err("let x = 1; let x = 2; end 1, 1;", "already declared in this block");
  err("let x = choose A from []; end 1, 1;", "A has no options here");
  err("let x = choose A from [1, 1]; end 1, 1;", "option 1 is listed twice");
  err("let x = choose 7 from [1]; end 1, 1;", "player number 7 does not exist");
  err("let x = draw from [1, 2] weights [1]; end 1, 1;", "2 outcomes but 1 weights");
  err("let x = draw from [1, 2] weights [0, 0]; end 1, 1;", "all weights are zero");
  err("let x = draw from [1, 2] weights [1, -1]; end 1, 1;", "not negative");
  err("end 1/0, 1;", "t.fw:2:6: error: division by zero");
  err("end [1][3], 1;", "index 3 is outside a list of length 1");
  err("end :a + 1, 1;", "'+' needs two numbers, not an atom and a number");
  err("if 1 { end 1, 1; } end 0, 0;", "a condition must be true or false, not a number");
  err("while true { let y = 1; } end 1, 1;", "ran for too long");
  err("fn f(n) { return f(n + 1); } end f(1), 1;", "calls nested more than 60 deep");
  err("fn f(n) { let x = 1; } end f(1), 1;", "ended without 'return'");
  err("fn f(n) { let x = draw from [1]; return 1; } end 1, 1;", "'draw' is not allowed inside a function");
  err("end f(1), 1;", "there is no function called 'f'");
  err("fn f(a) { return a; } end f(1, 2), 1;", "takes 1 argument(s), not 2");
  err("end len(1, 2), 1;", "'len' takes 1 argument, not 2");
  err("let x = choose A from [:a];", "runs past the last statement without reaching 'end'");
  err("let a = 1 < 2 < 3; end 1, 1;", "cannot be chained");
  err("let x = \"abc; end 1, 1;", "unterminated string");
  err("let x = 1 $ 2; end 1, 1;", "unexpected character '$'");
  err("A = 3; end 1, 1;", "cannot be reassigned");
  err("let for = 1; end 1, 1;", "reserved word");
  err("together { together { let x = 1; } } end 1, 1;", "cannot be nested");
  err("end max([]), 1;", "'max' of an empty list");
  err("let x = draw from 1..2; let y = choose A from (if x == 1 then [:l] else [:r]); end 1, 1;", "cannot tell this decision");
  err("let s = 1; while true { s = s * s + s + 1; } end 1, 1;", "grew beyond 2000 bits");
  CHECK(render("game \"T\" for A, A; end 1, 1;").find("declared twice") != std::string::npos);
  lang::Options o;
  o.max_nodes = 50;
  THROWS(lang::compile("game T for A; for i in 1..20 { draw from 1..2; } end 1;", o), "more than 50 nodes");
  o.max_depth = 10;
  THROWS(lang::compile("game T for A; for i in 1..20 { let x = choose A from [1]; } end 1;", o), "longer than 10 moves");
}

void test_fuzz() {
  std::vector<std::string> seeds;
  for (const auto& f : std::filesystem::directory_iterator("games")) {
    std::ifstream in(f.path());
    std::stringstream ss;
    ss << in.rdbuf();
    seeds.push_back(ss.str());
  }
  std::sort(seeds.begin(), seeds.end());
  static const char* words[] = {"game", "for", "let", "draw", "from", "choose", "A", "x", "1", "0", "..", "[", "]", "{", "}", "(", ")", ";", ",",
                                ":a", "end", "if", "else", "while", "in", "together", "show", "to", "forget", "fn", "return", "param", "weights",
                                "secretly", "knowing", "+", "-", "*", "/", "//", "%", "==", "<", "and", "not", "then", "len", "set", "=", "++", "\n",
                                "#", "\"", "99999999999999999999", "0.5"};
  Rng rng(51);
  lang::Options o;
  o.max_nodes = 3000;
  o.max_steps = 30000;
  int compiled = 0, rejected = 0;
  for (int it = 0; it < cases(20000); ++it) {
    std::string s = seeds[size_t(rng.below(seeds.size()))];
    int edits = rng.range(1, 4);
    if (rng.below(6) == 0) {
      s = "game T for A, B; ";
      for (int i = rng.range(1, 60); i > 0; --i) s += std::string(words[rng.below(std::size(words))]) + " ";
      edits = 0;
    }
    for (int e = 0; e < edits && !s.empty(); ++e) {
      size_t p = size_t(rng.below(s.size())), n = size_t(rng.range(1, 12));
      switch (rng.below(5)) {
        case 0: s.erase(p, n); break;
        case 1: s.insert(p, std::string(" ") + words[rng.below(std::size(words))] + " "); break;
        case 2: s[p] = char(rng.range(0, 255)); break;
        case 3: s.insert(p, s.substr(size_t(rng.below(s.size())), n)); break;
        default: std::swap(s[p], s[size_t(rng.below(s.size()))]);
      }
    }
    try {
      Game g = lang::compile(s, o);
      ++compiled;
      // Whatever compiles must be a well-formed tree.
      CHECK(!g.nodes.empty());
      for (size_t n = 0; n < g.nodes.size(); ++n) {
        const Node& nd = g.nodes[n];
        if (nd.player == kChance) {
          Rat t;
          for (int a = 0; a < nd.count; ++a) t += g.prob[size_t(nd.first + a)];
          CHECK(t == Rat(1));
        }
        for (int a = 0; a < nd.count; ++a) CHECK(g.kid(int(n), a) > int(n) && g.nodes[size_t(g.kid(int(n), a))].parent == int(n));
        if (nd.player >= 0) CHECK(g.infos[size_t(nd.info)].size() == nd.count && g.infos[size_t(nd.info)].player == nd.player);
      }
    } catch (const lang::Error& e) {
      ++rejected;
      CHECK(e.pos.line >= 1 && e.pos.col >= 1);
      CHECK(e.render("f", s).find("error: ") != std::string::npos);
    }
  }
  std::printf("  fuzz: %d programs compiled, %d rejected with a position\n", compiled, rejected);
  Pool p;
  static const char chars[] = "0123456789{}|,()+-*^v./ x";
  static const char jchars[] = "{}[]\":,0123456789.-eE\\untrefalsxyz \n";
  int good = 0;
  for (int it = 0; it < cases(20000); ++it) {
    std::string t, j;
    for (int i = rng.range(1, 14); i > 0; --i) t += chars[rng.below(sizeof chars - 1)];
    for (int i = rng.range(1, 20); i > 0; --i) j += jchars[rng.below(sizeof jchars - 1)];
    if (std::getenv("FUZZ_TRACE")) std::fprintf(stderr, "%s\n", t.c_str());
    try {
      if (t.find_first_of("0123456789") == std::string::npos || t.size() < 12) {
        Gid g = parse_game(p, t);
        CHECK(p.sub(g, g) == 0);
        ++good;
      }
    } catch (const std::runtime_error&) {
    }
    try {
      Json x = Json::parse(j);
      CHECK(Json::parse(x.dump()).dump(0) == x.dump(0));
    } catch (const std::runtime_error&) {
    }
  }
  std::printf("  fuzz: %d random expressions were valid games\n", good);
}

}  // namespace

int main(int argc, char** argv) {
  init(argc, argv);
  test_expressions();
  test_information();
  test_errors();
  test_fuzz();
  return report("lang");
}
