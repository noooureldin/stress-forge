# Stressforge

Stressforge is a C++ stress tester for competitive programming. It generates test
inputs, compares a candidate solution with a trusted brute-force solution, and shrinks
failing inputs to small counterexamples.

```text
FAIL: WA on seed 10
  shrunk 11 -> 5 chars in 14 evaluations

minimal input:
1
-1
expected: -1
got:      0
```

The demo failure is caused by the candidate's Kadane implementation starting with
`best = 0`, which is incorrect when every array value is negative.

## Build

You need a C++17 compiler. The recommended build uses CMake:

```cmd
cmake -S . -B build
cmake --build build --config Release
```

On Windows with MinGW, the executable is usually `build\stressforge.exe`. With a
multi-configuration generator, it may be `build\Release\stressforge.exe`.

If CMake is not installed, compile directly with MinGW g++ from the project directory:

```cmd
mkdir build
g++ -std=c++17 -O2 -Wall -Wextra -pedantic -pthread -Iinclude src\main.cpp src\process.cpp src\runner.cpp src\checker.cpp src\shrink.cpp src\paths.cpp -o build\stressforge.exe
```

On Linux or macOS, use the same source list with `/` path separators and an output path
such as `build/stressforge`.

## Run the demo

From the project directory in Windows Command Prompt:

```cmd
build\stressforge.exe examples\sol_buggy.cpp examples\brute.cpp examples\gen.cpp --validator examples\validator.cpp
```

This command is expected to find a bug. To confirm the correct solution passes, replace
`sol_buggy.cpp` with `sol_ok.cpp`. Stressforge is implemented in C++ and accepts C++
source files or executable programs for the solution, brute force, generator, checker,
and validator. C++ source files are compiled with g++.

For your own problem, supply three programs:

```text
stressforge SOLUTION BRUTE_FORCE GENERATOR
```

The candidate and brute force must read the same test format from standard input. The
generator receives its seed as `argv[1]` and writes one input to standard output. Adapt
the example generator and brute force to your problem's format and constraints; the
included maximum-subarray examples are not universal implementations.

## Project layout

- `src/main.cpp` reads the command-line options and coordinates each test run.
- `src/runner.cpp` compiles C++ files and prepares programs to run.
- `src/process.cpp` starts programs, passes input, and enforces time limits.
- `src/checker.cpp` compares outputs or runs a custom checker.
- `src/shrink.cpp` reduces a failing input while checking that it still fails.
- `include/stressforge/` contains the shared declarations used by these source files.
- `examples/` contains small C++ solutions, a generator, and a validator to learn from.

## Options

```text
stressforge [options] SOL BRUTE [GEN]
  -n, --tests N          number of generated tests (default 1000 with GEN)
      --regression-dir D run sorted *.in files before generated tests
      --seed N            first generator seed (default 1)
      --tl SECONDS        solution time limit (default 2)
      --ml MB             memory limit (default 256; POSIX only, 0 disables)
  -j, --jobs N            parallel generated tests
      --checker FILE      custom checker: checker input got expected
      --validator FILE    reject invalid inputs during testing and shrinking
      --eps VALUE         relative floating-point tolerance
      --std STANDARD      C++ standard (default c++17)
      --flags FLAGS       compiler flags (default -O2)
      --no-shrink         keep the original failing input
      --max-shrink-tests N maximum shrink evaluations (default 2000)
  -o, --out DIR           output directory (default stress_out)
  -V, --version           show version
```

A custom checker receives the input, candidate output, and brute-force output as three
file paths; exit code 0 means the answer is accepted. A validator reads the test input
from standard input; exit code 0 means it is legal. Validators prevent shrinking from
changing a failing input into an invalid test.

Regression input files are run before any generated tests. Run a regression suite only:

```cmd
build\stressforge.exe path\to\solution.cpp path\to\brute.cpp --regression-dir tests\regression
```

To run those fixed inputs and then generate more:

```cmd
build\stressforge.exe path\to\solution.cpp path\to\brute.cpp path\to\gen.cpp --regression-dir tests\regression -n 1000
```

Place `.in` files directly in the regression directory. The extension match is
case-insensitive. When a regression file fails, Stressforge includes its name in the
console output and `report.json`.

## Results

On failure, Stressforge writes these files into the output directory:

- `fail.in`: the original failing input
- `min.in`: the smallest verified failing input found by the shrinker
- `min.got` and `min.expected`: candidate and reference outputs
- `report.json`: verdict, seed or regression filename, run count, and shrink details

Exit codes are `0` for all tests passing, `1` for a counterexample, `2` for a setup or
compilation error, and `3` for a generator, brute-force, or validator failure.

## Shrinking

The shrinker reduces lines and tokens, then applies count-aware reductions for common
length-prefixed inputs and simplifies integer values toward zero. It caches tested
candidates and limits work with `--max-shrink-tests`. A candidate is only returned as
the minimal input after it has been confirmed to preserve the failure.

## Tests

Build and run the C++ unit and CLI smoke tests with:

```cmd
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## License

MIT
