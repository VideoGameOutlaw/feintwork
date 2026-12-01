// Minimal test harness: named sections, counted checks, non-zero exit on failure.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <string>

inline long g_checks = 0, g_failed = 0;
inline int g_scale = 100;  // percentage of the default random case counts

inline void check(bool ok, const std::string& what, const char* file, int line) {
  ++g_checks;
  if (ok) return;
  if (++g_failed <= 20) std::printf("FAIL %s:%d %s\n", file, line, what.c_str());
}
#define CHECK(c) check((c), #c, __FILE__, __LINE__)
#define CHECK_MSG(c, m) check((c), (m), __FILE__, __LINE__)
#define CHECK_NEAR(a, b, e) check(std::fabs((a) - (b)) <= (e), std::string(#a " ~ " #b ": ") + std::to_string(a) + " vs " + std::to_string(b), __FILE__, __LINE__)

inline int cases(int n) { return std::max(1, int(long(n) * g_scale / 100)); }

template <class F>
void throws(F f, const std::string& part, const char* file, int line) {
  try {
    f();
  } catch (const std::exception& e) {
    check(std::string(e.what()).find(part) != std::string::npos, "message '" + std::string(e.what()) + "' lacks '" + part + "'", file, line);
    return;
  }
  check(false, "expected an error containing '" + part + "'", file, line);
}
#define THROWS(expr, part) throws([&] { (void)(expr); }, part, __FILE__, __LINE__)

inline int report(const char* suite) {
  std::printf("%s: %ld checks, %ld failed\n", suite, g_checks, g_failed);
  return g_failed ? 1 : 0;
}
inline void init(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  if (argc > 1) g_scale = std::atoi(argv[1]);
}
