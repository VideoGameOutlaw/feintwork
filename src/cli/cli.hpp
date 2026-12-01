// Command-line plumbing shared by the subcommands.
#pragma once
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/json.hpp"
#include "efg/game.hpp"
#include "nf/matrix.hpp"

namespace fw::cli {

struct Usage : std::runtime_error {
  using std::runtime_error::runtime_error;
};

class Args {
 public:
  Args(int argc, char** argv, int from);
  std::string positional(size_t i, const char* what) const;
  size_t positionals() const { return pos_.size(); }
  std::optional<std::string> get(const std::string& k);
  std::string get(const std::string& k, const std::string& dflt);
  long integer(const std::string& k, long dflt, long lo, long hi);
  double real(const std::string& k, double dflt);
  bool flag(const std::string& k);
  std::map<std::string, Rat> params() const;  // from --set name=value
  void finish() const;                        // rejects unknown options
 private:
  std::vector<std::string> pos_;
  std::vector<std::pair<std::string, std::string>> opt_;
  std::map<std::string, bool> used_;
};

std::string read_file(const std::string& path);  // "-" reads standard input
void write_file(const std::string& path, const std::string& text);
Game load_game(Args& a);
Bimatrix load_matrix(const std::string& path);
Json strategy_json(const Game& g, const Strategy& s);
Strategy read_strategy(const Game& g, const std::string& path);
Json game_json(const Game& g);
void emit(const Json& j);

int cmd_solve(Args& a);
int cmd_exploit(Args& a);
int cmd_analyse(Args& a);
int cmd_play(Args& a);
int cmd_tree(Args& a);
int cmd_cgt(Args& a);
int cmd_board(Args& a);
int cmd_match(Args& a);
int cmd_auction(Args& a);
int cmd_coop(Args& a);
int cmd_vote(Args& a);

}  // namespace fw::cli
