// Compiles a game program into an extensive-form game.
#pragma once
#include <map>
#include <string>

#include "efg/game.hpp"
#include "lang/ast.hpp"

namespace fw::lang {

struct Options {
  std::map<std::string, Rat> params;  // overrides for `param` declarations
  size_t max_nodes = 2000000;
  size_t max_steps = 20000000;        // total statements and calls executed
  int max_depth = 2000;               // longest branch
};

Game compile(const std::string& source, const Options& opt = {});
// Like compile, but rethrows language errors as std::runtime_error carrying
// the rendered message with the source line and caret.
Game load_file(const std::string& path, const Options& opt = {});

}  // namespace fw::lang
