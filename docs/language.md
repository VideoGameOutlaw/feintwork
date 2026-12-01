# The game language

A game file is a program that is run along every branch at once. Each `draw`
and each `choose` splits the run; `end` stops a branch and pays the players.
The compiler explores all branches and stores the result as an extensive-form
game.

```
game "Pennies" for Even, Odd;      # players, at most six
param stake = 1;                   # can be overridden with --set stake=2
fn pay(a, b, s) { return if a == b then s else -s; }   # pure function

together {                         # simultaneous moves
  let a = choose Even from [:heads, :tails];
  let b = choose Odd from [:heads, :tails];
}
end pay(a, b, stake), -pay(a, b, stake);
```

## Statements

| form | meaning |
|---|---|
| `let x = E;` `x = E;` | declare, assign |
| `let x = draw from LIST;` | chance; equal outcomes are merged |
| `... weights LIST` | unnormalised exact weights, zero allowed |
| `... seen by P, Q` | those players observe the outcome |
| `let x = choose P from LIST;` | player `P` picks; everybody sees it |
| `... secretly` | only the chooser sees it |
| `... knowing E` | the information set is the value of `E` instead of the remembered history |
| `show E;` `show E to P, Q;` | adds an observation to the named players |
| `forget P;` | clears what a player remembers |
| `together { ... }` | observations made inside are delivered when the block ends |
| `if`, `else`, `while`, `for x in LIST` | as usual |
| `end E, E, ...;` | one payoff per player |

A player name is the number of its seat, so `1 - turn` is the other player in
a two-player game.

## Values and expressions

Numbers are exact rationals, words are written `:raise`, lists are
`[1, 2, 3]` or `1..3`, truth values come from comparisons. Operators by
increasing strength: `or`, `and`, comparisons and `in`, `..`, `++` (join),
`+ -`, `* / // %`, unary `- not`, indexing. Conditional: `if C then A else B`.
Comprehension: `[x * x for x in 1..9 if x % 2 == 0]`.

Functions: `len sum min max abs floor sort reverse remove append set count
index`.

## Information

Each player carries a history of observations: what it was shown, what it saw
others do and what it did itself. Two decisions are in the same information
set exactly when the same player moves with the same history. So perfect
recall is the default and can only be lost through `knowing` or `forget`.

If two such decisions offer different options the compiler stops, because the
player could tell them apart by looking at the options:

```
bad.fw:3:9: error: A cannot tell this decision from the one at line 3 (both
look like []) but the options differ: {l, r} here, {l} there
```

The recall check compares, at every node of an information set, the owner's
last (information set, action) pair. Equality of that pair everywhere implies
equality of whole own histories, by induction on depth. It reports the first
violation in words, and the solvers that need perfect recall refuse the game.

## Limits

2,000,000 nodes, 20,000,000 executed statements, branches of at most 2000
moves, 60 nested calls, numbers up to 2000 bits, lists up to 100,000 items.
Every limit is an error with a position, not a crash.
