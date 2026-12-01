// Small JSON value. Numbers are kept as their source text so that fractions
// such as 0.1 are read exactly; strings like "2/3" are accepted as rationals.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "core/rational.hpp"

namespace fw {

class Json {
 public:
  enum Kind { Null, Bool, Number, String, Array, Object };
  Json() = default;
  Json(bool b) : kind_(Bool), b_(b) {}
  Json(int v) : kind_(Number), s_(std::to_string(v)) {}
  Json(long v) : kind_(Number), s_(std::to_string(v)) {}
  Json(long long v) : kind_(Number), s_(std::to_string(v)) {}
  Json(unsigned long v) : kind_(Number), s_(std::to_string(v)) {}
  Json(double v);
  Json(const char* s) : kind_(String), s_(s) {}
  Json(std::string s) : kind_(String), s_(std::move(s)) {}
  Json(const Rat& r) : kind_(String), s_(r.str()) {}
  template <class T>
  Json(const std::vector<T>& v) : kind_(Array) {
    for (const auto& x : v) a_.emplace_back(Json(x));
  }
  static Json array() {
    Json j;
    j.kind_ = Array;
    return j;
  }
  static Json object() {
    Json j;
    j.kind_ = Object;
    return j;
  }
  static Json number_text(std::string digits) {
    Json j;
    j.kind_ = Number;
    j.s_ = std::move(digits);
    return j;
  }
  static Json parse(const std::string& text);  // throws std::runtime_error with line:column

  Kind kind() const { return kind_; }
  Json& set(const std::string& k, Json v);
  Json& push(Json v) {
    a_.push_back(std::move(v));
    return *this;
  }
  const Json* find(const std::string& k) const;
  const Json& at(const std::string& k) const;  // throws naming the missing field
  const std::vector<Json>& items() const;
  const std::vector<std::pair<std::string, Json>>& fields() const;
  const std::string& text() const;
  Rat rat() const;
  int integer() const;
  std::string dump(int indent = 2) const;

 private:
  void write(std::string& out, int indent, int depth) const;
  Kind kind_ = Null;
  bool b_ = false;
  std::string s_;
  std::vector<Json> a_;
  std::vector<std::pair<std::string, Json>> o_;
};

}  // namespace fw
