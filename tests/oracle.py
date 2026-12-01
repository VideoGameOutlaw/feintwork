#!/usr/bin/env python3
"""Black-box checks of the command line against an independent implementation.

usage: oracle.py PATH_TO_FEINTWORK [seed]

Nothing here is shared with the C++ code: games are written again from their
rules, and every quantity is recomputed with the standard library only.
"""
import itertools, json, random, subprocess, sys, tempfile
from fractions import Fraction as F
from functools import lru_cache
from pathlib import Path

BIN = str(Path(sys.argv[1]).resolve())
SEED = int(sys.argv[2]) if len(sys.argv) > 2 else 1
ROOT = Path(__file__).resolve().parent.parent
rng = random.Random(SEED)
checks = 0


def ok(cond, what):
    global checks
    checks += 1
    if not cond:
        sys.exit(f"oracle FAILED: {what}")


def run(*args, stdin=None, code=0):
    r = subprocess.run([BIN, *map(str, args)], input=stdin, capture_output=True, text=True, cwd=ROOT, timeout=120)
    ok(r.returncode == code, f"{args} exited {r.returncode}: {r.stderr}")
    return r.stdout if code == 0 else r.stderr


def call(*args, data=None):
    return json.loads(run(*args, stdin=None if data is None else json.dumps(data)))


# --- games rewritten from their rules -------------------------------------
# A game is a function state -> ("end", payoff0) | ("chance", [(p, s)]) |
# ("move", player, view, [(action, s)]); views must match the CLI's labels.
def kuhn(s):
    n = 3
    if s == ():
        return "chance", [(F(1, n), (a,)) for a in range(1, n + 1)]
    if len(s) == 1:
        rest = [b for b in range(1, n + 1) if b != s[0]]
        return "chance", [(F(1, len(rest)), (s[0], b)) for b in rest]
    a, b, h = s[0], s[1], s[2:]
    win = 1 if a > b else -1
    if h == ():
        return "move", 0, f"{a}", [(x, s + (x,)) for x in ("check", "raise")]
    if h == ("check",):
        return "move", 1, f"{b} Ana:check", [(x, s + (x,)) for x in ("check", "raise")]
    if h == ("raise",):
        return "move", 1, f"{b} Ana:raise", [(x, s + (x,)) for x in ("fold", "call")]
    if h == ("check", "raise"):
        return "move", 0, f"{a} =check Bo:raise", [(x, s + (x,)) for x in ("fold", "call")]
    return "end", {"check,check": win, "raise,fold": 1, "raise,call": 2 * win, "check,raise,fold": -1, "check,raise,call": 2 * win}[",".join(h)]


def fleuret(s):
    n = 4
    if s == ():
        return "chance", [(F(1, n), (a,)) for a in range(1, n + 1)]
    if len(s) == 1:
        return "chance", [(F(1, n - 1), (s[0], d)) for d in range(1, n + 1) if d != s[0]]
    a, d, h = s[0], s[1], s[2:]
    strong = {(1, n): 1, (n, 1): -1}.get((a, d), 1 if a > d else -1)
    opts = {(): (0, f"{a}", ("wait", "feint", "lunge")), ("wait",): (1, f"{d} Attack:wait", ("wait", "press")),
            ("feint",): (1, f"{d} Attack:feint", ("retire", "parry", "counter")), ("lunge",): (1, f"{d} Attack:lunge", ("retire", "parry")),
            ("wait", "press"): (0, f"{a} =wait Defence:press", ("retire", "parry")),
            ("feint", "counter"): (0, f"{a} =feint Defence:counter", ("retire", "hold"))}
    if h in opts:
        p, view, acts = opts[h]
        return "move", p, view, [(x, s + (x,)) for x in acts]
    pay = {("wait", "wait"): strong, ("wait", "press", "retire"): -1, ("wait", "press", "parry"): 2 * strong, ("feint", "retire"): 1,
           ("feint", "parry"): 2 * strong, ("feint", "counter", "retire"): -2, ("feint", "counter", "hold"): 4 * strong,
           ("lunge", "retire"): 1, ("lunge", "parry"): 3 * strong}
    return "end", pay[h]


def dice(s):
    f = 3
    if s == ():
        return "chance", [(F(1, f), (a,)) for a in range(1, f + 1)]
    if len(s) == 1:
        return "chance", [(F(1, f), (s[0], b)) for b in range(1, f + 1)]
    a, b, h = s[0], s[1], s[2:]
    turn = len(h) % 2
    if h and h[-1] == "liar":
        bid, caller = h[-2], (len(h) - 1) % 2
        count, face = (bid - 1) // f + 1, (bid - 1) % f + 1
        have = sum(x == face or x == f for x in (a, b))
        winner = 1 - caller if have >= count else caller
        return "end", 1 if winner == 0 else -1
    last = h[-1] if h else 0
    acts = list(range(last + 1, 2 * f + 1)) + (["liar"] if h else [])
    names = ("Ana", "Bo")
    view = " ".join([str((a, b)[turn])] + [f"={x}" if k % 2 == turn else f"{names[k % 2]}:{x}" for k, x in enumerate(h)])
    return "move", turn, view, [(str(x), s + (x,)) for x in acts]


def best_response(game, strat, me):
    """Value of the best reply of `me`, by recursion over information sets."""
    names = strat["names"]
    groups = {}

    def walk(s, w):
        t = game(s)
        if t[0] == "move" and t[1] == me:
            groups.setdefault(t[2], []).append((s, w))
        if t[0] == "chance":
            for p, c in t[1]:
                walk(c, w * p)
        elif t[0] == "move":
            row = strat["p"][names[t[1]]][t[2]]
            for act, c in t[3]:
                walk(c, w if t[1] == me else w * row[act])

    walk((), F(1))
    pick = {}

    def value(s, w):
        t = game(s)
        if t[0] == "end":
            return w * (t[1] if me == 0 else -t[1])
        if t[0] == "chance":
            return sum((value(c, w * p) for p, c in t[1]), F(0))
        if t[1] != me:
            row = strat["p"][names[t[1]]][t[2]]
            return sum((value(c, w * row[a]) for a, c in t[3]), F(0))
        if t[2] not in pick:
            acts = [a for a, _ in t[3]]
            pick[t[2]] = max(acts, key=lambda a: sum((value(dict(game(x)[3])[a], wx) for x, wx in groups[t[2]]), F(0)))
        return value(dict(t[3])[pick[t[2]]], w)

    return value((), F(1))


def exactify(p):
    out = {}
    for who, sets in p.items():
        out[who] = {}
        for k, row in sets.items():
            r = {a: F(v).limit_denominator(10**6) for a, v in row.items()}
            t = sum(r.values())
            out[who][k] = {a: v / t for a, v in r.items()}
    return out


def games():
    for path, game, names in (("kuhn", kuhn, ("Ana", "Bo")), ("fleuret", fleuret, ("Attack", "Defence")), ("liars_dice", dice, ("Ana", "Bo"))):
        for method, tol in (("lp", F(1, 10**9)), ("reduced", F(1, 10**9)), ("cfr+", F(1, 50)), ("mirror", F(1, 10))):
            r = call("solve", f"games/{path}.fw", "--method", method, "--iters", 400)
            strat = {"names": names, "p": exactify(r["strategy"])}
            v0, v1 = best_response(game, strat, 0), best_response(game, strat, 1)
            ok(abs(v0 + v1) <= tol, f"{path} {method}: best replies sum to {float(v0 + v1)}")
            ok(abs(float(v0 + v1) - r["nash_conv"]) < 1e-5, f"{path} {method}: NashConv disagrees: {float(v0 + v1)} {r['nash_conv']}")
            if method == "lp":
                val = F(r["exact_value"])
                ok(abs(v0 - val) < F(1, 10**6), f"{path}: value {float(v0)} is not {val}")
        # A random profile, so that exploit is checked away from equilibrium.
        for who in r["strategy"].values():
            for row in who.values():
                w = [rng.randint(0, 4) for _ in row]
                w[rng.randrange(len(w))] += 1
                for a, x in zip(list(row), w):
                    row[a] = f"{x}/{sum(w)}"
        with tempfile.NamedTemporaryFile("w", suffix=".json") as f:
            json.dump(r["strategy"], f)
            f.flush()
            e = call("exploit", f"games/{path}.fw", "--strategy", f.name)
        strat = {"names": names, "p": {w: {k: {a: F(x) for a, x in row.items()} for k, row in d.items()} for w, d in r["strategy"].items()}}
        for me in (0, 1):
            ok(abs(float(best_response(game, strat, me)) - e["players"][me]["best_response_value"]) < 1e-9, f"{path}: exploit, player {me}")


def solve_linear(a, b):
    n = len(b)
    m = [row[:] + [x] for row, x in zip(a, b)]
    for k in range(n):
        p = next((i for i in range(k, n) if m[i][k]), None)
        if p is None:
            return None
        m[k], m[p] = m[p], m[k]
        m[k] = [x / m[k][k] for x in m[k]]
        for i in range(n):
            if i != k and m[i][k]:
                m[i] = [x - m[i][k] * y for x, y in zip(m[i], m[k])]
    return [row[n] for row in m]


def matrices(count):
    for _ in range(count):
        m, n, lim = rng.randint(1, 4), rng.randint(1, 4), rng.choice((3, 60))
        a = [[rng.randint(-lim, lim) for _ in range(n)] for _ in range(m)]
        b = [[rng.randint(-lim, lim) for _ in range(n)] for _ in range(m)]
        r = call("analyse", matrix_file(a, b))
        eqs = [(tuple(map(F, e["row"])), tuple(map(F, e["column"]))) for e in r["equilibria"]]
        for x, y in eqs:
            ay = [sum(a[i][j] * y[j] for j in range(n)) for i in range(m)]
            bx = [sum(b[i][j] * x[i] for i in range(m)) for j in range(n)]
            ok(sum(x) == 1 == sum(y) and min(x) >= 0 and min(y) >= 0, "not a distribution")
            ok(all(ay[i] == max(ay) for i in range(m) if x[i]) and all(bx[j] == max(bx) for j in range(n) if y[j]), "not an equilibrium")
        if r["degenerate"]:
            continue
        found = set()
        for k in range(1, min(m, n) + 1):
            for rs in itertools.combinations(range(m), k):
                for cs in itertools.combinations(range(n), k):
                    def mix(pay, eq, over):
                        s = solve_linear([[F(pay(i, j)) for j in over] + [F(-1)] for i in eq] + [[F(1)] * k + [F(0)]], [F(0)] * k + [F(1)])
                        return None if s is None or min(s[:k]) <= 0 else dict(zip(over, s[:k]))
                    y, x = mix(lambda i, j: a[i][j], rs, cs), mix(lambda j, i: b[i][j], cs, rs)
                    if x is None or y is None:
                        continue
                    ay = [sum(a[i][j] * v for j, v in y.items()) for i in range(m)]
                    bx = [sum(b[i][j] * v for i, v in x.items()) for j in range(n)]
                    if all(ay[i] == max(ay) for i in rs) and all(bx[j] == max(bx) for j in cs):
                        found.add((tuple(x.get(i, F(0)) for i in range(m)), tuple(y.get(j, F(0)) for j in range(n))))
        ok(found == set(eqs), f"equilibrium sets differ for {a} {b}")


_tmp = tempfile.TemporaryDirectory()


def matrix_file(a, b):
    p = Path(_tmp.name) / "m.json"
    p.write_text(json.dumps({"a": a, "b": b}))
    return p


# --- combinatorial games ----------------------------------------------------
def quickset(s, left):
    for i, c in enumerate(s):
        if c == "N" or c == ("L" if left else "R"):
            if i >= len(s) - i - 1:
                yield s[:i]
            if len(s) - i - 1 >= i:
                yield s[i + 1:]


@lru_cache(None)
def wins(parts, moves, left):
    """Does the player to move win strands `parts` plus `moves` free Left moves?"""
    for i, s in enumerate(parts):
        for t in quickset(s, left):
            if not wins(tuple(sorted(parts[:i] + (t,) + parts[i + 1:])), moves, not left):
                return True
    if left and moves > 0 and not wins(parts, moves - 1, False):
        return True
    return not left and moves < 0 and not wins(parts, moves + 1, True)


def cgt(count):
    for _ in range(count):
        parts = ["".join(rng.choice("LRN") for _ in range(rng.randint(1, 5))) for _ in range(rng.randint(1, 3))]
        r = call("cgt", "--rules", "quickset", *parts)
        key = tuple(sorted(parts))

        def outcome(k):
            l, rr = wins(key, k, True), wins(key, k, False)
            return "fuzzy" if l and rr else "left" if l else "right" if rr else "zero"

        ok(outcome(0) == r["sum"]["outcome"], f"outcome of {parts}")
        # Comparison with every integer pins down the stops.
        for k in range(-4, 5):
            t = call("cgt", f"({r['sum']['value']}) + ({k})" if k >= 0 else f"({r['sum']['value']}) - {-k}")
            ok(t["outcome"] == outcome(k), f"{parts} plus {k}: {t['outcome']} {outcome(k)}")


def octal():
    g = [0]
    for h in range(1, 200):
        g.append(next(v for v in range(400) if v not in {g[a] ^ g[h - t - a] for t in (1, 2) for a in range(max(0, h - t + 1))}))
    r = call("cgt", "--octal", "0.77", "--n", 199)
    ok(r["grundy"] == g and r["period"] == 12, "Kayles")


# --- social -----------------------------------------------------------------
def social(count):
    for _ in range(count):
        n = rng.randint(1, 5)
        a = [rng.sample(range(n), n) for _ in range(n)]
        b = [rng.sample(range(n), n) for _ in range(n)]
        r = call("match", "-", data={"proposers": a, "receivers": b})
        stable = [m for m in itertools.permutations(range(n)) if not any(
            a[i].index(j) < a[i].index(m[i]) and b[j].index(i) < b[j].index(m.index(j)) for i in range(n) for j in range(n))]
        best = tuple(min((m[i] for m in stable), key=a[i].index) for i in range(n))
        worst = tuple(max((m[i] for m in stable), key=a[i].index) for i in range(n))
        ok(tuple(r["proposer_optimal"]) == best and tuple(r["receiver_optimal"]) == worst, "stable matching lattice ends")
        k = rng.randint(1, 4)
        v = [0] + [rng.randint(0, 9) for _ in range((1 << k) - 1)]
        c = call("coop", "-", data={"players": k, "values": v})
        sh = [F(0)] * k
        perms = list(itertools.permutations(range(k)))
        for p in perms:
            s = 0
            for i in p:
                sh[i] += F(v[s | 1 << i] - v[s], len(perms))
                s |= 1 << i
        ok([F(x) for x in c["shapley"]] == sh, "Shapley value")
        ok(sum(map(F, c["nucleolus"])) == v[-1] and c["kohlberg"], "nucleolus")
        items, bidders = rng.randint(1, 2), rng.randint(2, 3)
        vals = [[0] + [rng.randint(0, 9) for _ in range((1 << items) - 1)] for _ in range(bidders)]

        def welfare(active):
            return max(sum(vals[i][sum(1 << t for t in range(items) if own[t] == i)] for i in active)
                       for own in itertools.product(list(active) + [-1], repeat=items))

        g = call("auction", "-", data={"items": items, "values": vals})
        ok(F(g["welfare"]) == welfare(range(bidders)), "VCG welfare")
        for i in range(bidders):
            mine = vals[i][sum(1 << t for t in range(items) if g["owner"][t] == i)]
            ok(F(g["payments"][i]) == welfare([j for j in range(bidders) if j != i]) - (welfare(range(bidders)) - mine), "VCG payment")


def errors():
    ok("missing a game file" in run("solve", code=2), "missing file")
    ok("unknown option" in run("solve", "games/kuhn.fw", "--nope", "1", code=2), "unknown option")
    ok("cannot open" in run("solve", "nothing.fw", code=1), "missing game")
    ok("perfect recall required" in run("solve", "games/absent_driver.fw", "--method", "fp", code=1), "recall")
    bad = Path(_tmp.name) / "bad.fw"
    bad.write_text('game "X" for A, B;\nlet x = choose A from [:l, :r];\nend 1, y;\n')
    e = run("solve", bad, code=1)
    ok("bad.fw:3:8: error: 'y' is not declared" in e and "^" in e, e)
    bad.write_text('game "X" for A, B;\nlet c = draw from [1, 2];\nlet x = choose A from (if c == 1 then [:l] else [:l, :r]);\nend 1, -1;\n')
    e = run("solve", bad, code=1)
    ok("cannot tell this decision" in e and "{l, r} here, {l} there" in e, e)
    ok("rectangular" in run("analyse", matrix_file([[1, 2], [3]], [[1], [2]]), code=1), "ragged matrix")
    ok("json:1:" in run("match", "-", stdin="{oops", code=1), "bad json")


games()
matrices(120)
cgt(12)
octal()
social(25)
errors()
print(f"oracle: {checks} checks passed (seed {SEED})")
