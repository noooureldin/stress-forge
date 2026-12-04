"""Command line interface and the main stress loop."""
from __future__ import annotations

import argparse
import json
import os
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path

from . import __version__
from .checker import Checker
from .runner import CompileError, Program
from .shrink import shrink

C = {"r": "\033[31m", "g": "\033[32m", "y": "\033[33m", "d": "\033[2m", "0": "\033[0m"}


def color(s: str, k: str) -> str:
    return f"{C[k]}{s}{C['0']}" if sys.stdout.isatty() else s


@dataclass
class Case:
    seed: int
    verdict: str  # OK | WA | RE | TLE | MLE | GENFAIL | BRUTEFAIL
    inp: str = ""
    got: str = ""
    want: str = ""
    detail: str = ""
    sol_time: float = 0.0
    input_name: str = ""


class Tester:
    def __init__(self, sol: Program, brute: Program, gen: Program | None,
                 checker: Checker, tl: float, ml: int,
                 validator: Program | None = None):
        self.sol, self.brute, self.gen, self.checker = sol, brute, gen, checker
        self.tl, self.ml, self.validator = tl, ml, validator

    def judge(self, inp: str, seed: int = -1, input_name: str = "") -> Case:
        """Run sol and brute on `inp` and return the verdict."""
        if self.validator and self.validator.run(inp, tl=10).status != "OK":
            return Case(seed, "INVALID", inp, detail="rejected by validator",
                        input_name=input_name)
        want = self.brute.run(inp, tl=self.tl * 10, ml_mb=self.ml)
        if want.status != "OK":
            return Case(seed, "BRUTEFAIL", inp,
                        detail=f"brute {want.status}: {want.err[:200]}",
                        input_name=input_name)
        got = self.sol.run(inp, tl=self.tl, ml_mb=self.ml)
        if got.status != "OK":
            return Case(seed, got.status, inp, got.out, want.out, got.err[:200],
                        got.time, input_name)
        if not self.checker.ok(inp, got.out, want.out):
            return Case(seed, "WA", inp, got.out, want.out, sol_time=got.time,
                        input_name=input_name)
        return Case(seed, "OK", sol_time=got.time, input_name=input_name)

    def one(self, seed: int) -> Case:
        if self.gen is None:
            raise RuntimeError("a generator is required to run generated tests")
        g = self.gen.run(args=[str(seed)], tl=10)
        if g.status != "OK":
            return Case(seed, "GENFAIL", detail=f"generator {g.status}: {g.err[:200]}")
        return self.judge(g.out, seed)


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        prog="stressforge",
        description="Stress-test a solution against a brute force and shrink the counterexample.")
    p.add_argument("sol", help="solution under test (.cpp / .py / binary)")
    p.add_argument("brute", help="trusted slow solution")
    p.add_argument("gen", nargs="?",
                   help="optional generator; receives the seed as argv[1], prints a test")
    p.add_argument("-n", "--tests", type=int, default=None,
                   help="number of generated tests (default: 1000 with GEN, 0 without)")
    p.add_argument("--regression-dir",
                   help="run sorted *.in files in this directory before generated tests")
    p.add_argument("--seed", type=int, default=1, help="first seed (default 1)")
    p.add_argument("--tl", type=float, default=2.0, help="time limit for sol, seconds")
    p.add_argument("--ml", type=int, default=256, help="memory limit for sol, MB (0 = off)")
    p.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 1)
    p.add_argument("--checker", help="custom checker: chk <input> <sol_out> <brute_out>")
    p.add_argument("--validator", help="input validator (stdin, exit 0 = valid); keeps "
                   "the shrinker from drifting into illegal inputs")
    p.add_argument("--eps", type=float, default=0.0, help="float tolerance for default checker")
    p.add_argument("--std", default="c++17")
    p.add_argument("--flags", default="-O2")
    p.add_argument("--no-shrink", action="store_true")
    p.add_argument("--max-shrink-tests", type=int, default=2000)
    p.add_argument("-o", "--out", default="stress_out", help="output directory")
    p.add_argument("-V", "--version", action="version", version=__version__)
    return p


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    a = parser.parse_args(argv)
    tests = (1000 if a.gen else 0) if a.tests is None else a.tests
    if tests < 0:
        parser.error("--tests must be non-negative")
    if a.gen is None and tests:
        parser.error("GEN is required when --tests is greater than 0")

    regression_files: list[Path] = []
    if a.regression_dir:
        regression_dir = Path(a.regression_dir)
        if not regression_dir.is_dir():
            parser.error(f"regression directory does not exist: {regression_dir}")
        regression_files = sorted(
            (path for path in regression_dir.glob("*.in") if path.is_file()),
            key=lambda path: (path.name.casefold(), path.name))
        if not regression_files:
            parser.error(f"no .in files found in regression directory: {regression_dir}")
    if a.gen is None and not regression_files:
        parser.error("provide GEN or --regression-dir with at least one .in file")

    out = Path(a.out)
    build = out / ".build"
    try:
        sol = Program.prepare(a.sol, build, a.std, a.flags)
        brute = Program.prepare(a.brute, build, a.std, a.flags)
        gen = Program.prepare(a.gen, build, a.std, a.flags) if a.gen else None
        chk = Checker(Program.prepare(a.checker, build, a.std, a.flags) if a.checker else None, a.eps)
        val = Program.prepare(a.validator, build, a.std, a.flags) if a.validator else None
    except (CompileError, FileNotFoundError) as e:
        print(color(f"setup error: {e}", "r"), file=sys.stderr)
        return 2

    t = Tester(sol, brute, gen, chk, a.tl, a.ml, val)
    start = time.perf_counter()
    done, worst = 0, 0.0
    failure: Case | None = None
    batch = max(a.jobs * 4, 1)
    total = len(regression_files) + tests

    with ThreadPoolExecutor(a.jobs) as pool:
        for path in regression_files:
            try:
                inp = path.read_text()
            except (OSError, UnicodeError) as e:
                print(color(f"input error: {path}: {e}", "r"), file=sys.stderr)
                return 2
            case = t.judge(inp, input_name=path.name)
            done += 1
            worst = max(worst, case.sol_time)
            if case.verdict != "OK":
                failure = case
                break

        for lo in range(a.seed, a.seed + tests, batch):
            if failure:
                break
            seeds = range(lo, min(lo + batch, a.seed + tests))
            for case in pool.map(t.one, seeds):  # ordered => deterministic first failure
                done += 1
                worst = max(worst, case.sol_time)
                if case.verdict != "OK":
                    failure = case
                    break
            if sys.stdout.isatty():
                print(color(f"\r  {done}/{total} passed", "d"), end="", flush=True)
            if failure:
                break
    elapsed = time.perf_counter() - start
    if sys.stdout.isatty():
        print()

    if failure is None:
        print(color(f"PASS: {done} tests passed", "g") +
              f"  ({elapsed:.1f}s, slowest solution run {worst * 1000:.0f} ms)")
        return 0

    f = failure
    location = f"in {f.input_name}" if f.input_name else f"on seed {f.seed}"
    print(color(f"FAIL: {f.verdict} {location}", "r") + (f"  {f.detail}" if f.detail else ""))
    if f.verdict in ("GENFAIL", "BRUTEFAIL", "INVALID"):
        return 3

    small, evals = f.inp, 0
    if not a.no_shrink:
        small, evals = shrink(
            f.inp, lambda s: t.judge(s).verdict == f.verdict, a.max_shrink_tests)
        print(color(f"  shrunk {len(f.inp)} -> {len(small)} chars in {evals} evaluations", "y"))

    final = t.judge(small)
    out.mkdir(parents=True, exist_ok=True)
    (out / "fail.in").write_text(f.inp)
    (out / "min.in").write_text(small)
    (out / "min.got").write_text(final.got)
    (out / "min.expected").write_text(final.want)
    (out / "report.json").write_text(json.dumps({
        "verdict": f.verdict, "seed": f.seed if not f.input_name else None,
        "input_file": f.input_name or None, "tests_run": done,
        "original_size": len(f.inp), "minimal_size": len(small),
        "shrink_evaluations": evals, "elapsed_s": round(elapsed, 3)}, indent=2))

    print(f"\n{color('minimal input', 'y')}:\n{small.rstrip()}")
    if final.verdict == "WA":
        print(f"{color('expected', 'g')}: {final.want.strip()[:200]}")
        print(f"{color('got', 'r')}:      {final.got.strip()[:200]}")
    print(color(f"\nartifacts in {out}/", "d"))
    return 1
