# B.8: Tests for the visualizer

- Date: 2026-11-16
- Who: Albert
- Agent: Claude Code
- Plan: [docs/plans/b8-visualizer-tests.md](../plans/b8-visualizer-tests.md)
- `ex2/` and the top-level `Makefile` are not modified.

## What B.8 asks for (PDF p.13)

Check that the output is correct, that the addresses shown are consistent throughout the run, and add further tests as we see fit, so the visualization reflects the code's behaviour exactly.

## How to run

```bash
make viz-test
```

```bash
make viz-asan-test
```

```bash
make test
```

`make viz-test` runs the two C tests, then the three pytest files. `make viz-asan-test` builds the C tests and the visualizer with AddressSanitizer + UBSan (any report is fatal) and runs the C tests, the visualizer on every input file and every sort, bad arguments, and a typed menu session. `make test` (the shared target) runs every `tests/test_*.py`, which now includes the visualizer's tests. CI runs `make all`, `make test` and `make viz-asan-test` on every push and pull request.

## The tests

| File | What it proves |
|---|---|
| `tests/c/test_viz_mirror.c` | The visualizer's mirrors do exactly what the real Ex2 code does: (1) final arrays identical to `bus_bubble_sort` / `bus_quick_sort`, and accepted by Ex2's own `is_sorted_by_*` and `is_equal`; (2) at every mirror partition, the real `partition()` on the same slice gives the same `p` and the same slice; (3) step by step, the same comparisons in the same order, with the same keys and the same whole array at each one |
| `tests/c/test_viz_addresses.c` | Every pointer in every event is a true statement about memory: inside the array (or one past only where Ex2 makes such a pointer), never before it; `start`/`end` fixed; neighbours `sizeof(BusLine)` apart; bubble swaps exactly when `strcmp > 0`, n(n−1)/2 comparisons; quick sort's `pivot == end`, `start <= boundary <= cur < pivot`, both regions' keys on the right side, the reported keys equal to the cells' keys, and `p` splitting its slice |
| `tests/test_visualizer_c.py` | Runs both C tests from `make test` |
| `tests/test_visualizer_cli.py` | Golden output of both demos; colours only on a terminal and never with `--no-color` or `NO_COLOR`; 15 bad input files (exact `file:line: message`, exit 1), 11 bad argument lists, missing file, overflowing `--fake-base`; the menu typed through a pseudo-terminal (re-prompts included); final order equal to the real `build/sort_lines` for 9 input files × 4 sorts |
| `tests/test_visualizer_memory.py` | Runs with **real** addresses and checks every diagram row, pointer, `address [i]`, one-past pointer and quick-sort region label; plus three negative controls proving the checker reports a wrong address, a wrong label and a wrong pointer |
| `tests/viz_asan_cli.sh` | The command-line runs for `make viz-asan-test` |

### How the step-by-step test watches the real Ex2 code

`swap_lines` and `get_value` are `static`, so nothing outside `ex2/sort_bus_lines.c` can call or replace them. The test build compiles that file **unchanged** with two macros (see `tests/c/ex2_trace_hooks.h`):

- `-Dstrcmp=viz_trace_strcmp`: bubble sort's only `strcmp` call reports which two cells it compares;
- `-D'switch(x)=switch (viz_trace_key (line, x))'`: the file's only `switch` is in `get_value`, where `line` is the cell being read, so every key read in `partition` reports first.

Both hooks return exactly what the original would have used, so the sorts behave the same. This relies on `strcmp` and `switch` appearing only there; if Ex2 changed, the traces would stop matching and the test would fail rather than pass.

## Results (2026-11-16)

Clean build: `make clean && make all` → exit 0, no warnings (`-Wall -Wextra -Werror -std=c99`).

```
$ make viz-test
./build/visualizer/tests/test_viz_mirror
test_viz_mirror: 110 input arrays x (bubble + quick by 3 keys)
  part 2: 8454 mirror partitions matched the real partition()
  part 3: 42388 comparisons matched the real code step by step
test_viz_mirror: 155805 checks, 0 failures
./build/visualizer/tests/test_viz_addresses
test_viz_addresses: 440 runs, 807658 events, 3923042 pointer values checked
test_viz_addresses: 22406206 checks, 0 failures
python3 -m pytest tests/test_visualizer_c.py tests/test_visualizer_cli.py \
/usr/local/bin/python3: No module named pytest
```

```
$ make viz-asan-test
test_viz_mirror: 155805 checks, 0 failures
test_viz_addresses: 22406206 checks, 0 failures
viz_asan_cli: 204 runs, 0 failures
```

The input arrays are 5 shapes (random with many ties, random with few ties, all equal, sorted, reversed) × sizes 1, 2, 3, 4, 5, 8, 13, 20, 50, 200 × up to 4 seeds. The step-by-step part runs on sizes up to 50 (at 200 it took 20 s; it fingerprints the whole array at every comparison).

### The pytest files: not run with pytest here

`python3 -m pip install pytest` was denied by the repository's guardrails (`.claude/settings.json` blocks `pip install`), so pytest could not be installed in this session and the agent did not try another way. The pytest files will run in CI, which installs pytest, or locally after `python3 -m pip install pytest`.

To catch mistakes before then, they were run with a small stand-in runner in the session scratchpad (not committed) that imitates the pytest features they use (`parametrize`, autouse fixtures, `pytest.fail`):

```
stand-in runner: 134 test cases, 0 failed
```

The runner was itself checked: with one wrong expected order in a copy of the CLI tests it reported `92 test cases, 1 failed`.

## The tests can fail (mutation checks)

Each bug was planted in a scratchpad copy, never in the repo:

| Planted bug | Result |
|---|---|
| `viz_partition`: `<` → `<=` | mirror test: 26,643 failures; address test: fails |
| `viz_bubble_sort`: swap on `>= 0` | mirror test: 6,058 failures; address test: fails |
| `quick_sort_at`: `p > start` → `p >= start` | mirror test passes (the arrays and comparisons don't change); address test fails: "pointer p - 1 at index -1". This is why there are two C tests |
| `viz_render.c` region labels: `cell < lt_end` → `<=` | pytest files (stand-in runner): 26 of 132 cases fail (golden quick demo, region checks) |
| `viz_input.c` line reader writes 8 bytes past its buffer | `viz_asan_cli.sh`: 8 failures, `ERROR: AddressSanitizer: stack-buffer-overflow` on the 200-character line |

## Changes outside `tests/`

- `visualizer/module.mk`: the test binaries are part of `make all`; new targets `viz-test` and `viz-asan-test`.
- `.github/workflows/ci.yml`: a `make viz-asan-test` step.
- `make test` now runs pytest (it used to print "No tests yet"), so it needs pytest installed; CI already installs it.

## Numbers for the README (Part B, line 143)

The README is Eitan's file (CODEOWNERS), so it isn't edited here. Its `TODO(Albert): number of cases` can be filled with: the mirrors' final arrays equal Ex2's on 440 runs (110 arrays × bubble + quick by 3 keys); 8,454 partitions match the real `partition()`; 42,388 comparisons match step by step; 3,923,042 pointer values checked; all under ASan and UBSan.
