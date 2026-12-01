#include "core/json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace fw {
namespace {

struct Reader {
  const std::string& t;
  size_t p = 0;
  int depth = 0;
  [[noreturn]] void fail(const std::string& m) const {
    int line = 1, col = 1;
    for (size_t i = 0; i < p && i < t.size(); ++i) {
      if (t[i] == '\n') {
        ++line;
        col = 1;
      } else {
        ++col;
      }
    }
    throw std::runtime_error("json:" + std::to_string(line) + ":" + std::to_string(col) + ": " + m);
  }
  void ws() {
    while (p < t.size() && (t[p] == ' ' || t[p] == '\n' || t[p] == '\t' || t[p] == '\r')) ++p;
  }
  bool eat(char c) {
    ws();
    if (p < t.size() && t[p] == c) {
      ++p;
      return true;
    }
    return false;
  }
  unsigned hex4() {
    unsigned v = 0;
    for (int i = 0; i < 4; ++i) {
      if (p >= t.size()) fail("unterminated escape");
      char c = t[p++];
      unsigned d;
      if (c >= '0' && c <= '9') d = unsigned(c - '0');
      else if (c >= 'a' && c <= 'f') d = unsigned(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') d = unsigned(c - 'A' + 10);
      else fail("bad hex digit");
      v = v * 16 + d;
    }
    return v;
  }
  std::string str() {
    std::string s;
    ++p;
    while (true) {
      if (p >= t.size()) fail("unterminated string");
      char c = t[p++];
      if (c == '"') return s;
      if (static_cast<unsigned char>(c) < 0x20) fail("control character in string");
      if (c != '\\') {
        s += c;
        continue;
      }
      if (p >= t.size()) fail("unterminated escape");
      c = t[p++];
      if (c == 'n') s += '\n';
      else if (c == 't') s += '\t';
      else if (c == 'r') s += '\r';
      else if (c == 'b') s += '\b';
      else if (c == 'f') s += '\f';
      else if (c == '"' || c == '\\' || c == '/') s += c;
      else if (c == 'u') {
        unsigned v = hex4();
        if (v >= 0xD800 && v < 0xDC00) {
          if (p + 1 >= t.size() || t[p] != '\\' || t[p + 1] != 'u') fail("lone surrogate");
          p += 2;
          unsigned w = hex4();
          if (w < 0xDC00 || w > 0xDFFF) fail("lone surrogate");
          v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00);
        } else if (v >= 0xDC00 && v <= 0xDFFF) {
          fail("lone surrogate");
        }
        if (v < 0x80) s += char(v);
        else if (v < 0x800) {
          s += char(0xC0 | (v >> 6));
          s += char(0x80 | (v & 63));
        } else if (v < 0x10000) {
          s += char(0xE0 | (v >> 12));
          s += char(0x80 | ((v >> 6) & 63));
          s += char(0x80 | (v & 63));
        } else {
          s += char(0xF0 | (v >> 18));
          s += char(0x80 | ((v >> 12) & 63));
          s += char(0x80 | ((v >> 6) & 63));
          s += char(0x80 | (v & 63));
        }
      } else {
        fail("unknown escape");
      }
    }
  }
  Json value() {
    if (++depth > 200) fail("nested too deeply");
    ws();
    if (p >= t.size()) fail("unexpected end of input");
    Json r;
    char c = t[p];
    if (c == '{') {
      ++p;
      r = Json::object();
      if (!eat('}')) {
        do {
          ws();
          if (p >= t.size() || t[p] != '"') fail("expected a field name");
          std::string k = str();
          if (r.find(k)) fail("duplicate field \"" + k + "\"");
          if (!eat(':')) fail("expected ':'");
          r.set(k, value());
        } while (eat(','));
        if (!eat('}')) fail("expected ',' or '}'");
      }
    } else if (c == '[') {
      ++p;
      r = Json::array();
      if (!eat(']')) {
        do r.push(value());
        while (eat(','));
        if (!eat(']')) fail("expected ',' or ']'");
      }
    } else if (c == '"') {
      r = Json(str());
    } else if (t.compare(p, 4, "true") == 0) {
      p += 4;
      r = Json(true);
    } else if (t.compare(p, 5, "false") == 0) {
      p += 5;
      r = Json(false);
    } else if (t.compare(p, 4, "null") == 0) {
      p += 4;
    } else {
      size_t b = p;
      if (t[p] == '-') ++p;
      size_t d = p;
      while (p < t.size() && t[p] >= '0' && t[p] <= '9') ++p;
      if (p == d) fail("unexpected character");
      if (p < t.size() && t[p] == '.') {
        size_t f = ++p;
        while (p < t.size() && t[p] >= '0' && t[p] <= '9') ++p;
        if (p == f) fail("missing digits after decimal point");
      }
      if (p < t.size() && (t[p] == 'e' || t[p] == 'E')) {
        ++p;
        if (p < t.size() && (t[p] == '+' || t[p] == '-')) ++p;
        size_t f = p;
        while (p < t.size() && t[p] >= '0' && t[p] <= '9') ++p;
        if (p == f || p - f > 3) fail("bad exponent");
      }
      r = Json::number_text(t.substr(b, p - b));
    }
    --depth;
    return r;
  }
};

void quote(std::string& out, const std::string& s) {
  out += '"';
  for (char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char b[8];
      std::snprintf(b, sizeof b, "\\u%04x", c);
      out += b;
    } else {
      out += c;
    }
  }
  out += '"';
}

}  // namespace

Json::Json(double v) {
  if (v == 0) v = 0;  // no negative zero
  if (!std::isfinite(v)) return;  // JSON has no infinities; null is honest
  kind_ = Number;
  char b[40];
  std::snprintf(b, sizeof b, "%.12g", v);
  s_ = b;
}
Json Json::parse(const std::string& text) {
  Reader r{text};
  Json j = r.value();
  r.ws();
  if (r.p != text.size()) r.fail("trailing characters");
  return j;
}
Json& Json::set(const std::string& k, Json v) {
  for (auto& f : o_)
    if (f.first == k) {
      f.second = std::move(v);
      return *this;
    }
  o_.emplace_back(k, std::move(v));
  return *this;
}
const Json* Json::find(const std::string& k) const {
  for (const auto& f : o_)
    if (f.first == k) return &f.second;
  return nullptr;
}
const Json& Json::at(const std::string& k) const {
  if (kind_ != Object) throw std::runtime_error("expected an object with field \"" + k + "\"");
  if (const Json* j = find(k)) return *j;
  throw std::runtime_error("missing field \"" + k + "\"");
}
const std::vector<Json>& Json::items() const {
  if (kind_ != Array) throw std::runtime_error("expected an array");
  return a_;
}
const std::vector<std::pair<std::string, Json>>& Json::fields() const {
  if (kind_ != Object) throw std::runtime_error("expected an object");
  return o_;
}
const std::string& Json::text() const {
  if (kind_ != String && kind_ != Number) throw std::runtime_error("expected a string or number");
  return s_;
}
Rat Json::rat() const {
  try {
    size_t e = text().find_first_of("eE");
    if (kind_ != Number || e == std::string::npos) return Rat::parse(text());
    Rat v = Rat::parse(s_.substr(0, e));
    int k = std::stoi(s_.substr(e + 1));
    for (int i = 0; i < std::abs(k); ++i) v = k > 0 ? v * Rat(10) : v / Rat(10);
    return v;
  } catch (const std::logic_error&) {
    throw std::runtime_error("\"" + s_ + "\" is not a number");
  }
}
int Json::integer() const {
  Rat r = rat();
  if (!r.is_int() || r > Rat(1000000000) || r < Rat(-1000000000)) throw std::runtime_error("\"" + s_ + "\" is not a small integer");
  return int(r.num().small());
}
void Json::write(std::string& out, int indent, int depth) const {
  auto nl = [&](int d) {
    if (indent) {
      out += '\n';
      out.append(size_t(indent * d), ' ');
    }
  };
  auto flat = [](const Json& j) { return j.kind_ != Array && j.kind_ != Object; };
  switch (kind_) {
    case Null: out += "null"; break;
    case Bool: out += b_ ? "true" : "false"; break;
    case Number: out += s_; break;
    case String: quote(out, s_); break;
    case Array: {
      bool one = true;
      for (const auto& x : a_) one = one && flat(x);
      out += '[';
      for (size_t i = 0; i < a_.size(); ++i) {
        if (i) out += one && indent ? ", " : ",";
        if (!one) nl(depth + 1);
        a_[i].write(out, indent, depth + 1);
      }
      if (!one) nl(depth);
      out += ']';
      break;
    }
    case Object:
      out += '{';
      for (size_t i = 0; i < o_.size(); ++i) {
        if (i) out += ',';
        nl(depth + 1);
        quote(out, o_[i].first);
        out += indent ? ": " : ":";
        o_[i].second.write(out, indent, depth + 1);
      }
      if (!o_.empty()) nl(depth);
      out += '}';
      break;
  }
}
std::string Json::dump(int indent) const {
  std::string s;
  write(s, indent, 0);
  return s;
}

}  // namespace fw
