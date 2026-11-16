# Plan: B.8, tests for the Part B visualizer

Owner: Albert (`tests/`, `visualizer/`, `.github/workflows/`). Branch: `claude/determined-archimedes-uex45y`. Approved 2026-11-16.
Source: C Bonus instructions, Part B, B.8 (p.13): check that the output is correct and the addresses stay consistent across the run, plus further tests as we see fit.

## Decisions (approved by Albert)

1. **pytest** is installed locally (`python3 -m pip install pytest`) so the tests can be run and shown here. `make test` already runs `pytest tests`, so Python tests in `tests/` join `make test` and CI with no change to the top-level `Makefile`.
2. **AddressSanitizer + UBSan** with the router's flags: `-g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all`.
3. **Hooks into Ex2 for the step-by-step test.** `ex2/sort_bus_lines.c` is compiled unchanged with `-Dstrcmp=viz_trace_strcmp` and `-D'switch(x)=switch (viz_trace_key (line, x))'`, in the test build only. This relies on `strcmp` being used only by bubble sort and `switch` only by `get_value`; if Ex2 changed, the test fails instead of passing wrongly.
4. **CI** gets a `make viz-asan-test` step.
5. `README.md` is Eitan's (CODEOWNERS) and isn't edited here; the final numbers are reported to Albert to pass on.

## Files

| File | Role |
|---|---|
| `tests/c/viz_check.h` | Check macros with counters, a fixed-seed random generator, array helpers |
| `tests/c/ex2_trace_hooks.h` | Declarations for the hook functions, included with `-include` when compiling Ex2 |
| `tests/c/test_viz_mirror.c` | Mirror vs real Ex2: final arrays byte-identical; real `partition()` at every partition; step-by-step comparison and array states through the hooks |
| `tests/c/test_viz_addresses.c` | Pointer invariants on every event: inside the array or one past only where allowed, `start`/`end` fixed, stride, quick-sort regions, counts |
| `tests/test_visualizer_c.py` | Runs both C test binaries from `make test` |
| `tests/test_visualizer_cli.py` | Golden output, colours, bad input and arguments, the menu through a pty, final order vs `build/sort_lines` |
| `tests/test_visualizer_memory.py` | Address, pointer and region checks on real-address output |
| `tests/golden/`, `tests/data/viz/` | Saved demo output and input files |
| `visualizer/module.mk` | Test binaries in `ALL_TARGETS`, `make viz-test`, `make viz-asan-test` |
| `.github/workflows/ci.yml` | `make viz-asan-test` step |

## Checking the tests can fail

In a scratchpad copy of `viz_sorts.c`: `<` → `<=` in `viz_partition`, and bubble swapping on `>= 0`. Each must make the tests fail. Nothing broken is committed.

## Verification

`make all` warning-free; `make viz-test`; `make test`; `make viz-asan-test`; `git diff main -- ex2/ Makefile` empty. Results with commands and output in `docs/part-b/b8-tests.md`.
