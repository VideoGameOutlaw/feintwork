// Combinatorial game theory: short partizan games in canonical form.
#pragma once
#include <tuple>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/rational.hpp"

namespace fw {

using Gid = int;  // equal games have equal ids

// Continuous piecewise-linear function of temperature on [0, inf).
struct Wall {
  std::vector<std::pair<Rat, Rat>> pts;  // (t, value), first t = 0
  Rat slope;                             // beyond the last point
  Rat at(const Rat& t) const;
};
struct Thermograph {
  Wall left, right;
  Rat mean, temperature;  // temperature of a number x = m/2^k is -1/2^k
};

class Pool {
 public:
  Pool();
  // Canonical form of {left | right}; options are pool ids.
  Gid make(std::vector<Gid> left, std::vector<Gid> right);
  const std::vector<Gid>& left(Gid g) const { return games_[size_t(g)].l; }
  const std::vector<Gid>& right(Gid g) const { return games_[size_t(g)].r; }
  Gid zero() const { return 0; }
  Gid integer(int n);
  Gid number(const Rat& dyadic);  // throws unless the denominator is a power of two
  Gid nimber(int n);
  Gid up(int n);                  // n copies of up
  Gid add(Gid a, Gid b);
  Gid neg(Gid a);
  Gid sub(Gid a, Gid b) { return add(a, neg(b)); }
  Gid times(int n, Gid a);
  bool le(Gid a, Gid b);
  // "zero" (second player wins), "left", "right" or "fuzzy" (first player wins)
  std::string outcome(Gid a);
  std::optional<Rat> as_number(Gid a);
  std::optional<int> as_nimber(Gid a);
  Rat left_stop(Gid a);
  Rat right_stop(Gid a);
  Thermograph thermograph(Gid a);
  int birthday(Gid a);
  std::string name(Gid a);
  size_t size() const { return games_.size(); }

 private:
  struct Opts {
    std::vector<Gid> l, r;
    friend bool operator<(const Opts& a, const Opts& b) { return std::tie(a.l, a.r) < std::tie(b.l, b.r); }
  };
  bool temp_le(const Opts& g, Gid h);  // {g} <= h
  bool le_temp(Gid h, const Opts& g);  // h <= {g}
  Gid intern(Opts o);
  std::vector<Opts> games_;
  std::map<Opts, Gid> index_;
  std::unordered_map<uint64_t, char> le_;
  std::unordered_map<uint64_t, Gid> add_;
  std::unordered_map<Gid, Gid> neg_;
  std::unordered_map<Gid, Thermograph> thermo_;
  std::unordered_map<Gid, std::string> names_;
  std::unordered_map<Gid, int> birth_;
  std::map<Rat, Gid> numbers_;
  std::vector<std::optional<Rat>> value_;  // numeric value per id, filled lazily
  std::vector<Gid> nimbers_;
  int depth_ = 0;
};

// Expressions: numbers (3, -1/2, 3/4), nimbers (*, *2), up and down (^, v, ^3),
// braces {a, b | c}, switches (+-3), sums, differences, 4.x multiples, parentheses.
Gid parse_game(Pool& p, const std::string& text);

// --- rulesets ----------------------------------------------------------------
// A position is a string; moves() returns the positions after one move.
struct Ruleset {
  const char* name;
  std::vector<std::string> (*moves)(const std::string& pos, bool left);
  bool (*valid)(const std::string& pos);
};
// quickset: a strand of stems L, R or N. Cut one of your stems (N is anybody's);
//   the shorter side withers, and on a tie the cutter keeps either side.
// domineering: rows of '.' and '#' separated by '/'.
// toads: T moves right, F left, by one step or a jump over one opponent.
const Ruleset& ruleset(const std::string& name);
Gid position_value(Pool& p, const Ruleset& r, const std::string& pos);

// --- impartial games -----------------------------------------------------------
// Grundy values of heaps 0..n under an octal code such as "0.77" (Kayles).
std::vector<int> octal_grundy(const std::string& code, int n);
struct Period {
  int preperiod = 0, period = 0;
  std::vector<int> exceptions;
};
// Smallest period certified by the octal periodicity theorem, if n suffices.
std::optional<Period> octal_period(const std::string& code, int n);

}  // namespace fw
