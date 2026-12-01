#include <algorithm>
#include <functional>
#include <stdexcept>
#include <unordered_map>

#include "cgt/cgt.hpp"

namespace fw {
namespace {

// --- expression parser ---
class ExprParser {
 public:
  ExprParser(Pool& p, const std::string& t) : p_(p), t_(t) {}
  Gid run() {
    Gid g = sum();
    ws();
    if (i_ != t_.size()) fail("unexpected '" + std::string(1, t_[i_]) + "'");
    return g;
  }

 private:
  Pool& p_;
  const std::string& t_;
  size_t i_ = 0;
  int depth_ = 0;
  [[noreturn]] void fail(const std::string& m) const {
    throw std::runtime_error("column " + std::to_string(i_ + 1) + ": " + m);
  }
  void ws() {
    while (i_ < t_.size() && (t_[i_] == ' ' || t_[i_] == '\t')) ++i_;
  }
  char peek() {
    ws();
    return i_ < t_.size() ? t_[i_] : '\0';
  }
  Gid sum() {
    if (++depth_ > 100) fail("nested too deeply");
    Gid g = term();
    while (true) {
      char c = peek();
      if (c == '+' && !(i_ + 1 < t_.size() && t_[i_ + 1] == '-')) {
        ++i_;
        g = p_.add(g, term());
      } else if (c == '-') {
        ++i_;
        g = p_.sub(g, term());
      } else if (c == '*' || c == '^' || c == 'v') {
        g = p_.add(g, term());  // 1*, 2^*: a number followed by an infinitesimal
      } else {
        break;
      }
    }
    --depth_;
    return g;
  }
  int small_int(int lim, int dflt) {
    if (i_ >= t_.size() || t_[i_] < '0' || t_[i_] > '9') return dflt;
    int n = 0;
    while (i_ < t_.size() && t_[i_] >= '0' && t_[i_] <= '9') {
      n = n * 10 + (t_[i_++] - '0');
      if (n > lim) fail("number above " + std::to_string(lim));
    }
    return n;
  }
  Gid term() {
    if (++depth_ > 100) fail("nested too deeply");
    Gid g = term_inner();
    --depth_;
    return g;
  }
  Gid term_inner() {
    char c = peek();
    if (c == '-') {
      ++i_;
      return p_.neg(term());
    }
    if (c == '+' && i_ + 1 < t_.size() && t_[i_ + 1] == '-') {
      i_ += 2;
      Gid x = term();
      return p_.make({x}, {p_.neg(x)});
    }
    if (c == '*') {
      ++i_;
      return p_.nimber(small_int(32, 1));
    }
    if (c == '^' || c == 'v') {
      ++i_;
      int n = small_int(12, 1);
      return p_.up(c == '^' ? n : -n);
    }
    if (c == '(') {
      ++i_;
      Gid g = sum();
      if (peek() != ')') fail("expected ')'");
      ++i_;
      return g;
    }
    if (c == '{') {
      ++i_;
      std::vector<Gid> l, r;
      if (peek() != '|') do l.push_back(sum());
        while (comma());
      if (peek() != '|') fail("expected '|'");
      ++i_;
      if (peek() != '}') do r.push_back(sum());
        while (comma());
      if (peek() != '}') fail("expected '}'");
      ++i_;
      return p_.make(std::move(l), std::move(r));
    }
    if (c >= '0' && c <= '9') {
      size_t b = i_;
      while (i_ < t_.size() && t_[i_] >= '0' && t_[i_] <= '9') ++i_;
      if (i_ - b > 18) fail("number too long");
      std::string n = t_.substr(b, i_ - b);
      if (i_ < t_.size() && t_[i_] == '.') {
        ++i_;
        if (n.size() > 2 || std::stoi(n) > 24) fail("multiples are limited to 24");
        return p_.times(std::stoi(n), term());
      }
      if (i_ < t_.size() && t_[i_] == '/') {
        size_t d = ++i_;
        while (i_ < t_.size() && t_[i_] >= '0' && t_[i_] <= '9') ++i_;
        if (d == i_ || i_ - d > 18) fail("bad denominator");
        Int den = Int::parse(t_.substr(d, i_ - d));
        if (den.is_zero()) fail("division by zero");
        return p_.number(Rat(Int::parse(n), den));
      }
      return p_.number(Rat(Int::parse(n)));
    }
    fail(c ? "unexpected '" + std::string(1, c) + "'" : std::string("unexpected end"));
  }
  bool comma() {
    if (peek() != ',') return false;
    ++i_;
    return true;
  }
};

// --- rulesets ---
std::vector<std::string> quickset(const std::string& s, bool left) {
  std::vector<std::string> out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] != 'N' && s[i] != (left ? 'L' : 'R')) continue;
    size_t a = i, b = s.size() - i - 1;
    if (a >= b) out.push_back(s.substr(0, a));
    if (b >= a) out.push_back(s.substr(i + 1));
  }
  return out;
}
std::vector<std::string> domineering(const std::string& s, bool left) {
  size_t w = s.find('/');
  size_t step = w == std::string::npos ? s.size() + 1 : w + 1;
  std::vector<std::string> out;
  for (size_t i = 0; i < s.size(); ++i) {
    size_t j = left ? i + step : i + 1;  // Left places vertical dominoes
    if (s[i] != '.' || j >= s.size() || s[j] != '.') continue;
    std::string t = s;
    t[i] = t[j] = '#';
    out.push_back(std::move(t));
  }
  return out;
}
std::vector<std::string> toads(const std::string& s, bool left) {
  std::vector<std::string> out;
  char me = left ? 'T' : 'F', you = left ? 'F' : 'T';
  long d = left ? 1 : -1, n = long(s.size());
  for (long i = 0; i < n; ++i) {
    if (s[size_t(i)] != me) continue;
    for (long k : {d, 2 * d}) {
      long j = i + k;
      if (j < 0 || j >= n || s[size_t(j)] != '.') continue;
      if (k != d && s[size_t(i + d)] != you) continue;
      std::string t = s;
      t[size_t(i)] = '.';
      t[size_t(j)] = me;
      out.push_back(std::move(t));
    }
  }
  return out;
}
bool only(const std::string& s, const char* set, size_t lim) {
  return s.size() <= lim && s.find_first_not_of(set) == std::string::npos;
}
bool valid_quickset(const std::string& s) { return only(s, "LRN", 24); }
bool valid_toads(const std::string& s) { return only(s, "TF.", 20); }
bool valid_domineering(const std::string& s) {
  if (!only(s, ".#/", 40) || s.empty()) return false;
  size_t w = s.find('/');
  if (w == std::string::npos) return true;
  for (size_t i = 0; i < s.size(); ++i)
    if ((s[i] == '/') != (i % (w + 1) == w)) return false;
  return s.size() % (w + 1) == w;
}
const Ruleset kRules[] = {{"quickset", quickset, valid_quickset},
                          {"domineering", domineering, valid_domineering},
                          {"toads", toads, valid_toads}};

}  // namespace

Gid parse_game(Pool& p, const std::string& text) {
  if (text.size() > 4000) throw std::runtime_error("expression too long");
  return ExprParser(p, text).run();
}
const Ruleset& ruleset(const std::string& name) {
  for (const auto& r : kRules)
    if (name == r.name) return r;
  throw std::runtime_error("unknown ruleset '" + name + "' (quickset, domineering, toads)");
}
Gid position_value(Pool& p, const Ruleset& r, const std::string& pos) {
  if (!r.valid(pos)) throw std::runtime_error("'" + pos + "' is not a " + std::string(r.name) + " position");
  std::unordered_map<std::string, Gid> memo;
  std::function<Gid(const std::string&)> go = [&](const std::string& s) -> Gid {
    auto it = memo.find(s);
    if (it != memo.end()) return it->second;
    if (memo.size() > 400000) throw std::runtime_error("position too large");
    std::vector<Gid> l, rr;
    for (const auto& t : r.moves(s, true)) l.push_back(go(t));
    for (const auto& t : r.moves(s, false)) rr.push_back(go(t));
    Gid g = p.make(std::move(l), std::move(rr));
    memo[s] = g;
    return g;
  };
  return go(pos);
}

std::vector<int> octal_grundy(const std::string& code, int n) {
  // Digit d_k governs removing k: bit 0 allows leaving nothing, bit 1 one
  // heap, bit 2 two heaps. The part before the point is ignored unless "4".
  size_t dot = code.find('.');
  if (dot == std::string::npos || code.size() > 40) throw std::runtime_error("an octal code looks like 0.77");
  std::vector<int> d;
  for (size_t i = dot + 1; i < code.size(); ++i) {
    if (code[i] < '0' || code[i] > '7') throw std::runtime_error("octal digits are 0 to 7");
    d.push_back(code[i] - '0');
  }
  if (n < 0 || n > 20000) throw std::runtime_error("heap sizes up to 20000 are supported");
  std::vector<int> g{0};
  std::vector<int> seen(1024, -1);
  for (int h = 1; h <= n; ++h) {
    auto mark = [&](int v) {
      if (size_t(v) >= seen.size()) seen.resize(size_t(v) * 2, -1);
      seen[size_t(v)] = h;
    };
    for (int k = 1; k <= int(d.size()) && k <= h; ++k) {
      int rest = h - k, c = d[size_t(k - 1)];
      if ((c & 1) && rest == 0) mark(0);
      if ((c & 2) && rest > 0) mark(g[size_t(rest)]);
      if (c & 4)
        for (int a = 1; a <= rest - a; ++a) mark(g[size_t(a)] ^ g[size_t(rest - a)]);
    }
    int m = 0;
    while (seen[size_t(m)] == h) ++m;
    g.push_back(m);
  }
  return g;
}
std::optional<Period> octal_period(const std::string& code, int n) {
  auto g = octal_grundy(code, n);
  int t = int(code.size() - code.find('.') - 1);
  // Guy and Smith: if g(h+p) = g(h) for e <= h < 2e + p + t, it holds for all h >= e.
  for (int p = 1; p <= n / 2; ++p) {
    int last = -1;
    for (int h = n - p; h >= 0; --h)
      if (g[size_t(h)] != g[size_t(h + p)]) {
        last = h;
        break;
      }
    int e = std::max(1, last + 1);
    if (2 * e + 2 * p + t > n) continue;
    Period r;
    r.preperiod = e;
    r.period = p;
    for (int h = 0; h < e; ++h)
      if (g[size_t(h)] != g[size_t(h + p)]) r.exceptions.push_back(h);
    return r;
  }
  return std::nullopt;
}

}  // namespace fw
