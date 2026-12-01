// Deterministic generator (xoshiro256** seeded by splitmix64). The standard
// distributions are avoided because their output differs between libraries.
#pragma once
#include <cstddef>
#include <cstdint>

namespace fw {

class Rng {
 public:
  explicit Rng(uint64_t seed = 1) {
    for (auto& w : s_) {
      seed += 0x9e3779b97f4a7c15ull;
      uint64_t z = seed;
      z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
      z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
      w = z ^ (z >> 31);
    }
  }
  uint64_t next() {
    uint64_t r = rotl(s_[1] * 5, 7) * 9, t = s_[1] << 17;
    s_[2] ^= s_[0];
    s_[3] ^= s_[1];
    s_[1] ^= s_[2];
    s_[0] ^= s_[3];
    s_[2] ^= t;
    s_[3] = rotl(s_[3], 45);
    return r;
  }
  double unit() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }
  // Uniform in [0, n); rejection removes modulo bias.
  uint64_t below(uint64_t n) {
    uint64_t lim = ~uint64_t(0) - ~uint64_t(0) % n;
    uint64_t v;
    do v = next();
    while (v >= lim);
    return v % n;
  }
  int range(int lo, int hi) { return lo + int(below(uint64_t(hi - lo + 1))); }
  template <class V>
  void shuffle(V& v) {
    for (size_t i = v.size(); i > 1; --i) {
      size_t j = size_t(below(i));
      auto t = v[i - 1];
      v[i - 1] = v[j];
      v[j] = t;
    }
  }
  // Index drawn from a probability vector.
  template <class V>
  int sample(const V& p) {
    double u = unit(), c = 0;
    int last = 0;
    for (int i = 0; i < int(p.size()); ++i) {
      if (p[i] <= 0) continue;
      last = i;
      c += p[i];
      if (u < c) return i;
    }
    return last;
  }

 private:
  static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
  uint64_t s_[4];
};

}  // namespace fw
