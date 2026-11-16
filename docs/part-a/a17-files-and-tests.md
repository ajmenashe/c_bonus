# A.17: The Part A files, what each one does, and the test results

- Date: 2026-11-16
- Who: Albert
- Agent: Claude Code
- What A.17 asks for (PDF p.9): go through the files the agent created, explain the role of each and how they connect, run all the tests and explain the results, and investigate any failure.

## How the files connect

```
ex2/sort_bus_lines.c ─┐
ex2/test_bus_lines.c ─┼─ gcc -shared ─▶ binding/libbus.so ─ ctypes ─▶ binding/bus_module.py ─▶ binding/demo.py
                      │                  (binding/module.mk)                ▲                   tests/test_bus_module.py
ex2/main.c ───────────┴─ gcc ─────────▶ build/sort_lines ───── reference ───┘ (via tests/viz_helpers.py)
```

### Old code: Ex2 (`ex2/`, frozen, Avi's)

| File | Role |
|---|---|
| `sort_bus_lines.h` | `struct BusLine` (`char name[21]` + 3 `int`s), the `SortType` enum, and the 3 sort prototypes. Every other layer depends on this layout. |
| `sort_bus_lines.c` | The algorithms: `bus_bubble_sort` (by name, with `strcmp`), `bus_quick_sort` and `partition` (Lomuto, last element as pivot). |
| `test_bus_lines.h/.c` | The checkers: `is_sorted_by_{distance,duration,frequency,name}` and `is_equal`. |
| `main.c` | The original program: reads Ex2's input format, validates it, sorts or runs 8 self-tests. Built as `build/sort_lines`, it is the reference the binding is tested against. Not part of `libbus.so`. |

### New code: the binding (`binding/`, Avi's)

| File | Role |
|---|---|
| `module.mk` | Builds `binding/libbus.so` from the two Ex2 `.c` files (not `main.c`) with `-fPIC -shared`, warning-free. |
| `libbus.so` | Build output (git-ignored). Exports exactly the 8 C functions. |
| `bus_module.py` | The bridge: loads `libbus.so` by absolute path, mirrors `BusLine` in `ctypes`, declares `argtypes`/`restype` for all 8 functions, checks input for memory safety, copies tuples into a C array, builds Ex2's `start`/`end` pointers (`end` points at the last element), calls C and copies the result back. 5 public functions. |
| `demo.py` | Runs every sort and checker on 5 sample lines, printed in `sort_lines`' format. |

### New code: tests and glue

| File | Role |
|---|---|
| `tests/test_bus_module.py` | The 217 A.14 tests ([plan](../plans/a14-tests.md)). |
| `tests/viz_helpers.py` | Shared with Part B. `ex2_order()` runs the real `build/sort_lines` and parses its output: the answer key for the binding tests. |
| `Makefile` (`test`), `.github/workflows/ci.yml` | `make test` builds everything and runs pytest over `tests/`; CI runs it on every push. |
| `CONTRACT.md`, Part A | The promises the binding makes, which the tests check. |
| `docs/plans/binding.md`, `docs/plans/a14-tests.md` | The approved plans. |

## How the tests show the implementation is right

1. **Same answer as the original.** `bus_module.quick_sort(lines, key)` must equal `sort_lines key` exactly, on 9 inputs × 4 modes. If they match, the bridge changed nothing: the right pointers, the right enum value, no row corrupted on the way in or out.
2. **Independent checks.** Sortedness is checked by Ex2's checker and by Python; nothing lost is checked on whole tuples, because `is_equal` only looks at names.
3. **Boundaries.** Every guard is tested on both sides of its limit (20/21 bytes, `INT_MAX`/`INT_MAX+1`, 10,000/10,001 lines) through all 5 functions, so bad data can't reach C through any entry point.

## Results

In the Claude Code cloud container (Linux), 2026-11-16:

```
$ make -B build/sort_lines binding
gcc -Wall -Wextra -Werror -std=c99 ex2/main.c ex2/sort_bus_lines.c ex2/test_bus_lines.c -o build/sort_lines
gcc -Wall -Wextra -Werror -std=c99 -fPIC -shared ex2/sort_bus_lines.c ex2/test_bus_lines.c -o binding/libbus.so
exit=0

$ nm -D binding/libbus.so | grep " T "
bus_bubble_sort, bus_quick_sort, is_equal, is_sorted_by_distance,
is_sorted_by_duration, is_sorted_by_frequency, is_sorted_by_name, partition

$ python3 binding/demo.py
every "C is_sorted_*" and "C is_equal" line: True; input unchanged: True; exit=0

$ printf '5\nline42,120,35,10\na7,300,20,5\nexpress1,120,60,30\nb12,45,90,15\nnight9,800,15,2\n' | build/sort_lines test
TEST 1 PASSED: sorted by distance ... TEST 8 PASSED: same lines as before
exit=0

$ make test
/usr/local/bin/python3: No module named pytest      (exit 2)

$ git diff --stat main -- ex2/
(empty: Ex2 untouched)
```

`make test` stopped there only because pytest wasn't installed in that container: `.claude/settings.json` denied `pip install` at the time (it now asks instead). It is not a test failure. The pytest results come from CI, on the same commit (`d80521d`, [run 59](https://github.com/ajmenashe/c_bonus/actions/runs/43954138107), `ubuntu-latest`, Python 3.12):

```
collected 351 items
tests/test_bus_module.py ...   (217 Part A tests)
tests/test_visualizer_*.py ... (134 Part B tests)
============================= 351 passed in 2.00s ==============================
test_viz_mirror: 155805 checks, 0 failures
test_viz_addresses: 22406206 checks, 0 failures
viz_asan_cli: 204 runs, 0 failures
```

**Nothing failed.** The two open risks are from the [A.15 review](a15-review.md), N1 (a crash in small-stack threads) and N2 (`is_equal` has no size limit). They were reported to Avi, and no test covers them yet.
