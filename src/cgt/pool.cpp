#include <algorithm>
#include <stdexcept>

#include "cgt/cgt.hpp"

namespace fw {
namespace {

uint64_t key(Gid a, Gid b) { return (uint64_t(uint32_t(a)) << 32) | uint32_t(b); }
struct Depth {  // bounds recursion so that deep inputs fail cleanly
  int& d;
  explicit Depth(int& x) : d(x) {
    if (++d > 1500) {
      --d;
      throw std::runtime_error("the game is too deep");
    }
  }
  ~Depth() { --d; }
};
void dedup(std::vector<Gid>& v) {
  std::sort(v.begin(), v.end());
  v.erase(std::unique(v.begin(), v.end()), v.end());
}

}  // namespace

Pool::Pool() {
  intern({});
  numbers_[Rat(0)] = 0;
}
Gid Pool::intern(Opts o) {
  auto it = index_.find(o);
  if (it != index_.end()) return it->second;
  if (games_.size() > 2000000) throw std::runtime_error("too many distinct games");
  Gid id = Gid(games_.size());
  games_.push_back(o);
  index_.emplace(std::move(o), id);
  return id;
}
bool Pool::le(Gid a, Gid b) {
  if (a == b) return true;
  auto it = le_.find(key(a, b));
  if (it != le_.end()) return it->second;
  if (le_.size() > 6000000) throw std::runtime_error("the games are too large to compare");
  auto x = as_number(a), y = as_number(b);
  if (x && y) return *x <= *y;
  Depth guard(depth_);
  bool ok = true;
  for (size_t i = 0; ok && i < games_[size_t(a)].l.size(); ++i) ok = !le(b, games_[size_t(a)].l[i]);
  for (size_t i = 0; ok && i < games_[size_t(b)].r.size(); ++i) ok = !le(games_[size_t(b)].r[i], a);
  le_[key(a, b)] = ok;
  return ok;
}
bool Pool::temp_le(const Opts& g, Gid h) {
  for (Gid x : g.l)
    if (le(h, x)) return false;
  for (Gid x : right(h))
    if (le_temp(x, g)) return false;
  return true;
}
bool Pool::le_temp(Gid h, const Opts& g) {
  for (Gid x : left(h))
    if (temp_le(g, x)) return false;
  for (Gid x : g.r)
    if (le(x, h)) return false;
  return true;
}
Gid Pool::make(std::vector<Gid> l, std::vector<Gid> r) {
  Opts o{std::move(l), std::move(r)};
  dedup(o.l);
  dedup(o.r);
  bool again = true;
  while (again) {  // bypass reversible options
    again = false;
    for (size_t i = 0; i < o.l.size() && !again; ++i)
      for (Gid x : right(o.l[i]))
        if (le_temp(x, o)) {
          auto repl = left(x);
          o.l.erase(o.l.begin() + long(i));
          o.l.insert(o.l.end(), repl.begin(), repl.end());
          dedup(o.l);
          again = true;
          break;
        }
    for (size_t i = 0; i < o.r.size() && !again; ++i)
      for (Gid x : left(o.r[i]))
        if (temp_le(o, x)) {
          auto repl = right(x);
          o.r.erase(o.r.begin() + long(i));
          o.r.insert(o.r.end(), repl.begin(), repl.end());
          dedup(o.r);
          again = true;
          break;
        }
  }
  Opts c;
  for (Gid a : o.l) {
    bool dom = false;
    for (Gid b : o.l) dom = dom || (a != b && le(a, b));
    if (!dom) c.l.push_back(a);
  }
  for (Gid a : o.r) {
    bool dom = false;
    for (Gid b : o.r) dom = dom || (a != b && le(b, a));
    if (!dom) c.r.push_back(a);
  }
  return intern(std::move(c));
}
Gid Pool::neg(Gid a) {
  auto it = neg_.find(a);
  if (it != neg_.end()) return it->second;
  if (auto x = as_number(a)) return number(-*x);
  Depth guard(depth_);
  Opts o;
  for (Gid x : std::vector<Gid>(right(a))) o.l.push_back(neg(x));
  for (Gid x : std::vector<Gid>(left(a))) o.r.push_back(neg(x));
  dedup(o.l);
  dedup(o.r);
  Gid r = intern(std::move(o));
  neg_[a] = r;
  return r;
}
Gid Pool::add(Gid a, Gid b) {
  if (a == 0) return b;
  if (b == 0) return a;
  if (a > b) std::swap(a, b);
  auto it = add_.find(key(a, b));
  if (it != add_.end()) return it->second;
  if (add_.size() > 1000000) throw std::runtime_error("the sum is too large");
  auto na = as_number(a), nb = as_number(b);
  if (na && nb) return number(*na + *nb);
  auto ma = as_nimber(a), mb = as_nimber(b);
  if (ma && mb && (*ma ^ *mb) <= 64) return nimber(*ma ^ *mb);
  Depth guard(depth_);
  if (na || nb) {  // number translation: {GL|GR} + x = {GL + x | GR + x}
    Gid g = na ? b : a, n = na ? a : b;
    std::vector<Gid> l, r;
    for (Gid o : std::vector<Gid>(left(g))) l.push_back(add(o, n));
    for (Gid o : std::vector<Gid>(right(g))) r.push_back(add(o, n));
    Gid sum = make(std::move(l), std::move(r));
    add_[key(a, b)] = sum;
    return sum;
  }
  auto la = left(a), lb = left(b), ra = right(a), rb = right(b);
  std::vector<Gid> l, r;
  for (Gid x : la) l.push_back(add(x, b));
  for (Gid x : lb) l.push_back(add(a, x));
  for (Gid x : ra) r.push_back(add(x, b));
  for (Gid x : rb) r.push_back(add(a, x));
  Gid g = make(std::move(l), std::move(r));
  add_[key(a, b)] = g;
  return g;
}
Gid Pool::times(int n, Gid a) {
  if (n < 0) return neg(times(-n, a));
  Gid r = 0;
  for (int i = 0; i < n; ++i) r = add(r, a);
  return r;
}
Gid Pool::integer(int n) { return number(Rat(n)); }
Gid Pool::number(const Rat& x) {
  auto it = numbers_.find(x);
  if (it != numbers_.end()) return it->second;
  Gid g;
  if (x.is_int()) {
    if (x.abs() > Rat(1000)) throw std::runtime_error("integer game too large: " + x.str());
    // Built upwards so that the recursion stays shallow.
    int n = int(x.num().small()), s = n < 0 ? -1 : 1;
    g = 0;
    for (int i = 1; i <= n * s; ++i) {
      g = s > 0 ? intern({{g}, {}}) : intern({{}, {g}});
      numbers_[Rat(i * s)] = g;
    }
    return g;
  }
  Int d = x.den();
  while (d.is_even()) d = d / Int(2);
  if (!d.is_one() || x.den().bits() > 64) throw std::runtime_error(x.str() + " is not a dyadic number of reasonable size");
  Rat step(Int(1), x.den());
  Gid l = number(x - step), r = number(x + step);
  g = intern({{l}, {r}});
  numbers_[x] = g;
  return g;
}
Gid Pool::nimber(int n) {
  if (n < 0 || n > 64) throw std::runtime_error("nimbers are limited to *0..*64");
  while (int(nimbers_.size()) <= n) {
    std::vector<Gid> o = nimbers_;
    std::sort(o.begin(), o.end());
    nimbers_.push_back(intern({o, o}));
  }
  return nimbers_[size_t(n)];
}
Gid Pool::up(int n) { return times(n, make({0}, {nimber(1)})); }
std::string Pool::outcome(Gid a) {
  bool l = le(0, a), r = le(a, 0);
  return l && r ? "zero" : l ? "left" : r ? "right" : "fuzzy";
}
std::optional<Rat> Pool::as_number(Gid a) {
  while (Gid(value_.size()) <= a) {  // options have smaller ids, so this fills upwards
    const auto &l = games_[value_.size()].l, &r = games_[value_.size()].r;
    std::optional<Rat> x, y, v;
    if (l.empty() && r.empty()) {
      v = Rat(0);
    } else if (l.size() <= 1 && r.size() <= 1) {
      if (!l.empty()) x = value_[size_t(l[0])];
      if (!r.empty()) y = value_[size_t(r[0])];
      if (r.empty() && x) v = *x + Rat(1);
      else if (l.empty() && y) v = *y - Rat(1);
      else if (x && y && *x < *y) v = (*x + *y) / Rat(2);  // canonical dyadics have neighbouring options
    }
    value_.push_back(std::move(v));
  }
  return value_[size_t(a)];
}
std::optional<int> Pool::as_nimber(Gid a) {
  if (left(a) != right(a)) return std::nullopt;
  int n = int(left(a).size());
  if (n > 64 || nimber(n) != a) return std::nullopt;
  return n;
}
Rat Pool::left_stop(Gid a) {
  if (auto n = as_number(a)) return *n;
  std::optional<Rat> best;
  for (Gid x : std::vector<Gid>(left(a))) {
    Rat v = right_stop(x);
    if (!best || v > *best) best = v;
  }
  return *best;
}
Rat Pool::right_stop(Gid a) {
  if (auto n = as_number(a)) return *n;
  std::optional<Rat> best;
  for (Gid x : std::vector<Gid>(right(a))) {
    Rat v = left_stop(x);
    if (!best || v < *best) best = v;
  }
  return *best;
}
int Pool::birthday(Gid a) {
  auto it = birth_.find(a);
  if (it != birth_.end()) return it->second;
  Depth guard(depth_);
  int b = 0;
  for (Gid x : std::vector<Gid>(left(a))) b = std::max(b, 1 + birthday(x));
  for (Gid x : std::vector<Gid>(right(a))) b = std::max(b, 1 + birthday(x));
  birth_[a] = b;
  return b;
}

// --- thermographs ---------------------------------------------------------------
Rat Wall::at(const Rat& t) const {
  if (t >= pts.back().first) return pts.back().second + slope * (t - pts.back().first);
  size_t i = 1;
  while (pts[i].first < t) ++i;
  const auto &a = pts[i - 1], &b = pts[i];
  if (a.first == t) return a.second;
  return a.second + (b.second - a.second) * (t - a.first) / (b.first - a.first);
}
namespace {
Wall tilt(Wall w, const Rat& k) {  // w(t) + k t
  for (auto& p : w.pts) p.second += k * p.first;
  w.slope += k;
  return w;
}
Wall simplify(Wall w) {
  std::vector<std::pair<Rat, Rat>> o;
  for (size_t i = 0; i < w.pts.size(); ++i) {
    if (!o.empty() && i > 0) {
      Rat in = (w.pts[i].second - o.back().second) / (w.pts[i].first - o.back().first);
      Rat out = i + 1 < w.pts.size() ? (w.pts[i + 1].second - w.pts[i].second) / (w.pts[i + 1].first - w.pts[i].first) : w.slope;
      if (in == out) continue;
    }
    o.push_back(w.pts[i]);
  }
  w.pts = std::move(o);
  return w;
}
std::vector<Rat> knots(const Wall& a, const Wall& b) {
  std::vector<Rat> t;
  for (const auto& p : a.pts) t.push_back(p.first);
  for (const auto& p : b.pts) t.push_back(p.first);
  std::sort(t.begin(), t.end());
  t.erase(std::unique(t.begin(), t.end()), t.end());
  // Add crossings inside every interval and on the final ray.
  std::vector<Rat> more;
  for (size_t i = 0; i < t.size(); ++i) {
    Rat d0 = a.at(t[i]) - b.at(t[i]);
    if (i + 1 < t.size()) {
      Rat d1 = a.at(t[i + 1]) - b.at(t[i + 1]);
      if (d0.sign() * d1.sign() < 0) more.push_back(t[i] + (t[i + 1] - t[i]) * d0 / (d0 - d1));
    } else {
      Rat s = a.slope - b.slope;
      if (d0.sign() * s.sign() < 0) more.push_back(t[i] - d0 / s);
    }
  }
  t.insert(t.end(), more.begin(), more.end());
  std::sort(t.begin(), t.end());
  return t;
}
Wall extreme(const Wall& a, const Wall& b, bool mx) {
  Wall w;
  for (const auto& t : knots(a, b)) {
    Rat x = a.at(t), y = b.at(t);
    w.pts.emplace_back(t, mx ? std::max(x, y) : std::min(x, y));
  }
  Rat far = w.pts.back().first + Rat(1);
  Rat x = a.at(far), y = b.at(far);
  w.slope = (mx ? std::max(x, y) : std::min(x, y)) - w.pts.back().second;
  return simplify(std::move(w));
}
Wall cut(const Wall& w, const Rat& t, const Rat& value) {  // constant above t
  Wall o;
  for (const auto& p : w.pts)
    if (p.first < t) o.pts.push_back(p);
  o.pts.emplace_back(t, value);
  o.slope = Rat(0);
  return simplify(std::move(o));
}
}  // namespace

Thermograph Pool::thermograph(Gid a) {
  auto it = thermo_.find(a);
  if (it != thermo_.end()) return it->second;
  Thermograph th;
  if (auto n = as_number(a)) {
    th.left.pts = th.right.pts = {{Rat(0), *n}};
    th.mean = *n;
    th.temperature = -Rat(Int(1), n->den());
  } else {
    bool first = true;
    for (Gid x : std::vector<Gid>(left(a))) {
      Wall w = tilt(thermograph(x).right, Rat(-1));
      th.left = first ? w : extreme(th.left, w, true);
      first = false;
    }
    first = true;
    for (Gid x : std::vector<Gid>(right(a))) {
      Wall w = tilt(thermograph(x).left, Rat(1));
      th.right = first ? w : extreme(th.right, w, false);
      first = false;
    }
    // The walls meet once and stay merged: find the lowest crossing.
    auto ts = knots(th.left, th.right);
    for (const auto& t : ts)
      if (th.left.at(t) <= th.right.at(t)) {
        th.temperature = t;
        break;
      }
    th.mean = th.left.at(th.temperature);
    th.left = cut(th.left, th.temperature, th.mean);
    th.right = cut(th.right, th.temperature, th.mean);
  }
  thermo_[a] = th;
  return th;
}

std::string Pool::name(Gid a) {
  auto it = names_.find(a);
  if (it != names_.end()) return it->second;
  std::string s;
  if (auto n = as_number(a)) {
    s = n->str();
  } else if (auto m = as_nimber(a)) {
    s = *m == 1 ? "*" : "*" + std::to_string(*m);
  } else {
    // number + n.up + nimber, searched over a small range
    Rat st = left_stop(a);
    if (st == right_stop(a)) {
      Gid base = number(st), rest = sub(a, base);
      std::string pre = st.is_zero() ? "" : st.str();
      for (int u = 0; u <= 6 && s.empty(); ++u)
        for (int sg : {1, -1}) {
          if (!s.empty()) break;
          for (int k = 0; k <= 4 && s.empty(); ++k)
            if (add(up(u * sg), nimber(k)) == rest) {
              std::string ups = u == 0 ? "" : std::string(sg > 0 ? "^" : "v") + (u > 1 ? std::to_string(u) : "");
              s = pre + ups + (k ? "*" + (k > 1 ? std::to_string(k) : std::string()) : "");
            }
        }
    }
    if (s.empty() && neg(a) == a && left(a).size() == 1 && right(a).size() == 1) s = "+-" + name(left(a)[0]);
    if (s.empty()) {
      s = "{";
      auto l = left(a), r = right(a);
      for (size_t i = 0; i < l.size(); ++i) s += (i ? "," : "") + name(l[i]);
      s += "|";
      for (size_t i = 0; i < r.size(); ++i) s += (i ? "," : "") + name(r[i]);
      s += "}";
    } else if (s.rfind("+-", 0) == 0 && s.find_first_of("{|") != std::string::npos) {
      s = "+-(" + s.substr(2) + ")";
    }
  }
  names_[a] = s;
  return s;
}

}  // namespace fw
