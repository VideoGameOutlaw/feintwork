#!/usr/bin/env python3
"""Incremental build without make or cmake.

usage: build.py [--out DIR] [--cxx CXX] [--san] [--define MACRO] [target ...]
Targets: feintwork, every tests/test_*.cpp by stem, bench. Default: all.
"""
import argparse, concurrent.futures as cf, os, shlex, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MODULES = ["core", "lang", "efg", "nf", "pi", "cgt", "coop", "dyn", "cli"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(ROOT / "build"))
    ap.add_argument("--cxx", default=os.environ.get("CXX", "clang++" if sys.platform == "darwin" else "g++"))
    ap.add_argument("--san", action="store_true")
    ap.add_argument("--opt", default="-O2")
    ap.add_argument("--define", action="append", default=[])
    ap.add_argument("--lenient", action="store_true", help="warnings are not errors")
    ap.add_argument("--root", default=str(ROOT))
    ap.add_argument("targets", nargs="*")
    a = ap.parse_args()
    root, out = Path(a.root), Path(a.out)
    flags = ["-std=c++20", a.opt, "-ffp-contract=off", "-Wall", "-Wextra", "-Wpedantic", "-Wshadow", f"-I{root}/src"]
    flags += [] if a.lenient else ["-Werror"]
    flags += [f"-D{d}" for d in a.define]
    ld = shlex.split(os.environ.get("LDFLAGS", "-Wl,-adhoc_codesign" if sys.platform == "darwin" else ""))
    if a.san:
        s = ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
        flags += s
        ld += s
    lib = [p for m in MODULES for p in sorted((root / "src" / m).glob("*.cpp")) if p.name != "main.cpp"]
    programs = {"feintwork": root / "src/cli/main.cpp"}
    for p in sorted((root / "tests").glob("test_*.cpp")):
        programs[p.stem] = p
    programs["bench"] = root / "bench/bench.cpp"
    programs = {k: v for k, v in programs.items() if v.exists()}
    want = a.targets or list(programs)
    for w in want:
        if w not in programs:
            sys.exit(f"unknown target {w}; have {', '.join(programs)}")

    def obj(src):
        return out / "obj" / src.relative_to(root).with_suffix(".o")

    def stale(o):
        d = o.with_suffix(".d")
        if not o.exists() or not d.exists():
            return True
        t = o.stat().st_mtime
        deps = d.read_text().split(":", 1)[1].replace("\\\n", " ").split()
        return any(not os.path.exists(x) or os.path.getmtime(x) > t for x in deps)

    def compile_one(src):
        o = obj(src)
        if not stale(o):
            return True, ""
        o.parent.mkdir(parents=True, exist_ok=True)
        r = subprocess.run([a.cxx, *flags, "-MMD", "-c", str(src), "-o", str(o)], capture_output=True, text=True)
        return r.returncode == 0, r.stderr

    ok = True
    srcs = lib + [programs[w] for w in want]
    with cf.ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as ex:
        for good, err in ex.map(compile_one, srcs):
            if err:
                print(err, file=sys.stderr)
            ok = ok and good
    if not ok:
        sys.exit(1)
    libobjs = [obj(s) for s in lib]
    newest = max((o.stat().st_mtime for o in libobjs), default=0)
    for w in want:
        exe = out / w
        o = obj(programs[w])
        if not exe.exists() or exe.stat().st_mtime < max(newest, o.stat().st_mtime):
            r = subprocess.run([a.cxx, str(o), *map(str, libobjs), *ld, "-o", str(exe)])
            if r.returncode:
                sys.exit(1)
    print("built", " ".join(want))


main()
