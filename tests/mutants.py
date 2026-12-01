#!/usr/bin/env python3
"""Planted bugs: each edit below must make its test suite fail.

usage: mutants.py [--out DIR] [--only SUBSTRING]
"""
import argparse, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# (file, original text, planted text, suite, percent of cases)
MUTANTS = [
    ("src/core/rational.cpp", "u[j + n] += uint32_t(c);", "(void)c;", "test_normal", 10),
    ("src/core/rational.cpp", "if (q != (x + B) / (y + D)) break;", "", "test_normal", 10),
    ("src/nf/lp.cpp", "if (q < 0 || (q == 0 && basis[i] < basis[r])) r = i;", "if (q > 0 || (q == 0 && basis[i] < basis[r])) r = i;", "test_normal", 5),
    ("src/nf/equilibria.cpp", "if (cmp < 0) best = i;", "if (cmp > 0) best = i;", "test_normal", 5),
    ("src/nf/equilibria.cpp", "for (size_t k = 0; cmp == 0 && k < tb.slack_cols.size(); ++k) {", "for (size_t k = 0; false && k < tb.slack_cols.size(); ++k) {", "test_normal", 100),
    ("src/nf/equilibria.cpp", "for (int k = 1; k <= std::min(m, n); ++k) {", "for (int k = 1; k < std::min(m, n); ++k) {", "test_normal", 5),
    ("src/nf/refine.cpp", "if (p.equal ? s != 0 : s < 0) return false;", "if (p.equal ? false : s < 0) return false;", "test_normal", 100),
    ("src/nf/refine.cpp", "all = cof.sign() > 0;", "all = cof.sign() < 0;", "test_normal", 100),
    ("src/nf/general.cpp", "if (!coarse && prof[p] != from) continue;", "", "test_normal", 10),
    ("src/efg/game.cpp", "if (a == 0 || v > bv) {", "if (a == 0 || v >= bv * T(1) - T(1) / T(1000)) {", "test_extensive", 20),
    ("src/efg/seqform.cpp", "y[k] = res.dual[cl] / Rat(size_s[1][cl]);", "y[k] = res.dual[cl];", "test_extensive", 5),
    ("src/efg/seqform.cpp", "for (auto [o, r] : adj[p][k]) w[c.s[1 - p][size_t(o)]] += *r;", "for (auto [o, r] : adj[p][k]) w[c.s[1 - p][size_t(o)]] += Rat(1);", "test_extensive", 5),
    ("src/efg/cfr.cpp", "if (p != me) cf *= reach_[n * np + p];", "cf *= reach_[n * np + p];", "test_extensive", 5),
    ("src/efg/cfr.cpp", "return b == a ? bl + (r - bl) / q[size_t(a)] : bl;", "return b == a ? r / q[size_t(a)] : bl;", "test_extensive", 5),
    ("src/efg/mirror.cpp", "grad[size_t(t.parent[k])] += lo - w * std::log(tot);", "grad[size_t(t.parent[k])] += lo + w * std::log(tot);", "test_extensive", 5),
    ("src/efg/resolve.cpp", "if (i.player != resolver) opp.join(first, r);", "opp.join(first, r);", "test_extensive", 5),
    ("src/efg/sequential.cpp", "deg[c] += order[k];", "", "test_extensive", 5),
    ("src/lang/compile.cpp", "if (mask >> p & 1) s.obs[p]", "if (p == 0 || (mask >> p & 1)) s.obs[p]", "test_extensive", 5),
    ("src/lang/compile.cpp", "g_.prob[f + i] = ps[i] / total;", "g_.prob[f + i] = Rat(Int(1), Int(int(outs.size())));", "test_lang", 5),
    ("src/pi/search.cpp", "w.bound = best <= alpha ? int8_t(-1) : best >= beta ? int8_t(1) : int8_t(0);", "w.bound = 0;", "test_search", 100),
    ("src/pi/search.cpp", "bool goal = n.root_side ? *r > 0 : *r >= 0;", "bool goal = *r > 0;", "test_search", 50),
    ("src/pi/search.cpp", "} else if (--left[p] == 0) {", "} else if (--left[p] >= 0) {", "test_search", 20),
    ("src/cgt/pool.cpp", "if (le_temp(x, o)) {", "if (le_temp(x, o) && o.l.size() > 1) {", "test_cgt", 20),
    ("src/cgt/pool.cpp", "Wall w = tilt(thermograph(x).left, Rat(1));", "Wall w = tilt(thermograph(x).right, Rat(1));", "test_cgt", 20),
    ("src/cgt/rules.cpp", "if (a >= b) out.push_back(s.substr(0, a));", "if (a > b) out.push_back(s.substr(0, a));", "oracle", 0),
    ("src/cgt/rules.cpp", "for (int a = 1; a <= rest - a; ++a)", "for (int a = 1; a < rest - a; ++a)", "test_cgt", 20),
    ("src/coop/tu.cpp", "bool tight = w.status == LpResult::Optimal && w.value == g.v[s] - e;", "bool tight = true;", "test_social", 100),
    ("src/coop/match.cpp", "bool ok = rk >= 0 && (cur < 0 || rk <", "bool ok = rk >= 0 && (cur < 0 || rk >", "test_social", 5),
    ("src/coop/match.cpp", "for (auto [x, y] : second) drop_below(y, x);", "drop_below(second[0].second, second[0].first);", "test_social", 100),
    ("src/coop/auction.cpp", "Rat pay = solve(int(i), nullptr) - others;", "Rat pay = solve(-1, nullptr) - others;", "test_social", 5),
    ("src/dyn/dynamics.cpp", "reg[p][a] += u[p][a] - ev;", "reg[p][a] += u[p][a];", "test_social", 5),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=None)
    ap.add_argument("--only", default="")
    ap.add_argument("--from", dest="start", type=int, default=0, help="skip this many entries")
    a = ap.parse_args()
    work = Path(a.out or tempfile.mkdtemp(prefix="feintwork-mutants-"))
    src = work / "tree"
    shutil.rmtree(src, ignore_errors=True)
    shutil.copytree(ROOT, src, ignore=shutil.ignore_patterns("build*", "node_modules", "web", ".git"))
    out = work / "build"

    def build(target):
        return subprocess.run([sys.executable, str(ROOT / "tools/build.py"), "--root", str(src), "--out", str(out), "--opt=-O1", "--lenient", target],
                              capture_output=True, text=True)

    def suite(name, pct):
        cmd = [sys.executable, "tests/oracle.py", str(out / "feintwork")] if name == "oracle" else [str(out / name), str(pct)]
        try:
            return subprocess.run(cmd, cwd=src, capture_output=True, text=True, timeout=150).returncode
        except subprocess.TimeoutExpired:
            return "timeout"

    caught, missed = 0, []
    for file, old, new, test, pct in MUTANTS[a.start:]:
        if a.only not in file + old:
            continue
        p = src / file
        text = p.read_text()
        if text.count(old) != 1:
            sys.exit(f"{file}: expected exactly one occurrence of: {old}")
        p.write_text(text.replace(old, new))
        target = "feintwork" if test == "oracle" else test
        r = build(target)
        if r.returncode:
            sys.exit(f"planted bug does not compile: {file}\n{r.stderr}")
        rc = suite(test, pct)
        p.write_text(text)
        good = rc != 0
        caught += good
        if not good:
            missed.append(f"{file}: {new}")
        print(f"{'caught' if good else 'MISSED'} ({test}, exit {rc}) {file}: {old[:60]}", flush=True)
    print(f"{caught} of {caught + len(missed)} planted bugs caught")
    if a.out is None:
        shutil.rmtree(work, ignore_errors=True)
    sys.exit(1 if missed else 0)


main()
