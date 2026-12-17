# TaskDock

TaskDock runs Windows console programs under a time limit and an output limit, then checks what they printed. Point it at a candidate executable and a suite file. It can generate inputs, run the candidate next to a trusted reference, compare their answers, and stop at the first failure with the input saved on disk.

The candidate stays an ordinary program. It reads stdin and writes stdout. TaskDock starts it as its own process, feeds the input through a pipe, and collects stdout and stderr separately. A hang, a crash, or a child process the candidate spawned does not take the runner down with it.

## What it checks

- **Answer.** With a reference executable, both programs see the same input. Matching stdout is a pass. A mismatch is a wrong answer.
- **Survival.** With `"compare": "survive"` there is no reference. A pass means the process started, exited with code 0, finished in time, and stayed under the output limit.
- **Custom compare.** `"compare": "custom"` loads a DLL and calls `check(expected, actual)` instead of comparing the bytes itself.

A generator failure or a reference failure is reported on its own. It is not treated as a bug in the candidate.

## Requirements

Windows, a C++20 compiler, and CMake 3.20 or newer. The runner uses the Win32 process APIs, so it does not build on other systems.

Visual Studio with the **Desktop development with C++** workload and **C++ CMake tools for Windows** is enough. Use the **x64 Native Tools Command Prompt** for that Visual Studio version so `cl` and `cmake` are on `PATH`.

## Build

From the repository root:

```bat
cmake -S . -B build -A x64
cmake --build build --config Release
```

If CMake does not pick the generator you want, pass it explicitly. For Visual Studio 2026:

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```

The executable is `build\Release\taskdock.exe`.

The sample programs are not part of that build. Compile them in their own directories so the names in `suite.json` resolve next to the suite file:

```bat
cd examples\pair-sum
cl /nologo /EHsc /Fe:reference.exe reference.cpp
cl /nologo /EHsc /Fe:solution.exe solution.cpp
cl /nologo /EHsc /Fe:generator.exe generator.cpp
```

## Quick start

`examples\pair-sum` counts pairs that sum to a target. The reference scans every pair. The solution stops its inner loop one element early, so some pairs disappear. From that directory, with `taskdock` meaning `..\..\build\Release\taskdock.exe`:

```bat
taskdock once suite.json --input cases\ok.in
taskdock once suite.json --input cases\fail.in
taskdock stress suite.json --count 30 --seed 42
taskdock replay failures\case-7
```

`ok.in` passes. Both programs print 2. `fail.in` is a wrong answer: the reference prints 3 and the solution prints 2. The stress run uses `generator.exe` and stops on case 7 with the same mismatch. The input is written to `failures\case-7`. `replay` runs that saved file again and does not call the generator.

## Commands

```text
taskdock run <exe> [--input file] [--timeout ms] [--output-limit bytes]
taskdock suite <suite.json>
taskdock once <suite.json> --input <file>
taskdock stress <suite.json> [--count n] [--seed n]
taskdock replay <failures/case-n>
```

`run` starts one program and prints its stdout. It applies the timeout and the output limit, and it does not compare answers.

`suite` reads a suite file and prints the settings it found.

`once` runs one ready-made input through the suite.

`stress` builds an input for each case, runs the suite, and stops at the first verdict that is not a pass. `--count` defaults to 10. `--seed` overrides the seed in the suite file. Every tenth pass prints a progress line. When the run stops, TaskDock prints how many cases passed and where the failure was saved.

`replay` repeats one saved failure from `original.in`.

## Suite file

A suite is a flat JSON object. Paths are relative to the working directory.

```json
{
  "candidate": "solution.exe",
  "reference": "reference.exe",
  "generator": "generator.exe",
  "compare": "exact",
  "timeout_ms": 2000,
  "output_limit_bytes": 1048576,
  "seed": 42,
  "size": 6
}
```

`candidate` is required. `reference` is required unless `compare` is `survive`. `timeout_ms` is a wall-clock limit for each process. `output_limit_bytes` caps captured stdout and stderr. When a checked process crosses that cap, TaskDock kills its job.

`compare` is one of:

| Value | Meaning |
| --- | --- |
| `exact` | stdout must match the reference byte for byte |
| `custom` | a DLL decides; set `checker_dll` to its path |
| `survive` | no reference; pass on exit code 0 within the limits |

A checker DLL exports a C function:

```c
int check(const char* expected, const char* actual);
```

Return 0 when the answers match and anything else when they do not. `examples\checkers\exact_check.cpp` is a byte-for-byte checker, built as `exact_check.dll` next to TaskDock. `examples\pair-sum\suite-custom.json` points at it.

## Inputs

`stress` gets each input from one of two places.

An external generator is an executable named by `generator`. TaskDock runs:

```text
generator.exe --seed <seed> --case <n> --size <size>
```

stdout becomes the test. stderr is kept as diagnostics. A non-zero exit, a timeout, or a start failure is `GENERATOR_ERROR`.

A built-in generator is used when `"builtin": true`. It writes a line with the length and a line of integers. The shape comes from `profile`:

| Profile | Input |
| --- | --- |
| `random` | values drawn from `value_min`..`value_max` |
| `minimal` | length is `length_min` |
| `same` | every element is the same value |
| `increasing` | sorted ascending |
| `decreasing` | sorted descending |
| `duplicates` | values taken from a pool of three |
| `boundary` | alternating endpoints; on even cases the maximum sits at the end |

`length_min`, `length_max`, `value_min`, and `value_max` bound that generator. `examples\array-max` uses `boundary`.

After a wrong answer on a built-in array, TaskDock shrinks the input. It drops elements, fixes the length line, and keeps a shorter array only while the same wrong answer still reproduces. `shrink_attempts` caps how many reductions it tries. The shorter input is saved as `reduced.in`. External generators are not shrunk.

## Verdicts

| Verdict | Meaning |
| --- | --- |
| `PASS` | answers match, or, in `survive`, the candidate exited 0 within the limits |
| `WRONG_ANSWER` | stdout differs from the reference |
| `TIMEOUT` | the wall-clock limit elapsed |
| `OUTPUT_LIMIT` | the output cap was hit |
| `NONZERO_EXIT` | the candidate exited with a non-zero code |
| `START_ERROR` | the process could not be created |
| `GENERATOR_ERROR` | the generator failed |
| `REFERENCE_ERROR` | the reference failed to start or did not finish cleanly |
| `CHECKER_ERROR` | the checker DLL could not be loaded or called |
| `CANCELLED` | the run was cancelled, including Ctrl+C |

## Saved failures

`stress` writes `failures\case-N\` next to the suite file:

- `original.in`, the input that failed
- `expected.out` and `actual.out`
- `reference.stderr` and `candidate.stderr`
- `reduced.in`, when shrinking produced a shorter array
- `metadata.json`, with the seed, case number, paths, limits, exit codes, and verdict

`failures\` is gitignored. `replay` reads `original.in` and `metadata.json` from the directory you pass it.

## Examples

| Directory | What it shows |
| --- | --- |
| `examples\pair-sum` | reference against a solution, plus an external generator |
| `examples\array-max` | built-in arrays, a boundary profile, and shrinking |
| `examples\no-reference` | `survive`: `suite-ok.json` passes, `suite-crash.json` exits non-zero |
| `examples\hang` | a process that never returns; `run` or `once` on `suite.json` reports `TIMEOUT` and the process is gone afterward |
| `examples\flood` | a process that writes until the output limit kills it |
| `examples\checkers` | a sample checker DLL |

From `examples\no-reference`, after building `solution.exe` and `crash.exe`:

```bat
taskdock once suite-ok.json --input empty.in
taskdock once suite-crash.json --input empty.in
```

The first is `PASS`. The second is `NONZERO_EXIT`. Nothing is compared to a reference.

From `examples\hang`:

```bat
taskdock run hang.exe --timeout 500
taskdock once suite.json --input empty.in
```

Both report `TIMEOUT`. The suite file uses `survive` with a 500 ms limit.

## How a run is isolated

Each launch is a new process created with `CreateProcessW`. Standard streams are pipes. The child inherits only its stdin, stdout, and stderr ends, so a leftover pipe handle cannot keep the parent waiting for an EOF that never arrives. Output is read while the process is still running, which avoids filling the pipe buffer and deadlocking on a large write. The process is placed in a job object. On timeout, output limit, or Ctrl+C, TaskDock terminates that job, including processes the candidate created.

Memory caps are off in this version. A per-process memory counter and a job-wide counter measure different things, and the job is used here to kill the process tree, not as a sandbox.

## License

MIT. See [LICENSE](LICENSE).
