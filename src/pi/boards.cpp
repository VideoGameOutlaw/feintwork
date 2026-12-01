#include <cstdio>
#include <stdexcept>

#include "pi/search.hpp"

namespace fw {
namespace {

// Layout: bits 0..19 burned, 20..24 mover, 25..29 other.
class Cinders : public Board {
 public:
  Cinders(int w, int h) : w_(w), h_(h) {}
  uint64_t start() const override { return pack(0, 0, w_ * h_ - 1); }
  void moves(uint64_t s, std::vector<uint64_t>& out) const override {
    out.clear();
    int me = int(s >> 20 & 31), you = int(s >> 25 & 31);
    uint64_t burnt = s & 0xfffff;
    int x = me % w_, y = me / w_;
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        int nx = x + dx, ny = y + dy, to = ny * w_ + nx;
        if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= w_ || ny >= h_ || to == you || (burnt >> to & 1)) continue;
        out.push_back(pack(burnt | (uint64_t(1) << me), you, to));
      }
  }
  std::optional<int> result(uint64_t s) const override {
    std::vector<uint64_t> m;
    moves(s, m);
    if (m.empty()) return -1;
    return std::nullopt;
  }
  std::string show(uint64_t s) const override {
    std::string t;
    for (int i = 0; i < w_ * h_; ++i) {
      if (i && i % w_ == 0) t += '/';
      t += i == int(s >> 20 & 31) ? 'A' : i == int(s >> 25 & 31) ? 'B' : (s >> i & 1) ? '#' : '.';
    }
    return t;
  }

 private:
  static uint64_t pack(uint64_t burnt, int me, int you) { return burnt | uint64_t(me) << 20 | uint64_t(you) << 25; }
  int w_, h_;
};

// Low 16 bits: mover's marks; next 16: opponent's.
class Row : public Board {
 public:
  Row(int w, int h, int k) : cells_(w * h), w_(w) {
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        for (auto [dx, dy] : {std::pair{1, 0}, {0, 1}, {1, 1}, {1, -1}}) {
          uint32_t m = 0;
          int i = 0;
          for (; i < k; ++i) {
            int nx = x + i * dx, ny = y + i * dy;
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) break;
            m |= 1u << (ny * w + nx);
          }
          if (i == k) lines_.push_back(m);
        }
  }
  uint64_t start() const override { return 0; }
  void moves(uint64_t s, std::vector<uint64_t>& out) const override {
    out.clear();
    uint32_t me = s & 0xffff, you = s >> 16 & 0xffff;
    for (int i = 0; i < cells_; ++i)
      if (!((me | you) >> i & 1)) out.push_back(uint64_t(you) | uint64_t(me | 1u << i) << 16);
  }
  std::optional<int> result(uint64_t s) const override {
    uint32_t me = s & 0xffff, you = s >> 16 & 0xffff;
    for (uint32_t l : lines_)
      if ((you & l) == l) return -1;
    if ((me | you) == (1u << cells_) - 1) return 0;
    return std::nullopt;
  }
  std::string show(uint64_t s) const override {
    std::string t;
    for (int i = 0; i < cells_; ++i) {
      if (i && i % w_ == 0) t += '/';
      t += (s >> i & 1) ? 'x' : (s >> (16 + i) & 1) ? 'o' : '.';
    }
    return t;
  }

 private:
  int cells_, w_;
  std::vector<uint32_t> lines_;
};

// Ring squares 0..n-1 and a hub n joined to every third square. The hare starts
// opposite the hounds and wins by entering square 0, the gate. Hounds may
// enter neither the hub nor the gate.
// Code: hare | h1 << 6 | h2 << 12 | (hounds to move) << 18, with h1 <= h2.
class Heath : public Board {
 public:
  explicit Heath(int n) : n_(n) {}
  uint64_t start() const override { return pack(n_ / 2, 1, n_ - 1, false); }
  void moves(uint64_t s, std::vector<uint64_t>& out) const override {
    out.clear();
    int hare = int(s & 63), a = int(s >> 6 & 63), b = int(s >> 12 & 63);
    bool hounds = s >> 18 & 1;
    if (!hounds) {
      for (int t : near(hare))
        if (t != a && t != b) out.push_back(pack(t, a, b, true));
    } else {
      for (int t : near(a))
        if (t != b && t != 0 && t != n_) out.push_back(pack(hare, t, b, false));
      for (int t : near(b))
        if (t != a && t != 0 && t != n_) out.push_back(pack(hare, a, t, false));
    }
  }
  std::optional<int> result(uint64_t s) const override {
    int hare = int(s & 63), a = int(s >> 6 & 63), b = int(s >> 12 & 63);
    bool hounds = s >> 18 & 1;
    if (hare == 0) return hounds ? -1 : 1;
    if (hare == a || hare == b) return hounds ? 1 : -1;
    std::vector<uint64_t> m;
    moves(s, m);
    if (m.empty()) return -1;
    return std::nullopt;
  }
  std::string show(uint64_t s) const override {
    return "hare " + std::to_string(s & 63) + " hounds " + std::to_string(s >> 6 & 63) + "," + std::to_string(s >> 12 & 63) +
           ((s >> 18 & 1) ? " hounds to move" : " hare to move");
  }

 private:
  static uint64_t pack(int hare, int a, int b, bool hounds) {
    if (a > b) std::swap(a, b);
    return uint64_t(hare) | uint64_t(a) << 6 | uint64_t(b) << 12 | uint64_t(hounds) << 18;
  }
  std::vector<int> near(int v) const {
    std::vector<int> r;
    if (v == n_) {
      for (int i = 3; i < n_; i += 3) r.push_back(i);
      return r;
    }
    r.push_back((v + 1) % n_);
    r.push_back((v + n_ - 1) % n_);
    if (v % 3 == 0 && v != 0) r.push_back(n_);
    return r;
  }
  int n_;
};

}  // namespace

std::unique_ptr<Board> make_board(const std::string& spec) {
  int a = 0, b = 0, k = 0;
  char tail = 0;
  if (std::sscanf(spec.c_str(), "cinders %dx%d%c", &a, &b, &tail) == 2 && a >= 2 && b >= 1 && a <= 20 && b <= 20 && a * b <= 20)
    return std::make_unique<Cinders>(a, b);
  if (std::sscanf(spec.c_str(), "row %dx%d %d%c", &a, &b, &k, &tail) == 3 && a >= 1 && b >= 1 && k >= 1 && k <= 16 && a <= 16 &&
      b <= 16 && a * b <= 16)
    return std::make_unique<Row>(a, b, k);
  if (std::sscanf(spec.c_str(), "heath %d%c", &a, &tail) == 1 && a >= 5 && a <= 40) return std::make_unique<Heath>(a);
  throw std::runtime_error("unknown board '" + spec + "' (try \"cinders 4x3\", \"row 3x3 3\" or \"heath 12\")");
}

}  // namespace fw
