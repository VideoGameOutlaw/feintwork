// Runtime values and expression evaluation.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "lang/ast.hpp"

namespace fw::lang {

struct Value {
  enum Kind { Num, Atom, Bool, List } kind = Num;
  Rat num;
  std::string atom;
  std::shared_ptr<const std::vector<Value>> list;
  static Value number(Rat r) {
    Value v;
    v.num = std::move(r);
    return v;
  }
  static Value boolean(bool b) {
    Value v;
    v.kind = Bool;
    v.num = Rat(b ? 1 : 0);
    return v;
  }
  static Value word(std::string s) {
    Value v;
    v.kind = Atom;
    v.atom = std::move(s);
    return v;
  }
  static Value make_list(std::vector<Value> x) {
    Value v;
    v.kind = List;
    v.list = std::make_shared<const std::vector<Value>>(std::move(x));
    return v;
  }
  std::string str() const;
  const char* kind_name() const;
};
bool equal(const Value& a, const Value& b);

using Slots = std::vector<Value>;

class Evaluator {
 public:
  Evaluator(const Program& p, size_t max_steps) : prog_(p), budget_(max_steps) {}
  Value eval(const Expr& e, Slots& s);
  Rat number(const Expr& e, Slots& s, const char* what);
  bool truth(const Expr& e, Slots& s);
  std::vector<Value> list(const Expr& e, Slots& s, const char* what);
  void tick(Pos p) {
    if (budget_-- == 0) throw Error(p, "the program ran for too long; check for an endless loop");
  }

 private:
  Value binary(const Expr& e, Slots& s);
  Value builtin(const Expr& e, Slots& s);
  Value call(const Expr& e, Slots& s);
  bool run(const Block& b, Slots& s, Value& out);
  const Program& prog_;
  size_t budget_;
  int depth_ = 0;
};

// Resolves every name to a slot or function; returns the number of main slots.
int resolve(Program& p);
int builtin_id(const std::string& name);  // negative id, or 0 when unknown

}  // namespace fw::lang
