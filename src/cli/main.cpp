#include <cstdio>
#include <cstring>
#include <exception>
#include <new>

#include "cli/cli.hpp"

namespace {
const char* kHelp = R"(feintwork: a computational game theory engine

usage: feintwork COMMAND [arguments]

  solve GAME.fw     find an equilibrium
      --method lp | reduced | cfr | cfr+ | linear | dcfr | pcfr+ | external |
               outcome | baseline | chance | clustered | fp | nfsp | mirror | psro |
               backward
      --iters N  --seed N  --clusters K  --svg FILE (convergence)  --tree FILE (svg)
      --save FILE (strategy JSON)
  exploit GAME.fw --strategy FILE     exact value and exploitability
      --purify T (evaluate the thresholded strategy)  --sequential (refinement check)
      --resolve DEPTH --resolver PLAYER (safe and unsafe subgame re-solving)
  analyse GAME.fw | MATRIX.json       structure; equilibria for matrices
      --svg FILE (2x2 best-response diagram)  --lambda L (quantal response)
  play GAME.fw --as PLAYER            play the equilibrium on standard input
  tree GAME.fw                        compiled game as JSON
  cgt EXPR | --rules NAME POSITION... | --octal CODE --n N
      --svg FILE (thermograph)
  board "SPEC"      --method alphabeta | minimax | pns | mcts | puct | tablebase
      --sims N  --seed N
  match FILE.json   marriage, roommates or houses
  auction FILE.json | --bidders N --shape K
  coop FILE.json    Shapley, Banzhaf, core, nucleolus, or bargaining
  vote FILE.json    voting rules and manipulation

Every command prints JSON. Language parameters: --set name=value.
Exit status: 0 success, 1 error in the input, 2 wrong usage.
)";
}

int main(int argc, char** argv) {
  using namespace fw::cli;
  if (argc < 2 || !std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "help")) {
    std::fputs(kHelp, argc < 2 ? stderr : stdout);
    return argc < 2 ? 2 : 0;
  }
  struct Cmd {
    const char* name;
    int (*run)(Args&);
  };
  const Cmd cmds[] = {{"solve", cmd_solve}, {"exploit", cmd_exploit}, {"analyse", cmd_analyse}, {"play", cmd_play},
                      {"tree", cmd_tree},   {"cgt", cmd_cgt},         {"board", cmd_board},     {"match", cmd_match},
                      {"auction", cmd_auction}, {"coop", cmd_coop},   {"vote", cmd_vote}};
  try {
    for (const auto& c : cmds)
      if (!std::strcmp(argv[1], c.name)) {
        Args a(argc, argv, 2);
        return c.run(a);
      }
    throw Usage("unknown command '" + std::string(argv[1]) + "'");
  } catch (const Usage& e) {
    std::fprintf(stderr, "feintwork: %s\nTry 'feintwork --help'.\n", e.what());
    return 2;
  } catch (const std::bad_alloc&) {
    std::fputs("feintwork: out of memory\n", stderr);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "feintwork: %s\n", e.what());
  }
  return 1;
}
