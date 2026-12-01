#include <cctype>

#include "lang/ast.hpp"

namespace fw::lang {

std::string Error::render(const std::string& file, const std::string& source) const {
  std::string out = file + ":" + std::to_string(pos.line) + ":" + std::to_string(pos.col) + ": error: " + what() + "\n";
  size_t b = 0;
  for (int l = 1; l < pos.line; ++l) {
    b = source.find('\n', b);
    if (b == std::string::npos) return out;
    ++b;
  }
  std::string line = source.substr(b, source.find('\n', b) - b);
  for (char& ch : line)
    if (ch == '\t') ch = ' ';
  return out + "  " + line + "\n  " + std::string(size_t(pos.col > 0 ? pos.col - 1 : 0), ' ') + "^\n";
}

namespace {

struct Token {
  enum Kind { Eof, Number, Ident, Atom, String, Punct } kind = Eof;
  std::string text;
  Pos pos;
};

std::vector<Token> lex(const std::string& s) {
  std::vector<Token> out;
  size_t i = 0;
  Pos p;
  auto step = [&] {
    if (s[i] == '\n') {
      ++p.line;
      p.col = 1;
    } else {
      ++p.col;
    }
    ++i;
  };
  auto word = [&](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
  while (i < s.size()) {
    char c = s[i];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
      step();
      continue;
    }
    if (c == '#') {
      while (i < s.size() && s[i] != '\n') step();
      continue;
    }
    Token t;
    t.pos = p;
    if (c >= '0' && c <= '9') {
      t.kind = Token::Number;
      while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
        t.text += s[i];
        step();
      }
      if (i + 1 < s.size() && s[i] == '.' && s[i + 1] >= '0' && s[i + 1] <= '9') {
        t.text += '.';
        step();
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
          t.text += s[i];
          step();
        }
      }
      if (i < s.size() && word(s[i])) throw Error(p, "a number cannot be followed directly by a letter");
    } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
      t.kind = Token::Ident;
      while (i < s.size() && word(s[i])) {
        t.text += s[i];
        step();
      }
    } else if (c == ':') {
      step();
      t.kind = Token::Atom;
      while (i < s.size() && word(s[i])) {
        t.text += s[i];
        step();
      }
      if (t.text.empty()) throw Error(t.pos, "expected a word after ':' (atoms look like :parry)");
    } else if (c == '"') {
      step();
      t.kind = Token::String;
      while (true) {
        if (i >= s.size() || s[i] == '\n') throw Error(t.pos, "unterminated string");
        if (s[i] == '"') break;
        t.text += s[i];
        step();
      }
      step();
    } else {
      t.kind = Token::Punct;
      static const char* two[] = {"..", "==", "!=", "<=", ">=", "++", "//"};
      for (const char* w : two)
        if (s.compare(i, 2, w) == 0) t.text = w;
      if (t.text.empty()) {
        if (std::string("(){}[],;=<>+-*/%").find(c) == std::string::npos) {
          std::string shown = static_cast<unsigned char>(c) < 0x80 && std::isprint(static_cast<unsigned char>(c))
                                  ? "'" + std::string(1, c) + "'"
                                  : "a byte outside plain ASCII";
          throw Error(p, "unexpected character " + shown);
        }
        t.text = std::string(1, c);
      }
      for (size_t k = t.text.size(); k-- > 0;) step();
    }
    out.push_back(std::move(t));
  }
  Token e;
  e.pos = p;
  out.push_back(e);
  return out;
}

const char* kReserved[] = {"game", "for", "param", "fn", "let", "draw", "choose", "from", "weights", "seen", "by", "secretly",
                           "knowing", "show", "to", "forget", "if", "else", "while", "in", "together", "end", "return",
                           "and", "or", "not", "true", "false", "then"};

class Parser {
 public:
  explicit Parser(const std::string& s) : t_(lex(s)) {}
  Program program() {
    Program g;
    expect("game");
    if (cur().kind != Token::String && cur().kind != Token::Ident) fail("expected the game's name after 'game'");
    g.name = cur().text;
    ++p_;
    expect("for");
    do {
      Pos at = cur().pos;
      std::string n = ident("a player name");
      for (const auto& q : g.players)
        if (q == n) throw Error(at, "player '" + n + "' is declared twice");
      g.players.push_back(n);
    } while (eat(","));
    if (g.players.size() > 6) fail("at most 6 players are supported");
    expect(";");
    while (is("param") || is("fn")) {
      if (eat("param")) {
        Param p;
        p.pos = cur().pos;
        p.name = ident("a parameter name");
        expect("=");
        p.value = expr();
        expect(";");
        g.params.push_back(std::move(p));
      } else {
        ++p_;
        Function f;
        f.pos = cur().pos;
        f.name = ident("a function name");
        expect("(");
        if (!is(")")) do
            f.params.push_back(ident("a parameter name"));
          while (eat(","));
        expect(")");
        in_fn_ = true;
        f.body = block();
        in_fn_ = false;
        g.functions.push_back(std::move(f));
      }
    }
    while (cur().kind != Token::Eof) g.body.push_back(stmt());
    return g;
  }

 private:
  std::vector<Token> t_;
  size_t p_ = 0;
  int depth_ = 0;
  bool in_fn_ = false;

  struct Deeper {
    Parser& p;
    explicit Deeper(Parser& q) : p(q) {
      if (++p.depth_ > 150) p.fail("nested too deeply");
    }
    ~Deeper() { --p.depth_; }
  };
  const Token& cur() const { return t_[p_]; }
  [[noreturn]] void fail(const std::string& m) const { throw Error(cur().pos, m); }
  bool is(const char* s) const {
    return (cur().kind == Token::Punct || cur().kind == Token::Ident) && cur().text == s;
  }
  bool eat(const char* s) {
    if (!is(s)) return false;
    ++p_;
    return true;
  }
  std::string seen() const {
    if (cur().kind == Token::Eof) return "the end of the file";
    if (cur().kind == Token::Atom) return "':" + cur().text + "'";
    if (cur().kind == Token::String) return "a string";
    return "'" + cur().text + "'";
  }
  void expect(const char* s) {
    if (!eat(s)) fail("expected '" + std::string(s) + "' but found " + seen());
  }
  std::string ident(const char* what) {
    if (cur().kind != Token::Ident) fail("expected " + std::string(what) + " but found " + seen());
    for (const char* r : kReserved)
      if (cur().text == r) fail("expected " + std::string(what) + " but '" + cur().text + "' is a reserved word");
    return t_[p_++].text;
  }
  Block block() {
    Deeper d(*this);
    expect("{");
    Block b;
    while (!is("}")) {
      if (cur().kind == Token::Eof) fail("expected '}' before the end of the file");
      b.push_back(stmt());
    }
    ++p_;
    return b;
  }
  std::unique_ptr<Stmt> make(Stmt::Kind k) const {
    auto s = std::make_unique<Stmt>();
    s->kind = k;
    s->pos = cur().pos;
    return s;
  }
  // Right-hand side of a let or assignment: a draw, a choice or an expression.
  std::unique_ptr<Stmt> rhs(Stmt::Kind plain) {
    if (is("draw")) {
      no_branch_in_fn("draw");
      auto s = make(Stmt::Draw);
      ++p_;
      expect("from");
      s->a = expr();
      if (eat("weights")) s->b = expr();
      if (eat("seen")) {
        expect("by");
        do s->list.push_back(expr());
        while (eat(","));
      }
      return s;
    }
    if (is("choose")) {
      no_branch_in_fn("choose");
      auto s = make(Stmt::Choose);
      ++p_;
      s->a = expr();
      expect("from");
      s->b = expr();
      s->secret = eat("secretly");
      if (eat("knowing")) s->c = expr();
      return s;
    }
    auto s = make(plain);
    s->a = expr();
    return s;
  }
  void no_branch_in_fn(const char* w) const {
    if (in_fn_) fail("'" + std::string(w) + "' is not allowed inside a function");
  }
  std::unique_ptr<Stmt> stmt() {
    Deeper d(*this);
    Pos at = cur().pos;
    std::unique_ptr<Stmt> s;
    if (eat("let")) {
      std::string n = ident("a variable name");
      expect("=");
      s = rhs(Stmt::Let);
      s->name = n;
      s->declares = true;
    } else if (is("draw") || is("choose")) {
      s = rhs(Stmt::Let);
    } else if (is("show")) {
      no_branch_in_fn("show");
      s = make(Stmt::Show);
      ++p_;
      s->a = expr();
      if (eat("to")) do
          s->list.push_back(expr());
        while (eat(","));
    } else if (is("forget")) {
      no_branch_in_fn("forget");
      s = make(Stmt::Forget);
      ++p_;
      s->a = expr();
    } else if (is("if")) {
      return if_stmt();
    } else if (is("while")) {
      s = make(Stmt::While);
      ++p_;
      s->a = expr();
      s->body = block();
      return s;
    } else if (is("for")) {
      s = make(Stmt::For);
      ++p_;
      s->name = ident("a loop variable");
      expect("in");
      s->a = expr();
      s->body = block();
      return s;
    } else if (is("together")) {
      no_branch_in_fn("together");
      s = make(Stmt::Together);
      ++p_;
      s->body = block();
      return s;
    } else if (is("end")) {
      no_branch_in_fn("end");
      s = make(Stmt::End);
      ++p_;
      do s->list.push_back(expr());
      while (eat(","));
    } else if (is("return")) {
      if (!in_fn_) fail("'return' outside a function");
      s = make(Stmt::Return);
      ++p_;
      s->a = expr();
    } else {
      std::string n = ident("a statement");
      if (!is("=")) fail("expected '=' after '" + n + "' but found " + seen());
      ++p_;
      s = rhs(Stmt::Assign);
      s->name = n;
    }
    s->pos = at;
    expect(";");
    return s;
  }
  std::unique_ptr<Stmt> if_stmt() {
    Deeper d(*this);
    auto s = make(Stmt::If);
    ++p_;
    s->a = expr();
    s->body = block();
    if (eat("else")) {
      if (is("if")) s->other.push_back(if_stmt());
      else s->other = block();
    }
    return s;
  }

  ExprP node(Expr::Kind k) const {
    auto e = std::make_unique<Expr>();
    e->kind = k;
    e->pos = cur().pos;
    return e;
  }
  ExprP expr() {
    Deeper d(*this);
    if (is("if")) {
      auto e = node(Expr::Cond);
      ++p_;
      e->kids.push_back(expr());
      expect("then");
      e->kids.push_back(expr());
      expect("else");
      e->kids.push_back(expr());
      return e;
    }
    return binary(0);
  }
  ExprP binary(int level) {
    static const std::vector<std::vector<std::string>> ops = {
        {"or"}, {"and"}, {"==", "!=", "<", ">", "<=", ">=", "in"}, {".."}, {"++"}, {"+", "-"}, {"*", "/", "//", "%"}};
    if (level == int(ops.size())) return unary();
    ExprP l = binary(level + 1);
    int chain = 0;
    while (true) {
      const std::string* op = nullptr;
      for (const auto& o : ops[size_t(level)])
        if (is(o.c_str())) op = &o;
      if (!op) return l;
      if (++chain > 1 && level == 2) fail("comparisons cannot be chained; use 'and'");
      if (chain > 2000) fail("expression too long");
      auto e = node(Expr::Binary);
      e->text = *op;
      ++p_;
      e->kids.push_back(std::move(l));
      e->kids.push_back(binary(level + 1));
      l = std::move(e);
    }
  }
  ExprP unary() {
    Deeper d(*this);
    if (is("-") || is("not")) {
      auto e = node(Expr::Unary);
      e->text = cur().text;
      ++p_;
      e->kids.push_back(unary());
      return e;
    }
    ExprP e = primary();
    for (int n = 0; is("["); ++n) {
      if (n > 100) fail("expression too long");
      auto x = node(Expr::Index);
      ++p_;
      x->kids.push_back(std::move(e));
      x->kids.push_back(expr());
      expect("]");
      e = std::move(x);
    }
    return e;
  }
  ExprP primary() {
    const Token& t = cur();
    if (t.kind == Token::Number) {
      auto e = node(Expr::Num);
      if (t.text.size() > 40) fail("number too long");
      e->num = Rat::parse(t.text);
      ++p_;
      return e;
    }
    if (t.kind == Token::Atom) {
      auto e = node(Expr::Atom);
      e->text = t.text;
      ++p_;
      return e;
    }
    if (is("true") || is("false")) {
      auto e = node(Expr::Bool);
      e->num = Rat(is("true") ? 1 : 0);
      ++p_;
      return e;
    }
    if (eat("(")) {
      ExprP e = expr();
      expect(")");
      return e;
    }
    if (is("[")) {
      auto e = node(Expr::List);
      ++p_;
      if (!is("]")) {
        e->kids.push_back(expr());
        if (eat("for")) {
          e->kind = Expr::Comp;
          e->text = ident("a loop variable");
          expect("in");
          e->kids.push_back(expr());
          if (eat("if")) e->kids.push_back(expr());
        } else {
          while (eat(",")) e->kids.push_back(expr());
        }
      }
      expect("]");
      return e;
    }
    if (t.kind == Token::Ident) {
      auto e = node(Expr::Name);
      e->text = ident("an expression");
      if (eat("(")) {
        e->kind = Expr::Call;
        if (!is(")")) do
            e->kids.push_back(expr());
          while (eat(","));
        expect(")");
      }
      return e;
    }
    fail("expected an expression but found " + seen());
  }
};

}  // namespace

Program parse(const std::string& source) { return Parser(source).program(); }

}  // namespace fw::lang
