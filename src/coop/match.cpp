#include <algorithm>
#include <deque>
#include <numeric>
#include <stdexcept>

#include "coop/coop.hpp"

namespace fw {
namespace {

std::vector<std::vector<int>> ranks(const Prefs& p, size_t others) {
  std::vector<std::vector<int>> r(p.size(), std::vector<int>(others, -1));
  for (size_t i = 0; i < p.size(); ++i)
    for (size_t k = 0; k < p[i].size(); ++k) {
      int j = p[i][k];
      if (j < 0 || size_t(j) >= others) throw std::runtime_error("preference list " + std::to_string(i) + " names unknown partner " + std::to_string(j));
      if (r[i][size_t(j)] >= 0) throw std::runtime_error("preference list " + std::to_string(i) + " names " + std::to_string(j) + " twice");
      r[i][size_t(j)] = int(k);
    }
  return r;
}

}  // namespace

std::vector<int> gale_shapley(const Prefs& a, const Prefs& b, std::vector<Proposal>* log) {
  auto rb = ranks(b, a.size());
  ranks(a, b.size());
  std::vector<int> ma(a.size(), -1), mb(b.size(), -1);
  std::vector<size_t> next(a.size(), 0);
  std::deque<int> free(a.size());
  std::iota(free.begin(), free.end(), 0);
  while (!free.empty()) {
    int i = free.front();
    if (next[size_t(i)] >= a[size_t(i)].size()) {
      free.pop_front();
      continue;
    }
    int j = a[size_t(i)][next[size_t(i)]++];
    int rk = rb[size_t(j)][size_t(i)], cur = mb[size_t(j)];
    bool ok = rk >= 0 && (cur < 0 || rk < rb[size_t(j)][size_t(cur)]);
    if (log) log->push_back({i, j, ok, ok ? cur : -1});
    if (!ok) continue;
    free.pop_front();
    if (cur >= 0) {
      ma[size_t(cur)] = -1;
      free.push_front(cur);
    }
    ma[size_t(i)] = j;
    mb[size_t(j)] = i;
  }
  return ma;
}
bool is_stable(const Prefs& a, const Prefs& b, const std::vector<int>& m) {
  auto ra = ranks(a, b.size()), rb = ranks(b, a.size());
  std::vector<int> mb(b.size(), -1);
  for (size_t i = 0; i < m.size(); ++i) {
    if (m[i] < 0) continue;
    if (ra[i][size_t(m[i])] < 0 || rb[size_t(m[i])][i] < 0 || mb[size_t(m[i])] >= 0) return false;
    mb[size_t(m[i])] = int(i);
  }
  for (size_t i = 0; i < a.size(); ++i)
    for (size_t j = 0; j < b.size(); ++j) {
      if (ra[i][j] < 0 || rb[j][i] < 0) continue;
      bool wi = m[i] < 0 || ra[i][j] < ra[i][size_t(m[i])];
      bool wj = mb[j] < 0 || rb[j][i] < rb[j][size_t(mb[j])];
      if (wi && wj) return false;
    }
  return true;
}
std::vector<int> top_trading_cycles(const Prefs& p) {
  size_t n = p.size();
  ranks(p, n);
  std::vector<int> got(n, -1);
  std::vector<char> gone(n, 0);
  for (size_t done = 0; done < n;) {
    std::vector<int> want(n, -1);
    for (size_t i = 0; i < n; ++i) {
      if (gone[i]) continue;
      want[i] = int(i);  // keeps own house when nothing better is left
      for (int h : p[i])
        if (!gone[size_t(h)]) {
          want[i] = h;
          break;
        }
    }
    size_t s = 0;
    while (gone[s]) ++s;
    std::vector<char> seen(n, 0);
    while (!seen[s]) {
      seen[s] = 1;
      s = size_t(want[s]);
    }
    size_t e = s;
    do {
      got[e] = want[e];
      gone[e] = 1;
      ++done;
      e = size_t(want[e]);
    } while (e != s);
  }
  return got;
}

std::optional<std::vector<int>> stable_roommates(const Prefs& prefs) {
  size_t n = prefs.size();
  if (n % 2) return std::nullopt;
  auto rk = ranks(prefs, n);
  for (size_t i = 0; i < n; ++i)
    if (prefs[i].size() != n - 1 || rk[i][i] >= 0) throw std::runtime_error("roommates needs complete lists without oneself");
  std::vector<std::vector<char>> alive(n, std::vector<char>(n, 1));
  for (size_t i = 0; i < n; ++i) alive[i][i] = 0;
  auto kill = [&](int a, int b) { alive[size_t(a)][size_t(b)] = alive[size_t(b)][size_t(a)] = 0; };
  auto nth = [&](int i, int k) {
    for (int j : prefs[size_t(i)])
      if (alive[size_t(i)][size_t(j)] && k-- == 0) return j;
    return -1;
  };
  auto last = [&](int i) {
    for (size_t k = prefs[size_t(i)].size(); k-- > 0;)
      if (alive[size_t(i)][size_t(prefs[size_t(i)][k])]) return prefs[size_t(i)][k];
    return -1;
  };
  auto drop_below = [&](int j, int i) {  // j holds i: drop everyone worse
    for (int k = last(j); k >= 0 && k != i; k = last(j)) kill(j, k);
  };
  // Phase 1.
  std::vector<int> holds(n, -1);
  std::deque<int> q(n);
  std::iota(q.begin(), q.end(), 0);
  while (!q.empty()) {
    int i = q.front();
    q.pop_front();
    int j = nth(i, 0);
    if (j < 0) return std::nullopt;
    int cur = holds[size_t(j)];
    if (cur >= 0 && cur != i) {
      // i is alive on j's list, so j prefers i to the one it holds.
      kill(cur, j);
      q.push_back(cur);
    }
    holds[size_t(j)] = i;
    drop_below(j, i);
  }
  // Phase 2: eliminate rotations.
  while (true) {
    int s = -1;
    for (size_t i = 0; i < n; ++i) {
      if (nth(int(i), 0) < 0) return std::nullopt;
      if (s < 0 && nth(int(i), 1) >= 0) s = int(i);
    }
    if (s < 0) break;
    std::vector<int> path, at(n, -1);
    int p = s;
    while (at[size_t(p)] < 0) {
      at[size_t(p)] = int(path.size());
      path.push_back(p);
      p = last(nth(p, 1));
    }
    std::vector<int> cyc(path.begin() + at[size_t(p)], path.end());
    std::vector<std::pair<int, int>> second;
    for (int x : cyc) second.push_back({x, nth(x, 1)});
    for (auto [x, y] : second) drop_below(y, x);
  }
  std::vector<int> m(n);
  for (size_t i = 0; i < n; ++i) m[i] = nth(int(i), 0);
  return m;
}
bool roommates_stable(const Prefs& p, const std::vector<int>& m) {
  size_t n = p.size();
  auto rk = ranks(p, n);
  for (size_t i = 0; i < n; ++i)
    if (m[i] < 0 || m[size_t(m[i])] != int(i) || m[i] == int(i)) return false;
  for (size_t i = 0; i < n; ++i)
    for (size_t j = 0; j < n; ++j)
      if (i != j && rk[i][j] < rk[i][size_t(m[i])] && rk[j][i] < rk[j][size_t(m[j])]) return false;
  return true;
}

// --- voting ---------------------------------------------------------------------
std::vector<std::string> voting_rules() { return {"plurality", "borda", "copeland", "runoff", "veto"}; }
namespace {
std::vector<std::vector<int>> duel(const Ballots& b, int c) {
  std::vector<std::vector<int>> d(size_t(c), std::vector<int>(size_t(c), 0));
  for (const auto& r : b)
    for (size_t i = 0; i < r.size(); ++i)
      for (size_t j = i + 1; j < r.size(); ++j) ++d[size_t(r[i])][size_t(r[j])];
  return d;
}
int top(const std::vector<int>& s) { return int(std::max_element(s.begin(), s.end()) - s.begin()); }
void check_ballots(const Ballots& b, int c) {
  if (c < 1 || b.empty()) throw std::runtime_error("an election needs ballots and candidates");
  for (const auto& r : b) {
    std::vector<int> s = r;
    std::sort(s.begin(), s.end());
    bool ok = int(s.size()) == c;
    for (int i = 0; ok && i < c; ++i) ok = s[size_t(i)] == i;
    if (!ok) throw std::runtime_error("every ballot must rank each candidate exactly once");
  }
}
}  // namespace
int vote(const std::string& rule, const Ballots& b, int c) {
  check_ballots(b, c);
  std::vector<int> s(size_t(c), 0);
  if (rule == "plurality") {
    for (const auto& r : b) ++s[size_t(r[0])];
    return top(s);
  }
  if (rule == "veto") {
    for (const auto& r : b) --s[size_t(r.back())];
    return top(s);
  }
  if (rule == "borda") {
    for (const auto& r : b)
      for (int i = 0; i < c; ++i) s[size_t(r[size_t(i)])] += c - 1 - i;
    return top(s);
  }
  if (rule == "copeland") {
    auto d = duel(b, c);
    for (size_t i = 0; i < size_t(c); ++i)
      for (size_t j = 0; j < size_t(c); ++j) s[i] += d[i][j] > d[j][i] ? 2 : d[i][j] == d[j][i] ? 1 : 0;
    return top(s);
  }
  if (rule == "runoff") {  // instant runoff; the highest index among the fewest goes first
    std::vector<char> out(size_t(c), 0);
    for (int left = c; left > 1; --left) {
      std::fill(s.begin(), s.end(), 0);
      for (const auto& r : b)
        for (int x : r)
          if (!out[size_t(x)]) {
            ++s[size_t(x)];
            break;
          }
      int lo = -1;
      for (int i = c; i-- > 0;)
        if (!out[size_t(i)] && (lo < 0 || s[size_t(i)] < s[size_t(lo)])) lo = i;
      out[size_t(lo)] = 1;
    }
    return int(std::find(out.begin(), out.end(), 0) - out.begin());
  }
  throw std::runtime_error("unknown voting rule '" + rule + "'");
}
std::optional<int> condorcet_winner(const Ballots& b, int c) {
  check_ballots(b, c);
  auto d = duel(b, c);
  for (int i = 0; i < c; ++i) {
    bool ok = true;
    for (int j = 0; j < c && ok; ++j) ok = i == j || d[size_t(i)][size_t(j)] > d[size_t(j)][size_t(i)];
    if (ok) return i;
  }
  return std::nullopt;
}
std::optional<Manipulation> find_manipulation(const std::string& rule, const Ballots& b, int c) {
  if (c > 7) throw std::runtime_error("manipulation search is limited to 7 candidates");
  int before = vote(rule, b, c);
  for (size_t i = 0; i < b.size(); ++i) {
    Ballots t = b;
    std::vector<int> perm(static_cast<size_t>(c));
    std::iota(perm.begin(), perm.end(), 0);
    auto rank = [&](int x) { return std::find(b[i].begin(), b[i].end(), x); };
    do {
      t[i] = perm;
      int after = vote(rule, t, c);
      if (rank(after) < rank(before)) return Manipulation{int(i), perm, before, after};
    } while (std::next_permutation(perm.begin(), perm.end()));
  }
  return std::nullopt;
}

}  // namespace fw
