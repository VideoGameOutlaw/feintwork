# Theory notes

## Exactness

All payoffs and chance probabilities are rationals. `Int` keeps values below
2^62 inline and spills to a base-2^32 magnitude; `Rat` is always in lowest
terms. The linear program solver, Lemke-Howson, support enumeration, the
refinements, the cooperative solutions and the certificates never use floating
point. Regret methods, mirror prox, the quantal response branch, replicator
dynamics and auctions use doubles.

## Normal form

**Zero-sum.** The column player's program on a positively shifted matrix; the
row strategy is the dual. The result is re-checked against all pure replies.

**Lemke-Howson.** Two tableaus for the best-response polytopes. Ties in the
ratio test are broken lexicographically on the columns of the initial
identity, so the path cannot cycle in degenerate games.

**Support enumeration** solves the equalising system for every pair of equal
size supports. That is complete for nondegenerate games. **Vertex
enumeration** finds the extreme equilibria of any game by pairing fully
labelled vertices and serves as the reference.

**Perfect and proper.** For two players an equilibrium is trembling-hand
perfect exactly when neither strategy is weakly dominated by a mixture, which
is one program per player. Properness uses the characterisation by
lexicographic probability systems (Blume, Brandenburger and Dekel): the code
enumerates ordered partitions of each player's actions into levels and asks,
level by level, whether beliefs exist under which a strictly better action is
always infinitely more likely. Pairs that can be made strict separately can be
made strict together by averaging, so no branching over ties is needed.

**ESS.** Haigh's criterion: the fitness form must be negative on all mutant
directions. Directions inside the support are eliminated by pivoting; the rest
is strict copositivity, decided by Keller's determinant test.

**Quantal response.** The logit branch is followed from the centroid in
log-probabilities with pseudo-arclength steps, so it can turn back in lambda.

## Extensive form

**Sequence form.** The two-player zero-sum program of von Stengel and of
Koller, Megiddo and von Stengel, over realisation plans. The opponent's plan is
the dual. Both behavioural strategies are then attacked by exact best
responses; `certified` means those two values meet at the reported value.

**Symmetry reduction.** Colour refinement on the program: sequences and
information sets are split until equal colours see equal total coefficients.
The result is an equitable partition, and averaging an optimal solution over
its classes keeps it feasible and optimal (dimension reduction via colour
refinement). The quotient program has one variable and one row per class; the
lifted strategies are certified on the original game. This finds suit
isomorphism and more, without being told about suits.

**Regret minimisation.** One forward and one backward pass over the
pre-ordered node array per update. Variants: vanilla, CFR+ (clipped regrets,
linear averaging), linear, discounted (alpha 1.5, beta 0, gamma 2) and
predictive CFR+ (optimistic, quadratic averaging). Vanilla with simultaneous
updates satisfies two checks in the tests: NashConv is at most the summed
positive immediate regrets over T, and at most the bound of Zinkevich et al.

**Sampling.** External sampling, chance sampling with the strategy frozen per
information set per iteration, and outcome sampling with optional learned
state-action baselines. Baselines cut the variance of the sampled root value
by a factor of about 9 to 370 in the four test games. That is not the same as faster
convergence: on the two-rank Leduc toy the run with baselines was less accurate.

**Mirror prox** with the dilated entropy. Each step is accepted only when the
error term of the analysis is not positive, so
(max distance from the start) / (sum of steps) is a proven bound on the gap.

**Re-solving.** A cut at a given depth is split into independent subgames by
joining nodes that share an information set. The safe version gives the
opponent the option of taking its counterfactual best-response value under the
blueprint. The subgame is solved exactly, and the tests require that the
opponent's exact best response never improves.

**Sequential equilibrium.** Nash is checked first. Then one program per
information set asks whether any belief rationalises the prescribed play; if
not, the answer is no. Otherwise unused actions are given trembles of order
1 to 3 and the limiting beliefs are tested by the one-shot deviation
principle. Failure to find trembles is reported as undecided.

## Combinatorial games

Canonical forms are hash-consed: dominated options removed, reversible ones
bypassed, so equality is identity of numbers. Sums of numbers and of nimbers
are closed forms, and number translation avoids needless work. Thermographs
are exact piecewise-linear walls from temperature 0 up. Octal games use the
Guy-Smith theorem to certify a period.

**Quickset** is an original partizan game. A strand is a row of stems, red,
blue or green. Left cuts red or green, Right cuts blue or green. The cut stem
is removed and the shorter side of the strand withers; on a tie the cutter
chooses which side to keep. Reversing a strand does not change its value. Of
the 3279 strands up to length 7 there are 1369 values, and 1426 strands are
hot.

## Cooperative games and mechanisms

The nucleolus comes from a sequence of programs; a coalition is settled only
when a second program shows its excess is constant on all optima. Kohlberg's
balancedness criterion is checked separately. Irving's algorithm handles
roommates. Revenue equivalence is computed by Gauss-Legendre quadrature for
F(v) = v^k and compared with the closed form
n(n-1)k^2 / ((k(n-1)+1)(kn+1)).

## Dynamics

Alpha-rank uses the multi-population chain with GTH elimination, which has no
subtractions and so keeps tiny stationary masses. PSRO uses exact
meta-equilibria and stops when the exact NashConv is zero.
