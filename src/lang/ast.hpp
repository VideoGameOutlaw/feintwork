// Syntax tree and parser for the Feintwork game language.
#pragma once
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/rational.hpp"

namespace fw::lang {

struct Pos {
  int line = 1, col = 1;
};

// A compile-time or build-time error with a source position. what() includes
// "file:line:col: message", the source line and a caret.
struct Error : std::runtime_error {
  Error(Pos p, const std::string& msg) : std::runtime_error(msg), pos(p) {}
  Pos pos;
  std::string render(const std::string& file, const std::string& source) const;
};

struct Expr;
using ExprP = std::unique_ptr<Expr>;
struct Expr {
  enum Kind { Num, Atom, Bool, Name, List, Index, Unary, Binary, Call, Cond, Comp } kind = Num;
  Pos pos;
  Rat num;
  std::string text;           // name, atom or operator
  std::vector<ExprP> kids;    // operands
  int slot = -1;              // resolved variable
  int fn = -1;                // resolved function; builtins are negative
};

struct Stmt;
using Block = std::vector<std::unique_ptr<Stmt>>;
struct Stmt {
  enum Kind { Let, Assign, Draw, Choose, Show, Forget, If, While, For, Together, End, Return } kind = Let;
  Pos pos;
  std::string name;            // variable receiving a value ("" when none)
  int slot = -1;               // resolved slot; For loops use slot, slot+1, slot+2
  bool declares = false;       // `let`
  bool secret = false;
  ExprP a, b, c;               // meaning depends on kind
  std::vector<ExprP> list;     // payoffs or observers
  Block body, other;
};

struct Function {
  std::string name;
  Pos pos;
  std::vector<std::string> params;
  Block body;
  int slots = 0;
};
struct Param {
  std::string name;
  Pos pos;
  ExprP value;
};
struct Program {
  std::string name;
  std::vector<std::string> players;
  std::vector<Param> params;
  std::vector<Function> functions;
  Block body;
};

Program parse(const std::string& source);

}  // namespace fw::lang
