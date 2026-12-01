# Feintwork

Feintwork is a computational game theory engine in dependency-free C++20: describe a game in a small language, solve it exactly or iteratively, and measure how far any strategy is from equilibrium.

**[Open the live demo](https://videogameoutlaw.github.io/feintwork/)**: spar with an exact equilibrium, watch regret converge, edit best-response diagrams, animate a stable matching and cut a hedge.

![Plate V of the demo page: a cutting game with the exact value of each strand and a thermograph](docs/img/page.png)

> Built by Claude Opus 5.5, published as an experiment.

## What it does

- **Game language** with players, chance, hidden information, simultaneous moves, parameters, pure functions and exact rational payoffs; a compiler to a flat extensive form; errors with line, column and caret; a perfect-recall check that says what is forgotten. See [docs/language.md](docs/language.md).
- **Normal form**, in exact rationals: zero-sum programs, Lemke-Howson with lexicographic pivoting, support enumeration, vertex enumeration, iterated strict dominance, trembling-hand perfection and properness, ESS, correlated and coarse correlated equilibria for any number of players, potentials, Stackelberg. Logit quantal response by arclength continuation.
- **Extensive form**: exact sequence-form programs with certificates, a lossless symmetry reduction, CFR, CFR+, linear, discounted and predictive CFR, external, outcome and chance sampling, baselines, fictitious play, tabular self-play, mirror prox with a certified bound, safe subgame re-solving, imperfect-recall clustering, purification, exact best responses, sequential equilibrium checks, PSRO.
- **Perfect information**: alpha-beta with a transposition table, proof-number search, UCT and PUCT, retrograde tablebases, backward induction.
- **Combinatorial games**: canonical forms, sums, comparison, stops, thermographs, Grundy values with certified periods, an expression parser and three rulesets, one of them original.
- **Cooperation and mechanisms**: Shapley, Banzhaf, core, nucleolus, bargaining, Gale-Shapley, top trading cycles, stable roommates, five voting rules with manipulation search, auction revenue, VCG.
- **Dynamics**: replicator, best-response graphs, alpha-rank, regret matching, hedge, fictitious play.

Payoffs are points. The sample files in `games/` include textbook games (matching pennies, Kuhn, a Leduc-like toy, Goofspiel, liar's dice, Blotto, a signalling game, the absent-minded driver) and original ones (Fleuret, Lanterns, Footbridge, Couriers, Envoy). Quickset, Cinders and Heath are original boards.

## Build and run

```sh
python3 tools/build.py --out build          # or: cmake -B build && cmake --build build
build/feintwork solve games/kuhn.fw                              # value -1/18, certified
build/feintwork solve games/fleuret.fw --method cfr+ --iters 2000 --svg curve.svg --save s.json
build/feintwork exploit games/fleuret.fw --strategy s.json       # exact gap and best responses
build/feintwork exploit games/leduc_toy.fw --strategy b.json --resolve 3 --resolver Ana
build/feintwork analyse games/envoy.fw
build/feintwork play games/fleuret.fw --as Attack --rounds 5     # with a coach
build/feintwork cgt '{4|{1|-3}} + {2|0}' --svg thermograph.svg   # mean 5/2, temperature 5/2
build/feintwork cgt --rules quickset LNRLR RRL
build/feintwork cgt --octal 0.77 --n 200                         # Kayles: period 12 from 71
build/feintwork board 'heath 12' --method tablebase
echo '{"a":[[3,0],[5,1]],"b":[[3,5],[0,1]]}' > pd.json && build/feintwork analyse pd.json
echo '{"proposers":[[0,1],[1,0]],"receivers":[[1,0],[0,1]]}' | build/feintwork match -
build/feintwork auction --bidders 3 --shape 2
echo '{"players":3,"values":[0,0,0,60,0,50,40,100]}' | build/feintwork coop -
```

Every command prints JSON; `solve`, `analyse` and `cgt` can also draw SVG. Exit status is 0, 1 for bad input and 2 for bad usage. `feintwork --help` lists all options.

File formats: a matrix file has `a` and `b`, or `zero_sum`. A coalitional game lists one value per bitmask of players. `match` takes `proposers` and `receivers`, or `roommates`, or `houses`. `auction` takes `items` and one value per bundle per bidder. `coop` also takes `points` and `threat` for bargaining. `vote` takes `candidates` and `ballots`. Numbers may be written as `"2/3"`.

## How it works

A game program is run along every branch at once. Each player carries a history of observations, and two decisions are in the same information set exactly when the same player moves with the same history. The tree is stored in pre-order, so every solver is a forward loop and a backward loop over an array.

The exact solver writes the sequence-form linear program and solves it with a rational simplex. Nothing is taken on trust: both strategies are attacked by exact best responses, and the result is called certified only when the two attacks meet at the reported value. The same value then judges every iterative method.

The symmetry reduction runs colour refinement on that program. Sequences share a class when they see every other class with the same total weight; averaging an optimum over such classes keeps it optimal, so the smaller program has the same value. On three-card Goofspiel it turns 668 sequences into 344 classes.

Combinatorial games are hash-consed in canonical form, so equal games have equal ids and sums are memoised. [docs/theory.md](docs/theory.md) covers the rest, including properness by lexicographic beliefs, safe re-solving and the mirror prox certificate.

## Measured

On one busy x86-64 Mac, Apple clang 17, `-O2`, single thread, from `build/bench`:

| game | nodes | infosets | compile | exact LP | value | symmetry-reduced LP |
|---|---:|---:|---:|---:|---:|---:|
| kuhn, 3 ranks | 58 | 12 | 1.1 ms | 0.8 ms | -1/18 | 0.6 ms |
| kuhn, 13 ranks | 1418 | 52 | 3.8 ms | 207.8 ms | -5/78 | 208.5 ms |
| fleuret | 185 | 24 | 0.8 ms | 5.2 ms | 1/18 | 5.6 ms |
| liar's dice, 3 faces | 1147 | 192 | 6.4 ms | 159.3 ms | 1/9 | 249.1 ms |
| leduc toy, 2 ranks | 195 | 56 | 1.2 ms | 24.1 ms | 0 | 2.0 ms |
| leduc toy, 3 ranks | 733 | 120 | 3.1 ms | 12447.9 ms | -69926057354269/895267328620270 | 12855.2 ms |
| goofspiel, 3 cards | 850 | 546 | 5.2 ms | 1799.7 ms | 0 | 47.7 ms |

| method on leduc toy, 3 ranks | iterations | time | NashConv | ns per node visit |
|---|---:|---:|---:|---:|
| CFR | 1000 | 33 ms | 1.32e-02 | 22.6 |
| CFR+ | 1000 | 34 ms | 7.24e-04 | 23.4 |
| linear CFR | 1000 | 34 ms | 5.73e-03 | 23.1 |
| discounted CFR | 1000 | 34 ms | 1.68e-04 | 23.3 |
| predictive CFR+ | 1000 | 34 ms | 9.68e-04 | 23.0 |
| external sampling | 50000 | 196 ms | 5.92e-02 | n/a |
| outcome sampling | 50000 | 171 ms | 2.43e-01 | n/a |
| outcome sampling with baselines | 50000 | 176 ms | 1.98e-01 | n/a |
| chance sampling | 50000 | 394 ms | 4.27e-02 | n/a |
| fictitious play | 500 | 18 ms | 9.29e-02 | n/a |
| mirror prox | 500 | 16 ms | 1.52e-02 | n/a |

| task | time | result |
|---|---:|---|
| Lemke-Howson, 2000 random 8x8 games | 437 ms | 2000 exact equilibria |
| canonical forms of all 19683 quickset strands of length 9 | 3401 ms | 12371 canonical games |
| alpha-beta, four in a row on 4x4 | 224 ms | value 0, 1028223 nodes |
| tablebase, heath 40 | 103 ms | 58384 positions |

## Tests

```sh
for t in lang normal extensive search cgt social; do build/test_$t || break; done
python3 tests/oracle.py build/feintwork     # independent Python, standard library only
python3 tests/mutants.py                    # planted bugs; takes a while
cd web && npm ci && npm run build && npm test
```

What the suites compare, with counts from a full run here:

| suite | checks | what is compared |
|---|---:|---|
| lang | 561,936 | 27 expressions, 34 error messages, 20,000 fuzzed programs (well-formed or rejected with a position), 20,000 fuzzed expressions and JSON texts |
| normal | 916,050 | big rationals against identities and Euclid; 6,000 random programs, each certified; 30,000 random bimatrix games (5,940 degenerate) where 136,597 Lemke-Howson runs and support enumeration match exhaustive vertex enumeration; refinements, ESS, correlated equilibria, quantal response |
| extensive | 18,508 | 7,762 best responses against 191,389 enumerated pure strategies, exactly; 1,433 random trees solved exactly, 764 also by the strategic-form program; every iterative method on four games against the exact value and its bound; re-solving, clustering, refinement |
| search | 31,445 | alpha-beta, proof-number search and MCTS against full minimax; tablebases against an independent forward search, values and depths |
| cgt | 115,157 | outcomes, sums, comparisons and negatives of random games against brute-force play; thermographs against stops and mean values; Kayles and Dawson's Chess periods |
| social | 461,621 | Shapley and Banzhaf against definitions, nucleolus against Kohlberg's criterion, matchings and roommates against enumeration, VCG against enumeration and deviations, revenue equivalence, PSRO against exact values |
| oracle | 1,109 (seed 1) | Python rewrites of three games, best responses, equilibrium sets, Quickset play, Kayles, matchings, Shapley and VCG, driven through the command line |
| mutants | 31 | planted bugs, all caught |
| page | 19 | the TypeScript engine reproduces the C++ iterates to 1e-9 and the exact equilibria, values and proposal logs; every view is built in a small DOM and driven, with text checked for overflow and legibility at 375px |

In those iterative runs every NashConv is below its theoretical bound, and the distance of the average value from the exact value is below NashConv. Examples after 1000 iterations: CFR+ 1.8e-4 on Kuhn and 6.4e-5 on Fleuret; predictive CFR+ 4.7e-8 and 4.1e-7; mirror prox after 600 iterations 2.0e-3 on Fleuret with a certified bound of 2.6e-3. Safe re-solving improved 10 of 12 blueprints and never hurt; the unsafe version hurt once. AddressSanitizer and UndefinedBehaviorSanitizer runs of all suites, with fewer random cases, are clean.

## Limitations

- Exact solving is for small games. Three-rank Leduc toy (120 information sets) takes about 13 seconds because the optimal basis has enormous rationals; 1000 CFR+ iterations take milliseconds.
- The sequence form, re-solving, baselines, mirror prox and PSRO need two players and zero sum. CFR runs on any number of players but then promises no equilibrium.
- Support enumeration is complete for nondegenerate games only. For degenerate games the tool lists extreme equilibria, not the whole components.
- The sequential equilibrium check proves yes or no when it can and otherwise says undecided. Properness is limited to five actions per player.
- Baselines lower the sampled variance but did not always speed up convergence; see the theory notes.
- The clustering is a simple k-means on values against uniform play. It can make play much more exploitable, and `solve` shows how much.
- There is no neural network anywhere; `nfsp` is a tabular analogue.
- The language has no strings beyond atoms, no modules, and a tree limit of two million nodes.
- Auctions assume independent private values with F(v) = v^k.

## License

MIT
