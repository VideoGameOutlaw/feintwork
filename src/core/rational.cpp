#include "core/rational.hpp"

#include <cstdlib>
#include <algorithm>
#include <cmath>

namespace fw {
namespace {

constexpr i128 kCofactor = i128(1) << 31;
constexpr i128 kSmallMax = (i128(1) << 62) - 1;

void trim(Mag& m) {
  while (!m.empty() && m.back() == 0) m.pop_back();
}
int cmp_mag(const Mag& a, const Mag& b) {
  if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
  for (size_t i = a.size(); i-- > 0;)
    if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
  return 0;
}
Mag add_mag(const Mag& a, const Mag& b) {
  const Mag &x = a.size() >= b.size() ? a : b, &y = a.size() >= b.size() ? b : a;
  Mag r(x.size() + 1);
  uint64_t c = 0;
  for (size_t i = 0; i < x.size(); ++i) {
    c += uint64_t(x[i]) + (i < y.size() ? y[i] : 0);
    r[i] = uint32_t(c);
    c >>= 32;
  }
  r[x.size()] = uint32_t(c);
  trim(r);
  return r;
}
Mag sub_mag(const Mag& a, const Mag& b) {  // requires a >= b
  Mag r(a.size());
  int64_t c = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    c += int64_t(a[i]) - (i < b.size() ? int64_t(b[i]) : 0);
    r[i] = uint32_t(uint64_t(c) & 0xffffffffu);
    c = c < 0 ? -1 : 0;
  }
  trim(r);
  return r;
}
Mag mul_mag(const Mag& a, const Mag& b) {
  Mag r(a.size() + b.size());
  for (size_t i = 0; i < a.size(); ++i) {
    uint64_t c = 0;
    for (size_t j = 0; j < b.size(); ++j) {
      c += uint64_t(a[i]) * b[j] + r[i + j];
      r[i + j] = uint32_t(c);
      c >>= 32;
    }
    r[i + b.size()] = uint32_t(c);
  }
  trim(r);
  return r;
}
uint32_t divmod_small(Mag& a, uint32_t d) {
  uint64_t rem = 0;
  for (size_t i = a.size(); i-- > 0;) {
    rem = (rem << 32) | a[i];
    a[i] = uint32_t(rem / d);
    rem %= d;
  }
  trim(a);
  return uint32_t(rem);
}
// Knuth algorithm D.
void divmod_mag(const Mag& a, const Mag& b, Mag& q, Mag& r) {
  if (cmp_mag(a, b) < 0) {
    q.clear();
    r = a;
    return;
  }
  if (b.size() == 1) {
    q = a;
    uint32_t rem = divmod_small(q, b[0]);
    r.clear();
    if (rem) r.push_back(rem);
    return;
  }
  int s = __builtin_clz(b.back());
  auto shl = [](const Mag& m, int k, size_t size) {
    Mag o(size);
    uint64_t c = 0;
    for (size_t i = 0; i < size; ++i) {
      c |= uint64_t(i < m.size() ? m[i] : 0) << k;
      o[i] = uint32_t(c);
      c >>= 32;
    }
    return o;
  };
  size_t n = b.size(), m = a.size() - n;
  Mag u = shl(a, s, a.size() + 1), v = shl(b, s, n);
  q.assign(m + 1, 0);
  for (size_t j = m + 1; j-- > 0;) {
    uint64_t num = (uint64_t(u[j + n]) << 32) | u[j + n - 1];
    uint64_t qh = num / v[n - 1], rh = num % v[n - 1];
    while (qh >> 32 || qh * v[n - 2] > ((rh << 32) | u[j + n - 2])) {
      --qh;
      rh += v[n - 1];
      if (rh >> 32) break;
    }
    int64_t borrow = 0;
    uint64_t carry = 0;
    for (size_t i = 0; i < n; ++i) {
      carry += qh * v[i];
      int64_t t = int64_t(u[i + j]) - int64_t(uint32_t(carry)) + borrow;
      u[i + j] = uint32_t(uint64_t(t) & 0xffffffffu);
      borrow = t < 0 ? -1 : 0;
      carry >>= 32;
    }
    int64_t t = int64_t(u[j + n]) - int64_t(carry) + borrow;
    u[j + n] = uint32_t(uint64_t(t) & 0xffffffffu);
    if (t < 0) {
      --qh;
      uint64_t c = 0;
      for (size_t i = 0; i < n; ++i) {
        c += uint64_t(u[i + j]) + v[i];
        u[i + j] = uint32_t(c);
        c >>= 32;
      }
      u[j + n] += uint32_t(c);
    }
    q[j] = uint32_t(qh);
  }
  trim(q);
  r.assign(n, 0);
  for (size_t i = 0; i < n; ++i) r[i] = uint32_t((((uint64_t(u[i + 1]) << 32) | u[i]) >> s) & 0xffffffffu);
  trim(r);
}
uint64_t gcd64(uint64_t a, uint64_t b) {
  if (!a || !b) return a | b;
  int s = __builtin_ctzll(a | b);
  a >>= __builtin_ctzll(a);
  while (b) {
    b >>= __builtin_ctzll(b);
    if (a > b) std::swap(a, b);
    b -= a;
  }
  return a << s;
}
u128 gcd128(u128 a, u128 b) {
  while (b) {
    if (!(a >> 64) && !(b >> 64)) return gcd64(uint64_t(a), uint64_t(b));
    u128 t = a % b;
    a = b;
    b = t;
  }
  return a;
}

}  // namespace

void Int::assign128(i128 v) {
  if (v <= kSmallMax && v >= -kSmallMax) {
    small_ = int64_t(v);
    big_.reset();
    return;
  }
  u128 m = v < 0 ? u128(0) - u128(v) : u128(v);
  auto mag = std::make_unique<Mag>();
  for (; m; m >>= 32) mag->push_back(uint32_t(m));
  small_ = v < 0 ? -1 : 1;
  big_ = std::move(mag);
}
Mag Int::mag() const {
  if (big_) return *big_;
  Mag m;
  for (uint64_t v = uint64_t(small_ < 0 ? -small_ : small_); v; v >>= 32) m.push_back(uint32_t(v));
  return m;
}
Int Int::from_mag(Mag m, int sign) {
  trim(m);
  if (m.size() <= 3) {
    i128 v = 0;
    for (size_t i = m.size(); i-- > 0;) v = v * (i128(1) << 32) + m[i];
    return from128(sign < 0 ? -v : v);
  }
  Int r;
  r.small_ = sign;
  r.big_ = std::make_unique<Mag>(std::move(m));
  return r;
}
Int operator+(const Int& a, const Int& b) {
  if (a.is_small() && b.is_small()) return Int::from128(i128(a.small_) + b.small_);
  int sa = a.sign(), sb = b.sign();
  Mag x = a.mag(), y = b.mag();
  if (sa == sb || !sa || !sb) return Int::from_mag(add_mag(x, y), sa ? sa : sb);
  int c = cmp_mag(x, y);
  if (c == 0) return Int();
  return c > 0 ? Int::from_mag(sub_mag(x, y), sa) : Int::from_mag(sub_mag(y, x), sb);
}
Int operator*(const Int& a, const Int& b) {
  if (a.is_small() && b.is_small()) return Int::from128(i128(a.small_) * b.small_);
  if (a.is_zero() || b.is_zero()) return Int();
  return Int::from_mag(mul_mag(a.mag(), b.mag()), a.sign() * b.sign());
}
void Int::divmod(const Int& a, const Int& b, Int& q, Int& r) {
  if (b.is_zero()) throw std::domain_error("division by zero");
  if (a.is_small() && b.is_small()) {
    int64_t x = a.small_, y = b.small_;
    q = Int(static_cast<long long>(x / y));
    r = Int(static_cast<long long>(x % y));
    return;
  }
  int sa = a.sign(), sb = b.sign();
  Mag qm, rm;
  divmod_mag(a.mag(), b.mag(), qm, rm);
  q = from_mag(std::move(qm), sa * sb);
  r = from_mag(std::move(rm), sa);
}
// Lehmer's algorithm: run Euclid on the leading 62 bits, collecting cofactors,
// and apply them to the full numbers once the leading bits no longer decide.
Int Int::gcd(Int a, Int b) {
  a = a.abs();
  b = b.abs();
  if (cmp(a, b) < 0) std::swap(a, b);
  while (!b.is_zero()) {
    if (a.is_small() && b.is_small())
      return Int(static_cast<long long>(gcd64(uint64_t(a.small_), uint64_t(b.small_))));
    size_t n = a.bits();
    auto top = [n](const Int& x) {  // x >> (n - 62)
      size_t shift = n - 62, w = shift / 32, r = shift % 32;
      Mag m = x.mag();
      u128 v = 0;
      for (size_t i = 4; i-- > 0;) v = (v << 32) | (w + i < m.size() ? m[w + i] : 0);
      return int64_t(uint64_t(v >> r) & ((uint64_t(1) << 62) - 1));
    };
    int64_t x = top(a), y = top(b), A = 1, B = 0, C = 0, D = 1;
    while (y + C > 0 && y + D > 0) {
      int64_t q = (x + A) / (y + C);
      if (q != (x + B) / (y + D)) break;
      i128 nc = i128(A) - i128(q) * C, nd = i128(B) - i128(q) * D, ny = i128(x) - i128(q) * y;
      if (nc > kCofactor || nc < -kCofactor || nd > kCofactor || nd < -kCofactor) break;
      A = C;
      B = D;
      C = int64_t(nc);
      D = int64_t(nd);
      x = y;
      y = int64_t(ny);
    }
    if (B == 0) {
      Int r = a % b;
      a = std::move(b);
      b = std::move(r);
    } else {
      Int na = Int(static_cast<long long>(A)) * a + Int(static_cast<long long>(B)) * b;
      b = Int(static_cast<long long>(C)) * a + Int(static_cast<long long>(D)) * b;
      a = std::move(na);
    }
  }
  return a;
}
int Int::cmp(const Int& a, const Int& b) {
  if (a.is_small() && b.is_small()) return a.small_ < b.small_ ? -1 : a.small_ > b.small_;
  if (a.sign() != b.sign()) return a.sign() < b.sign() ? -1 : 1;
  int c = cmp_mag(a.mag(), b.mag());
  return a.sign() < 0 ? -c : c;
}
Int Int::parse(std::string_view s) {
  bool neg = !s.empty() && s[0] == '-';
  if (neg || (!s.empty() && s[0] == '+')) s.remove_prefix(1);
  if (s.empty()) throw std::invalid_argument("empty number");
  Int v;
  for (char c : s) {
    if (c < '0' || c > '9') throw std::invalid_argument("bad digit in number");
    v = v * Int(10) + Int(c - '0');
  }
  return neg ? -v : v;
}
std::string Int::str() const {
  if (is_small()) return std::to_string(small_);
  Mag m = *big_;
  std::string s;
  while (!m.empty()) {
    uint32_t r = divmod_small(m, 1000000000u);
    for (int i = 0; i < 9; ++i, r /= 10) s += char('0' + r % 10);
  }
  while (s.size() > 1 && s.back() == '0') s.pop_back();
  if (small_ < 0) s += '-';
  std::reverse(s.begin(), s.end());
  return s;
}
size_t Int::bits() const {
  Mag m = mag();
  return m.empty() ? 0 : m.size() * 32 - size_t(__builtin_clz(m.back()));
}
double Int::to_double() const {
  if (is_small()) return double(small_);
  double v = 0;
  for (size_t i = big_->size(); i-- > 0;) v = v * 4294967296.0 + (*big_)[i];
  return small_ < 0 ? -v : v;
}

Rat::Rat(Int n, Int d) : n_(std::move(n)), d_(std::move(d)) {
  if (d_.is_zero()) throw std::domain_error("division by zero");
  if (d_.sign() < 0) {
    n_ = -n_;
    d_ = -d_;
  }
  if (d_.is_one()) return;
  Int g = Int::gcd(n_, d_);
  if (!g.is_one()) {
    n_ = n_ / g;
    d_ = d_ / g;
  }
}
Rat Rat::make128(i128 n, i128 d) {  // d > 0
  u128 g = gcd128(n < 0 ? u128(0) - u128(n) : u128(n), u128(d));
  if (g > 1) {
    n /= i128(g);
    d /= i128(g);
  }
  Rat r;
  r.n_ = Int::from128(n);
  r.d_ = Int::from128(d);
  return r;
}
namespace {
bool all_small(const Rat& a, const Rat& b) {
  return a.num().is_small() && a.den().is_small() && b.num().is_small() && b.den().is_small();
}
}  // namespace
Rat operator+(const Rat& a, const Rat& b) {
  if (a.is_zero()) return b;
  if (b.is_zero()) return a;
  if (a.d_.is_one() && b.d_.is_one()) return Rat(a.n_ + b.n_);
  if (all_small(a, b)) {
    // |x| < 2^62, so each product is below 2^124 and the sum below 2^125.
    i128 d = i128(a.d_.small()) * b.d_.small();
    return Rat::make128(i128(a.n_.small()) * b.d_.small() + i128(b.n_.small()) * a.d_.small(), d);
  }
  if (a.d_ == b.d_) return Rat(a.n_ + b.n_, a.d_);
  return Rat(a.n_ * b.d_ + b.n_ * a.d_, a.d_ * b.d_);
}
Rat operator-(const Rat& a, const Rat& b) { return a + (-b); }
Rat operator*(const Rat& a, const Rat& b) {
  if (a.is_zero() || b.is_zero()) return Rat();
  if (a.d_.is_one() && b.d_.is_one()) return Rat(a.n_ * b.n_);
  if (all_small(a, b))
    return Rat::make128(i128(a.n_.small()) * b.n_.small(), i128(a.d_.small()) * b.d_.small());
  // Cross-reduce first: the result is then already in lowest terms.
  Int g1 = Int::gcd(a.n_, b.d_), g2 = Int::gcd(b.n_, a.d_);
  Rat r;
  r.n_ = (a.n_ / g1) * (b.n_ / g2);
  r.d_ = (a.d_ / g2) * (b.d_ / g1);
  return r;
}
Rat operator/(const Rat& a, const Rat& b) {
  if (b.is_zero()) throw std::domain_error("division by zero");
  Rat inv;
  inv.n_ = b.n_.sign() < 0 ? -b.d_ : b.d_;
  inv.d_ = b.n_.abs();
  return a * inv;
}
int Rat::cmp(const Rat& a, const Rat& b) {
  int sa = a.sign(), sb = b.sign();
  if (sa != sb) return sa < sb ? -1 : 1;
  if (a.d_ == b.d_) return Int::cmp(a.n_, b.n_);
  if (all_small(a, b)) {
    i128 x = i128(a.n_.small()) * b.d_.small(), y = i128(b.n_.small()) * a.d_.small();
    return x < y ? -1 : x > y;
  }
  return Int::cmp(a.n_ * b.d_, b.n_ * a.d_);
}
Rat Rat::parse(std::string_view s) {
  if (s.size() > 400) throw std::invalid_argument("number too long");
  size_t slash = s.find('/');
  if (slash != std::string_view::npos) return Rat(Int::parse(s.substr(0, slash)), Int::parse(s.substr(slash + 1)));
  size_t dot = s.find('.');
  if (dot == std::string_view::npos) return Rat(Int::parse(s));
  std::string digits(s.substr(0, dot));
  std::string frac(s.substr(dot + 1));
  if (frac.empty()) throw std::invalid_argument("missing digits after decimal point");
  Int d(1);
  for (char c : frac) {
    if (c < '0' || c > '9') throw std::invalid_argument("bad digit in number");
    d = d * Int(10);
  }
  return Rat(Int::parse(digits + frac), d);
}
Rat Rat::from_double(double v) {
  if (!std::isfinite(v)) throw std::domain_error("not finite");
  int e;
  double m = std::frexp(v, &e);
  Int n = Int(static_cast<long long>(std::ldexp(m, 53)));
  e -= 53;
  Int p(1);
  for (int i = 0; i < std::abs(e); ++i) p = p * Int(2);
  return e >= 0 ? Rat(n * p) : Rat(n, p);
}
std::string Rat::str() const { return is_int() ? n_.str() : n_.str() + "/" + d_.str(); }
double Rat::to_double() const {
  size_t nb = n_.bits(), db = d_.bits();
  if (nb < 900 && db < 900) return n_.to_double() / d_.to_double();
  // Scale so that the integer quotient carries about 64 significant bits.
  long shift = 64 + long(db) - long(nb);
  Int p(1);
  for (long i = 0; i < std::abs(shift); ++i) p = p * Int(2);
  Int q = shift >= 0 ? (n_ * p) / d_ : n_ / (d_ * p);
  return std::ldexp(q.to_double(), int(-shift));
}

}  // namespace fw
