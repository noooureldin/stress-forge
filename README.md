# stressforge

A stress tester for competitive programming. It generates random tests, compares your
solution against a brute force, and when it finds a mismatch it **automatically shrinks
the failing input to a minimal counterexample**.

```
$ stressforge examples/sol_buggy.cpp examples/brute.cpp examples/gen.cpp --validator examples/validator.py
FAIL: WA on seed 10
  shrunk 9 -> 5 chars in 14 evaluations

minimal input:
1
-1
expected: -1
got:      0
```

The random failure (`n=2`, seed 10) is reduced to the one-element case that exposes the
bug: Kadane's algorithm with `best = 0` on an all-negative array.

## Features

- Compiles C++ (content-hashed cache, so unchanged files are never rebuilt); also accepts `.py` scripts and prebuilt binaries
- Time limit (`--tl`) and memory limit (`--ml`, via `RLIMIT_AS`) with distinct `TLE` / `MLE` / `RE` / `WA` verdicts
- Parallel execution (`-j`) with deterministic results: the reported failure is always the lowest failing seed
- Regression suites from existing `.in` files, run before generated tests
- Custom checkers for problems with several valid answers, and float tolerance (`--eps`)
- Input validator support so shrinking never drifts into illegal inputs
- Zero runtime dependencies

## Install and use

Install from the project directory:

```bash
pip install -e .
```

Then run the tester with three programs: the solution to check, a trusted brute-force
reference, and a generator. On Windows, run from the project directory with:

```cmd
py -m stressforge examples\sol_buggy.cpp examples\brute.cpp examples\gen.cpp --validator examples\validator.py
```

The demo command above is expected to find a bug. To see the passing example, use
`examples\sol_ok.cpp` in place of `examples\sol_buggy.cpp`.

For your own problem, edit or provide your own files and run:

```text
py -m stressforge PATH_TO_YOUR_SOLUTION PATH_TO_YOUR_BRUTE PATH_TO_YOUR_GENERATOR
```

The example files are for maximum subarray sum; they are not universal implementations.
Adapt the generator and brute-force solution to the same input format and constraints as
your problem. Add `--validator PATH_TO_VALIDATOR` when you have an input validator.

To rerun saved inputs as a regression suite, put `.in` files in a directory and run
without a generator:

```cmd
py -m stressforge path\to\solution.cpp path\to\brute.cpp --regression-dir tests\regression
```

To run those fixed inputs before new random tests, include the generator:

```cmd
py -m stressforge path\to\solution.cpp path\to\brute.cpp path\to\gen.cpp --regression-dir tests\regression -n 1000
```

Stressforge checks top-level `.in` files in alphabetical order before generated tests. To
keep a discovered bug from returning, copy `stress_out\min.in` into the regression
directory. A failure from a saved input names that file in the console and `report.json`.

On Linux or macOS, the equivalent command after installation is:

```bash
stressforge SOL BRUTE [GEN] [--regression-dir DIR] [-n 1000] [--seed 1] [--tl 2] [--ml 256] [-j 8]
                          [--checker chk.cpp] [--validator val.py] [--eps 1e-6]
```

| File | Contract |
|------|----------|
| `SOL` | candidate solution; reads one test from stdin |
| `GEN` | takes the seed as `argv[1]`, prints one test to stdout |
| `BRUTE` | trusted slow solution; reads the same input from stdin |
| `--regression-dir` | directory of saved `.in` files; GEN may be omitted for regression-only runs |
| `--checker` | `chk <input> <sol_out> <brute_out>`, exit 0 = accepted |
| `--validator` | reads the test on stdin, exit 0 = legal input |

Artifacts go to `stress_out/`: `fail.in` (original), `min.in` (shrunk), `min.got`,
`min.expected`, `report.json`. Exit codes: `0` all passed, `1` counterexample found,
`2` setup/compile error, `3` generator/brute/validator problem.

## How shrinking works

The shrinker is a black box over the predicate "does this input still produce the same
verdict?". It runs three phases, each repeated until nothing changes:

1. **ddmin on lines.** Zeller's delta debugging algorithm removes the largest chunks that keep the failure.
2. **ddmin on tokens.** The same idea per token, preserving line structure.
3. **Structure-aware reduction.** Plain deletion cannot shrink length-prefixed input (`n` followed by `n` numbers) because removing an element breaks the format. When an integer `v` equals the size of a later group, the shrinker decrements `v` and deletes an element in one step. Integers are then driven toward 0 (`0`, `1`, `v/2`, `v±1`).

Candidates are memoised, and `--max-shrink-tests` bounds the total work. The smallest
candidate that was *actually verified to fail* is always returned.

**Why a validator matters.** In an early version the shrinker reduced the example to
`n = 0`, which is illegal input where the brute force prints `LLONG_MIN`, so it counted as a
"failure". Passing `--validator` rejects such candidates. If you skip it, make sure your
brute force is well-defined on degenerate inputs.

## Design decisions and limits

- **Threads, not processes.** The work is dominated by subprocess waits, so a thread pool is enough and keeps the code simple.
- **Throughput** is bounded by process spawn cost: roughly 80 tests/s on a 4-core sandbox. Fine for the small random tests stress testing is meant for, but not for heavy per-test workloads.
- **Memory limits** use `RLIMIT_AS`, so they are POSIX-only (Linux/macOS) and measure address space rather than resident memory. Time limits are wall-clock.
- **Shrinking is format-agnostic** and handles whitespace-separated integer formats. Strings, graphs given as edge lists, and similar can still be minimised via line/token deletion, but there is no special handling beyond the count-prefix heuristic.

## Tests

```bash
pip install -e ".[dev]" && pytest -q
```

Unit tests cover ddmin, the shrinker (including length-prefixed input and the budget
cap), and the float-tolerant comparison. An end-to-end test checks that the buggy example
shrinks to exactly `1 / -1` and the correct one passes.

## License

MIT
