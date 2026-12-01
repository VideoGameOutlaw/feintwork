// Exact rational linear programming.
#pragma once
#include "core/rational.hpp"

namespace fw {

enum class Rel { Le, Ge, Eq };

struct Lp {  // maximise c.x subject to rows; x_j >= 0 unless free[j]
  RVec c;
  RMat a;
  std::vector<Rel> rel;
  RVec b;
  std::vector<char> free;
  explicit Lp(size_t n) : c(n), free(n, 0) {}
  size_t vars() const { return c.size(); }
  RVec& row(Rel r, Rat rhs) {
    a.emplace_back(c.size());
    rel.push_back(r);
    b.push_back(std::move(rhs));
    return a.back();
  }
};

struct LpResult {
  enum Status { Optimal, Infeasible, Unbounded } status = Infeasible;
  Rat value;
  RVec x;
  RVec dual;  // one per row; value == dual.b at the optimum
  long pivots = 0;
};

LpResult solve_lp(const Lp& lp);

// Verifies optimality from scratch: primal feasibility, dual feasibility and
// equality of the two objectives. Independent of how the result was found.
bool certify_lp(const Lp& lp, const LpResult& r);

// Solves a square system; returns false when singular.
bool solve_linear(RMat a, RVec b, RVec& x);

}  // namespace fw
