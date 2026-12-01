// Exact integers and rationals. Values below 2^62 live inline; larger ones
// spill to a base-2^32 magnitude. Every Rat is kept in lowest terms.
#pragma once
#include <compare>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fw {

__extension__ typedef __int128 i128;
__extension__ typedef unsigned __int128 u128;

using Mag = std::vector<uint32_t>;

class Int {
 public:
  Int() = default;
  Int(int v) : small_(v) {}
  Int(long v) { assign128(v); }
  Int(long long v) { assign128(v); }
  static Int from128(i128 v) {
    Int r;
    r.assign128(v);
    return r;
  }
  static Int parse(std::string_view s);
  Int(const Int& o) : small_(o.small_), big_(o.big_ ? std::make_unique<Mag>(*o.big_) : nullptr) {}
  Int(Int&&) noexcept = default;
  Int& operator=(const Int& o) {
    if (this != &o) {
      small_ = o.small_;
      big_ = o.big_ ? std::make_unique<Mag>(*o.big_) : nullptr;
    }
    return *this;
  }
  Int& operator=(Int&&) noexcept = default;

  bool is_small() const { return !big_; }
  int64_t small() const { return small_; }
  int sign() const { return small_ < 0 ? -1 : small_ > 0 ? 1 : 0; }
  bool is_zero() const { return small_ == 0; }
  bool is_one() const { return !big_ && small_ == 1; }
  bool is_even() const { return big_ ? ((*big_)[0] & 1) == 0 : (small_ & 1) == 0; }
  Int operator-() const {
    Int r(*this);
    r.small_ = -r.small_;
    return r;
  }
  Int abs() const { return sign() < 0 ? -*this : *this; }
  friend Int operator+(const Int& a, const Int& b);
  friend Int operator-(const Int& a, const Int& b) { return a + (-b); }
  friend Int operator*(const Int& a, const Int& b);
  // Truncated division, as for built-in integers.
  static void divmod(const Int& a, const Int& b, Int& q, Int& r);
  friend Int operator/(const Int& a, const Int& b) {
    Int q, r;
    divmod(a, b, q, r);
    return q;
  }
  friend Int operator%(const Int& a, const Int& b) {
    Int q, r;
    divmod(a, b, q, r);
    return r;
  }
  static Int gcd(Int a, Int b);
  static int cmp(const Int& a, const Int& b);
  friend bool operator==(const Int& a, const Int& b) { return cmp(a, b) == 0; }
  friend std::strong_ordering operator<=>(const Int& a, const Int& b) { return cmp(a, b) <=> 0; }
  std::string str() const;
  double to_double() const;
  size_t bits() const;

 private:
  void assign128(i128 v);
  Mag mag() const;
  static Int from_mag(Mag m, int sign);
  // When big_ is set, small_ holds only the sign (+1 or -1).
  int64_t small_ = 0;
  std::unique_ptr<Mag> big_;
};

class Rat {
 public:
  Rat() : d_(1) {}
  Rat(int v) : n_(v), d_(1) {}
  Rat(long v) : n_(v), d_(1) {}
  Rat(long long v) : n_(v), d_(1) {}
  Rat(Int v) : n_(std::move(v)), d_(1) {}
  Rat(Int n, Int d);
  // Accepts "3", "-3/4" and finite decimals such as "0.25".
  static Rat parse(std::string_view s);
  static Rat from_double(double v);  // exact binary value
  const Int& num() const { return n_; }
  const Int& den() const { return d_; }
  int sign() const { return n_.sign(); }
  bool is_zero() const { return n_.is_zero(); }
  bool is_int() const { return d_.is_one(); }
  Rat operator-() const {
    Rat r(*this);
    r.n_ = -r.n_;
    return r;
  }
  Rat abs() const { return sign() < 0 ? -*this : *this; }
  friend Rat operator+(const Rat& a, const Rat& b);
  friend Rat operator-(const Rat& a, const Rat& b);
  friend Rat operator*(const Rat& a, const Rat& b);
  friend Rat operator/(const Rat& a, const Rat& b);
  Rat& operator+=(const Rat& b) { return *this = *this + b; }
  Rat& operator-=(const Rat& b) { return *this = *this - b; }
  Rat& operator*=(const Rat& b) { return *this = *this * b; }
  Rat& operator/=(const Rat& b) { return *this = *this / b; }
  static int cmp(const Rat& a, const Rat& b);
  friend bool operator==(const Rat& a, const Rat& b) { return a.n_ == b.n_ && a.d_ == b.d_; }
  friend std::strong_ordering operator<=>(const Rat& a, const Rat& b) { return cmp(a, b) <=> 0; }
  std::string str() const;
  double to_double() const;

 private:
  static Rat make128(i128 n, i128 d);
  Int n_, d_;
};

using RVec = std::vector<Rat>;
using RMat = std::vector<RVec>;

}  // namespace fw
