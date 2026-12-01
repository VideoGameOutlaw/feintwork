// Game arithmetic against brute-force play on raw position trees.
#include <algorithm>
#include <functional>
#include <set>

#include "cgt/cgt.hpp"
#include "check.hpp"
#include "core/rng.hpp"
using namespace fw;

namespace {

Rat q(const char* s) { return Rat::parse(s); }

// A raw game tree, never simplified: the independent player.
struct Raw {
  std::vector<Raw> l, r;
};
Raw random_raw(Rng& rng, int depth) {
  Raw g;
  if (depth == 0) return g;
  for (int i = rng.range(0, 2); i > 0; --i) g.l.push_back(random_raw(rng, depth - 1 - int(rng.below(2) && depth > 1)));
  for (int i = rng.range(0, 2); i > 0; --i) g.r.push_back(random_raw(rng, depth - 1 - int(rng.below(2) && depth > 1)));
  return g;
}
Raw negate(const Raw& g) {
  Raw n;
  for (const auto& x : g.r) n.l.push_back(negate(x));
  for (const auto& x : g.l) n.r.push_back(negate(x));
  return n;
}
Gid value(Pool& p, const Raw& g) {
  std::vector<Gid> l, r;
  for (const auto& x : g.l) l.push_back(value(p, x));
  for (const auto& x : g.r) r.push_back(value(p, x));
  return p.make(l, r);
}
// Does the player to move win the sum of the components under normal play?
bool wins(std::vector<const Raw*>& parts, bool left) {
  for (auto& c : parts) {
    const Raw* old = c;
    for (const auto& x : left ? old->l : old->r) {
      c = &x;
      bool w = !wins(parts, !left);
      c = old;
      if (w) return true;
    }
  }
  return false;
}
std::string brute(std::vector<const Raw*> parts) {
  bool l = wins(parts, true), r = wins(parts, false);
  return l && r ? "fuzzy" : l ? "left" : r ? "right" : "zero";
}

void test_random() {
  Rng rng(21);
  Pool p;
  for (int it = 0; it < cases(6000); ++it) {
    Raw a = random_raw(rng, 3), b = random_raw(rng, 3);
    Gid x = value(p, a), y = value(p, b);
    CHECK(p.outcome(x) == brute({&a}));
    CHECK(p.outcome(p.add(x, y)) == brute({&a, &b}));
    Raw nb = negate(b);
    CHECK(value(p, nb) == p.neg(y));
    // a >= b iff Left wins a - b playing second.
    std::vector<const Raw*> d{&a, &nb};
    CHECK(p.le(y, x) == !wins(d, false));
    CHECK((x == y) == (brute({&a, &nb}) == "zero"));
    Raw c = random_raw(rng, 2);
    Gid z = value(p, c);
    CHECK(p.add(p.add(x, y), z) == p.add(x, p.add(y, z)));
    CHECK(p.add(x, p.neg(x)) == p.zero());
    // Canonical form: no dominated and no reversible options.
    for (Gid g : {x, y, p.add(x, y)}) {
      for (Gid m : p.left(g)) {
        for (Gid n : p.left(g)) CHECK(m == n || !p.le(m, n));
        for (Gid n : p.right(m)) CHECK(!p.le(n, g));
      }
      for (Gid m : p.right(g)) {
        for (Gid n : p.right(g)) CHECK(m == n || !p.le(n, m));
        for (Gid n : p.left(m)) CHECK(!p.le(g, n));
      }
      CHECK(parse_game(p, p.name(g)) == g);
    }
  }
  std::printf("  %zu distinct canonical games met\n", p.size());
}

void test_numbers() {
  Pool p;
  Rng rng(22);
  for (int it = 0; it < cases(3000); ++it) {
    int xn = rng.range(-200, 200), xd = 1 << rng.range(0, 5), yn = rng.range(-200, 200), yd = 1 << rng.range(0, 5);
    Rat x{Int(xn), Int(xd)}, y{Int(yn), Int(yd)};
    Gid a = p.number(x), b = p.number(y);
    CHECK(p.add(a, b) == p.number(x + y));
    CHECK(p.neg(a) == p.number(-x));
    CHECK(p.le(a, b) == (x <= y));
    CHECK(*p.as_number(a) == x);
    CHECK(p.make({}, {}) == 0);
  }
  for (int i = 0; i < 16; ++i)
    for (int j = 0; j < 16; ++j) CHECK(p.add(p.nimber(i), p.nimber(j)) == p.nimber(i ^ j));
  THROWS(p.number(q("1/3")), "not a dyadic");
  CHECK(p.birthday(p.number(q("3/4"))) == 3);
  auto eq = [&](const char* a, const char* b) { CHECK_MSG(parse_game(p, a) == parse_game(p, b), std::string(a) + " = " + b); };
  eq("{0|*}", "^");
  eq("{0|0}", "*");
  eq("^ + ^ + *", "{0|^}");
  eq("{1|-1} + {1|-1}", "0");
  eq("+-1", "{1|-1}");
  eq("{-1|1}", "0");
  eq("{0|1}", "1/2");
  eq("{2|5/2}", "9/4");
  eq("{*|*}", "0");
  eq("3.^", "^3");
  eq("{^|v}", "*");  // both options reverse out
  CHECK(p.outcome(parse_game(p, "^")) == "left");
  CHECK(p.outcome(parse_game(p, "^*")) == "fuzzy");
  CHECK(p.outcome(parse_game(p, "^2*")) == "left");
  THROWS(parse_game(p, "{1|"), "unexpected end");
  THROWS(parse_game(p, "1/3"), "not a dyadic");
  THROWS(parse_game(p, "2 & 3"), "unexpected '&'");
}

void test_thermo() {
  Pool p;
  auto chk = [&](const char* g, const char* mean, const char* temp) {
    auto t = p.thermograph(parse_game(p, g));
    CHECK_MSG(t.mean == q(mean) && t.temperature == q(temp), std::string(g) + " mean " + t.mean.str() + " temp " + t.temperature.str());
  };
  chk("{2|-1}", "1/2", "3/2");
  chk("{{4|0}|-2}", "0", "2");
  chk("*", "0", "0");
  chk("^", "0", "0");
  chk("3/4", "3/4", "-1/4");
  chk("{5|{1|-3}}", "2", "3");
  Rng rng(23);
  for (int it = 0; it < cases(400); ++it) {
    Raw a = random_raw(rng, 3), b = random_raw(rng, 3);
    Gid x = value(p, a), y = value(p, b);
    // Leaves are widened so that hot games appear.
    Gid left = p.add(x, p.integer(rng.range(0, 4)));
    Gid right = p.add(y, p.integer(rng.range(-4, 0)));
    Gid h = p.make({left}, {right});
    auto t = p.thermograph(h), ty = p.thermograph(y);
    CHECK(p.thermograph(p.neg(h)).mean == -t.mean);
    CHECK(p.thermograph(p.add(h, y)).mean == t.mean + ty.mean);  // means add
    CHECK(p.thermograph(p.add(h, y)).temperature <= std::max(t.temperature, ty.temperature));
    CHECK(t.left.at(Rat(0)) == p.left_stop(h));
    CHECK(t.right.at(Rat(0)) == p.right_stop(h));
    // n.G is bracketed by n*mean within a constant (mean value theorem).
    for (int n : {2, 3, 4}) {
      Gid m = p.times(n, h);
      Rat bound = std::max(Rat(0), t.temperature) + Rat(0);
      CHECK(p.left_stop(m) >= Rat(n) * t.mean && p.right_stop(m) <= Rat(n) * t.mean);
      CHECK(p.left_stop(m) - Rat(n) * t.mean <= bound && Rat(n) * t.mean - p.right_stop(m) <= bound);
    }
    for (const auto& w : {t.left, t.right})
      for (size_t i = 1; i < w.pts.size(); ++i) {
        Rat s = (w.pts[i].second - w.pts[i - 1].second) / (w.pts[i].first - w.pts[i - 1].first);
        CHECK(s == Rat(0) || s.abs() == Rat(1));
      }
  }
}

Raw tree(const Ruleset& r, const std::string& s) {
  Raw g;
  for (const auto& t : r.moves(s, true)) g.l.push_back(tree(r, t));
  for (const auto& t : r.moves(s, false)) g.r.push_back(tree(r, t));
  return g;
}

void test_positions() {
  Pool p;
  Rng rng(24);
  auto dom = [&](const char* s) { return p.name(position_value(p, ruleset("domineering"), s)); };
  CHECK(dom("./.") == "1");
  CHECK(dom("..") == "-1");
  CHECK(dom("../..") == "+-1");
  CHECK(dom("../.#") == "*");
  for (const char* rn : {"quickset", "domineering", "toads"}) {
    const Ruleset& r = ruleset(rn);
    for (int it = 0; it < cases(400); ++it) {
      auto pos = [&] {
        std::string s;
        if (std::string(rn) == "quickset") {
          for (int i = rng.range(1, 6); i > 0; --i) s += "LRN"[rng.below(3)];
        } else if (std::string(rn) == "toads") {
          for (int i = rng.range(2, 6); i > 0; --i) s += "TF."[rng.below(3)];
        } else {
          int w = rng.range(1, 3);
          for (int row = rng.range(1, 2); row > 0; --row) {
            for (int i = 0; i < w; ++i) s += rng.below(5) ? '.' : '#';
            if (row > 1) s += '/';
          }
        }
        return s;
      };
      std::string a = pos(), b = pos(), c = pos();
      Raw x = tree(r, a), y = tree(r, b), z = tree(r, c);
      Gid sum = p.add(position_value(p, r, a), p.add(position_value(p, r, b), position_value(p, r, c)));
      CHECK_MSG(p.outcome(sum) == brute({&x, &y, &z}), std::string(rn) + " " + a + "+" + b + "+" + c);
    }
  }
  THROWS(position_value(p, ruleset("toads"), "TX"), "not a toads position");
  // Every quickset strand up to length 7, summarised.
  std::set<Gid> seen;
  int hot = 0, n = 0;
  for (int len = 1; len <= 7; ++len)
    for (int code = 0; code < int(std::pow(3, len) + 0.5); ++code) {
      std::string s;
      for (int i = 0, c = code; i < len; ++i, c /= 3) s += "LRN"[c % 3];
      Gid g = position_value(p, ruleset("quickset"), s);
      seen.insert(g);
      hot += p.thermograph(g).temperature.sign() > 0;
      ++n;
      std::string rev(s.rbegin(), s.rend());
      CHECK(position_value(p, ruleset("quickset"), rev) == g);
    }
  std::printf("  quickset: %d strands, %zu distinct values, %d hot\n", n, seen.size(), hot);
}

void test_impartial() {
  // Kayles 0.77: period 12 from heap 71 (largest exception 70).
  auto k = octal_grundy("0.77", 400);
  int kay[] = {0, 1, 2, 3, 1, 4, 3, 2, 1, 4, 2, 6, 4};
  for (int i = 0; i <= 12; ++i) CHECK(k[size_t(i)] == kay[i]);
  auto per = octal_period("0.77", 400);
  CHECK(per && per->period == 12 && per->preperiod == 71);
  auto dk = octal_period("0.137", 400);  // Dawson's Chess
  CHECK(dk && dk->period == 34 && dk->preperiod == 52);
  for (int i = 1; i < 60; ++i) CHECK(octal_grundy("0.333333", 60)[size_t(i)] == i % 7);
  // Grundy value against the canonical form of the same heap.
  Pool p;
  std::vector<Gid> heap{0};
  for (int h = 1; h <= 14; ++h) {
    std::vector<Gid> o;
    for (int take = 1; take <= 2 && take <= h; ++take)
      for (int a = 0; a <= h - take; ++a) o.push_back(p.add(heap[size_t(a)], heap[size_t(h - take - a)]));
    heap.push_back(p.make(o, o));
    CHECK(p.as_nimber(heap.back()) == k[size_t(h)]);
  }
}

}  // namespace

int main(int argc, char** argv) {
  init(argc, argv);
  test_numbers();
  test_random();
  test_thermo();
  test_positions();
  test_impartial();
  return report("cgt");
}
