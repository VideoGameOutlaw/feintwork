#include "lang/value.hpp"

#include <iterator>
#include <algorithm>

namespace fw::lang {
namespace {

constexpr size_t kMaxList = 100000;
const char* kBuiltins[] = {"len", "sum", "min", "max", "abs", "sort", "reverse", "remove", "append", "count", "index", "floor", "set"};
enum { kLen = 1, kSum, kMin, kMax, kAbs, kSort, kReverse, kRemove, kAppend, kCount, kIndex, kFloor, kSet };

Rat floor_rat(const Rat& r) {
  Int q, m;
  Int::divmod(r.num(), r.den(), q, m);
  if (m.sign() < 0) q = q - Int(1);
  return Rat(q);
}
int compare(const Expr& at, const Value& a, const Value& b) {
  if (a.kind == Value::Num && b.kind == Value::Num) return Rat::cmp(a.num, b.num);
  if (a.kind == Value::Atom && b.kind == Value::Atom) return a.atom < b.atom ? -1 : a.atom > b.atom;
  throw Error(at.pos, std::string("cannot order ") + a.kind_name() + " and " + b.kind_name());
}

}  // namespace

const char* Value::kind_name() const {
  static const char* n[] = {"a number", "an atom", "a truth value", "a list"};
  return n[kind];
}
std::string Value::str() const {
  if (kind == Num) return num.str();
  if (kind == Atom) return atom;
  if (kind == Bool) return num.is_zero() ? "false" : "true";
  std::string s = "[";
  for (size_t i = 0; i < list->size(); ++i) s += (i ? "," : "") + (*list)[i].str();
  return s + "]";
}
bool equal(const Value& a, const Value& b) {
  if (a.kind != b.kind) return false;
  if (a.kind == Value::Atom) return a.atom == b.atom;
  if (a.kind != Value::List) return a.num == b.num;
  if (a.list->size() != b.list->size()) return false;
  for (size_t i = 0; i < a.list->size(); ++i)
    if (!equal((*a.list)[i], (*b.list)[i])) return false;
  return true;
}
int builtin_id(const std::string& name) {
  for (int i = 0; i < int(std::size(kBuiltins)); ++i)
    if (name == kBuiltins[i]) return -(i + 1);
  return 0;
}

Rat Evaluator::number(const Expr& e, Slots& s, const char* what) {
  Value v = eval(e, s);
  if (v.kind != Value::Num) throw Error(e.pos, std::string(what) + " must be a number, not " + v.kind_name());
  return v.num;
}
bool Evaluator::truth(const Expr& e, Slots& s) {
  Value v = eval(e, s);
  if (v.kind != Value::Bool) throw Error(e.pos, std::string("a condition must be true or false, not ") + v.kind_name());
  return !v.num.is_zero();
}
std::vector<Value> Evaluator::list(const Expr& e, Slots& s, const char* what) {
  Value v = eval(e, s);
  if (v.kind != Value::List) throw Error(e.pos, std::string(what) + " must be a list, not " + v.kind_name());
  return *v.list;
}
Value Evaluator::eval(const Expr& e, Slots& s) {
  switch (e.kind) {
    case Expr::Num: return Value::number(e.num);
    case Expr::Atom: return Value::word(e.text);
    case Expr::Bool: return Value::boolean(!e.num.is_zero());
    case Expr::Name: return s[size_t(e.slot)];
    case Expr::List: {
      std::vector<Value> v;
      for (const auto& k : e.kids) v.push_back(eval(*k, s));
      return Value::make_list(std::move(v));
    }
    case Expr::Index: {
      Value l = eval(*e.kids[0], s);
      if (l.kind != Value::List) throw Error(e.pos, std::string("only lists can be indexed, not ") + l.kind_name());
      Rat i = number(*e.kids[1], s, "an index");
      if (!i.is_int() || i.sign() < 0 || i >= Rat(static_cast<long long>(l.list->size())))
        throw Error(e.kids[1]->pos, "index " + i.str() + " is outside a list of length " + std::to_string(l.list->size()) +
                                        " (the first index is 0)");
      return (*l.list)[size_t(i.num().small())];
    }
    case Expr::Unary:
      if (e.text == "not") return Value::boolean(!truth(*e.kids[0], s));
      return Value::number(-number(*e.kids[0], s, "the operand of '-'"));
    case Expr::Binary: return binary(e, s);
    case Expr::Call: return e.fn < 0 ? builtin(e, s) : call(e, s);
    case Expr::Cond: return eval(*e.kids[truth(*e.kids[0], s) ? 1 : 2], s);
    case Expr::Comp: {
      std::vector<Value> out;
      for (auto& x : list(*e.kids[1], s, "the source of a comprehension")) {
        tick(e.pos);
        s[size_t(e.slot)] = x;
        if (e.kids.size() == 3 && !truth(*e.kids[2], s)) continue;
        out.push_back(eval(*e.kids[0], s));
      }
      return Value::make_list(std::move(out));
    }
  }
  throw Error(e.pos, "unreachable expression");
}
Value Evaluator::binary(const Expr& e, Slots& s) {
  const std::string& op = e.text;
  if (op == "and") return Value::boolean(truth(*e.kids[0], s) && truth(*e.kids[1], s));
  if (op == "or") return Value::boolean(truth(*e.kids[0], s) || truth(*e.kids[1], s));
  Value a = eval(*e.kids[0], s), b = eval(*e.kids[1], s);
  if (op == "==") return Value::boolean(equal(a, b));
  if (op == "!=") return Value::boolean(!equal(a, b));
  if (op == "<") return Value::boolean(compare(e, a, b) < 0);
  if (op == ">") return Value::boolean(compare(e, a, b) > 0);
  if (op == "<=") return Value::boolean(compare(e, a, b) <= 0);
  if (op == ">=") return Value::boolean(compare(e, a, b) >= 0);
  if (op == "in") {
    if (b.kind != Value::List) throw Error(e.pos, std::string("the right side of 'in' must be a list, not ") + b.kind_name());
    for (const auto& x : *b.list)
      if (equal(a, x)) return Value::boolean(true);
    return Value::boolean(false);
  }
  if (op == "++") {
    if (a.kind != Value::List || b.kind != Value::List) throw Error(e.pos, "'++' joins two lists");
    std::vector<Value> v = *a.list;
    v.insert(v.end(), b.list->begin(), b.list->end());
    if (v.size() > kMaxList) throw Error(e.pos, "list too long");
    return Value::make_list(std::move(v));
  }
  if (a.kind != Value::Num || b.kind != Value::Num)
    throw Error(e.pos, "'" + op + "' needs two numbers, not " + a.kind_name() + " and " + b.kind_name());
  if (op == "..") {
    if (!a.num.is_int() || !b.num.is_int()) throw Error(e.pos, "range ends must be integers");
    if (b.num - a.num > Rat(static_cast<long long>(kMaxList))) throw Error(e.pos, "range too long");
    std::vector<Value> v;
    for (Rat x = a.num; x <= b.num; x += Rat(1)) v.push_back(Value::number(x));
    return Value::make_list(std::move(v));
  }
  Rat r;
  if (op == "+") r = a.num + b.num;
  else if (op == "-") r = a.num - b.num;
  else if (op == "*") r = a.num * b.num;
  else {
    if (b.num.is_zero()) throw Error(e.pos, "division by zero");
    if (op == "/") r = a.num / b.num;
    else if (op == "//") r = floor_rat(a.num / b.num);
    else r = a.num - b.num * floor_rat(a.num / b.num);
  }
  if (r.num().bits() + r.den().bits() > 2000) throw Error(e.pos, "number grew beyond 2000 bits");
  return Value::number(std::move(r));
}
Value Evaluator::builtin(const Expr& e, Slots& s) {
  int id = -e.fn;
  auto need = [&](size_t n) {
    if (e.kids.size() != n)
      throw Error(e.pos, "'" + e.text + "' takes " + std::to_string(n) + " argument" + (n == 1 ? "" : "s") + ", not " +
                             std::to_string(e.kids.size()));
  };
  auto arg_list = [&](size_t i) { return list(*e.kids[i], s, ("argument of '" + e.text + "'").c_str()); };
  auto arg_num = [&](size_t i) { return number(*e.kids[i], s, ("argument of '" + e.text + "'").c_str()); };
  switch (id) {
    case kLen: need(1); return Value::number(Rat(static_cast<long long>(arg_list(0).size())));
    case kAbs: need(1); return Value::number(arg_num(0).abs());
    case kFloor: need(1); return Value::number(floor_rat(arg_num(0)));
    case kSum:
    case kMin:
    case kMax: {
      std::vector<Value> v;
      if (e.kids.size() == 1) v = arg_list(0);
      else
        for (const auto& k : e.kids) v.push_back(eval(*k, s));
      if (v.empty() && id != kSum) throw Error(e.pos, "'" + e.text + "' of an empty list");
      Rat acc(0);
      for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].kind != Value::Num) throw Error(e.pos, "'" + e.text + "' needs numbers");
        if (id == kSum) acc += v[i].num;
        else if (i == 0 || (id == kMin ? v[i].num < acc : v[i].num > acc)) acc = v[i].num;
      }
      return Value::number(acc);
    }
    case kSort: {
      need(1);
      auto v = arg_list(0);
      std::stable_sort(v.begin(), v.end(), [&](const Value& a, const Value& b) { return compare(e, a, b) < 0; });
      return Value::make_list(std::move(v));
    }
    case kReverse: {
      need(1);
      auto v = arg_list(0);
      std::reverse(v.begin(), v.end());
      return Value::make_list(std::move(v));
    }
    case kRemove: {
      need(2);
      auto v = arg_list(0);
      Value x = eval(*e.kids[1], s);
      for (size_t i = 0; i < v.size(); ++i)
        if (equal(v[i], x)) {
          v.erase(v.begin() + long(i));
          return Value::make_list(std::move(v));
        }
      throw Error(e.pos, "'remove': " + x.str() + " is not in the list");
    }
    case kAppend: {
      need(2);
      auto v = arg_list(0);
      if (v.size() >= kMaxList) throw Error(e.pos, "list too long");
      v.push_back(eval(*e.kids[1], s));
      return Value::make_list(std::move(v));
    }
    case kCount: {
      need(2);
      auto v = arg_list(0);
      Value x = eval(*e.kids[1], s);
      long n = std::count_if(v.begin(), v.end(), [&](const Value& y) { return equal(x, y); });
      return Value::number(Rat(n));
    }
    case kIndex: {
      need(2);
      auto v = arg_list(0);
      Value x = eval(*e.kids[1], s);
      for (size_t i = 0; i < v.size(); ++i)
        if (equal(v[i], x)) return Value::number(Rat(static_cast<long long>(i)));
      return Value::number(Rat(-1));
    }
    case kSet: {
      need(3);
      auto v = arg_list(0);
      Rat i = arg_num(1);
      if (!i.is_int() || i.sign() < 0 || i >= Rat(static_cast<long long>(v.size())))
        throw Error(e.kids[1]->pos, "index " + i.str() + " is outside a list of length " + std::to_string(v.size()));
      v[size_t(i.num().small())] = eval(*e.kids[2], s);
      return Value::make_list(std::move(v));
    }
    default: throw Error(e.pos, "unknown builtin");
  }
}
Value Evaluator::call(const Expr& e, Slots& s) {
  const Function& f = prog_.functions[size_t(e.fn)];
  tick(e.pos);
  if (++depth_ > 60) throw Error(e.pos, "calls nested more than 60 deep");
  Slots local(size_t(f.slots));
  for (size_t i = 0; i < f.params.size(); ++i) local[i] = eval(*e.kids[i], s);
  Value out;
  if (!run(f.body, local, out)) throw Error(f.pos, "function '" + f.name + "' ended without 'return'");
  --depth_;
  return out;
}
bool Evaluator::run(const Block& b, Slots& s, Value& out) {
  for (const auto& st : b) {
    tick(st->pos);
    switch (st->kind) {
      case Stmt::Let:
      case Stmt::Assign: s[size_t(st->slot)] = eval(*st->a, s); break;
      case Stmt::If:
        if (run(truth(*st->a, s) ? st->body : st->other, s, out)) return true;
        break;
      case Stmt::While:
        while (truth(*st->a, s)) {
          tick(st->pos);
          if (run(st->body, s, out)) return true;
        }
        break;
      case Stmt::For:
        for (auto& x : list(*st->a, s, "the range of a for loop")) {
          tick(st->pos);
          s[size_t(st->slot)] = x;
          if (run(st->body, s, out)) return true;
        }
        break;
      case Stmt::Return: out = eval(*st->a, s); return true;
      default: throw Error(st->pos, "statement not allowed in a function");
    }
  }
  return false;
}

namespace {

class Resolver {
 public:
  explicit Resolver(Program& p) : p_(p) {}
  int run() {
    scopes_.assign(1, {});
    for (const auto& n : p_.players) declare(n, {});
    for (auto& q : p_.params) {
      expr(*q.value);
      declare(q.name, q.pos);
    }
    globals_ = next_;
    auto saved = scopes_;
    for (size_t i = 0; i < p_.functions.size(); ++i) {
      auto& f = p_.functions[i];
      if (builtin_id(f.name)) throw Error(f.pos, "'" + f.name + "' is a built-in function");
      for (size_t j = 0; j < i; ++j)
        if (p_.functions[j].name == f.name) throw Error(f.pos, "function '" + f.name + "' is declared twice");
    }
    for (auto& f : p_.functions) {
      // Functions see only their own parameters: they are pure.
      scopes_.assign(1, {});
      next_ = 0;
      for (const auto& a : f.params) declare(a, f.pos);
      block(f.body);
      f.slots = next_;
    }
    scopes_ = saved;
    next_ = globals_;
    main_ = true;
    block(p_.body, false);
    return next_;
  }

 private:
  using Scope = std::vector<std::pair<std::string, int>>;
  Program& p_;
  std::vector<Scope> scopes_;
  int next_ = 0, globals_ = 0;
  bool main_ = false;

  int declare(const std::string& n, Pos at) {
    for (const auto& x : scopes_.back())
      if (x.first == n) throw Error(at, "'" + n + "' is already declared in this block");
    scopes_.back().emplace_back(n, next_);
    return next_++;
  }
  int lookup(const std::string& n, Pos at) const {
    for (size_t i = scopes_.size(); i-- > 0;)
      for (const auto& x : scopes_[i])
        if (x.first == n) return x.second;
    throw Error(at, "'" + n + "' is not declared here (a literal word is written :" + n + ")");
  }
  void expr(Expr& e) {
    if (e.kind == Expr::Comp) {
      expr(*e.kids[1]);
      scopes_.emplace_back();
      e.slot = declare(e.text, e.pos);
      if (e.kids.size() == 3) expr(*e.kids[2]);
      expr(*e.kids[0]);
      scopes_.pop_back();
      return;
    }
    if (e.kind == Expr::Name) e.slot = lookup(e.text, e.pos);
    if (e.kind == Expr::Call) {
      e.fn = builtin_id(e.text);
      for (size_t i = 0; e.fn == 0 && i < p_.functions.size(); ++i)
        if (p_.functions[i].name == e.text) {
          e.fn = int(i) + 1;
          if (p_.functions[i].params.size() != e.kids.size())
            throw Error(e.pos, "'" + e.text + "' takes " + std::to_string(p_.functions[i].params.size()) +
                                   " argument(s), not " + std::to_string(e.kids.size()));
        }
      if (e.fn == 0) throw Error(e.pos, "there is no function called '" + e.text + "'");
      if (e.fn > 0) --e.fn;
    }
    for (auto& k : e.kids) expr(*k);
  }
  void block(Block& b, bool scope = true) {
    if (scope) scopes_.emplace_back();
    for (auto& sp : b) {
      Stmt& s = *sp;
      if (s.a) expr(*s.a);
      if (s.b) expr(*s.b);
      if (s.c) expr(*s.c);
      for (auto& l : s.list) expr(*l);
      if (s.kind == Stmt::For) {
        scopes_.emplace_back();
        s.slot = declare(s.name, s.pos);
        next_ += 2;  // hidden list and position
        block(s.body);
        scopes_.pop_back();
        continue;
      }
      if (!s.name.empty()) s.slot = s.declares ? declare(s.name, s.pos) : lookup(s.name, s.pos);
      if (!s.declares && !s.name.empty() && s.slot < globals_ && main_)
        throw Error(s.pos, "'" + s.name + "' is a player or parameter and cannot be reassigned");
      block(s.body, s.kind != Stmt::Together);  // names in a together block stay visible
      block(s.other);
    }
    if (scope) scopes_.pop_back();
  }
};

}  // namespace

int resolve(Program& p) { return Resolver(p).run(); }

}  // namespace fw::lang
