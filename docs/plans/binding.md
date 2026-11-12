# Plan: Part A binding (A11-A13): libbus.so + bus_module.py + demo

## Context
Part A exposes Avi's Ex2 sorts to Python. I'm reading the task IDs as **A11** = build
`binding/libbus.so`, **A12** = ctypes declarations, **A13** = Python wrappers + a demo + the
CONTRACT.md Part A draft. Tests are Albert's task (A14) in `tests/`, not part of this plan.
Branch: `avi/binding`.

Constraints: `ex2/` is never edited. **All sorting stays in C**: no `sorted()`, `.sort()` or Python
fallback in the binding. If the library can't load, the binding raises. Linux/WSL + CI only.
`.github/workflows/ci.yml` isn't touched (you'll tell Albert CI needs a pytest install step).

## Files

| File | Action | Owner note |
|---|---|---|
| `Makefile` | modify: add `binding/libbus.so` target | shared file, all three review |
| `binding/bus_module.py` | create | Avi |
| `binding/demo.py` | create | Avi |
| `CONTRACT.md` | fill in "Part A" as a **draft** | needs all three to sign off |
| `docs/plans/binding.md` | create: copy of this plan | shared |
| `AI_LOG.md` | add one line | shared |

`.gitignore` already ignores `*.so`. `binding/.gitkeep` stays (`rm` is blocked).

## A11: build libbus.so

Exact command (run from repo root):
```
gcc -Wall -Wextra -Werror -std=c99 -fPIC -shared ex2/sort_bus_lines.c ex2/test_bus_lines.c -o binding/libbus.so
```
- `main.c` is left out (it has `main()` and stdin I/O).
- `test_bus_lines.c` is included so the checkers are callable from Python (Albert's tests can use them).
- Reads `ex2/` in place; writes only `binding/libbus.so`.

Makefile changes:
```make
LIB_SRC := ex2/sort_bus_lines.c ex2/test_bus_lines.c
LIB     := binding/libbus.so

.PHONY: all test demo clean binding
all: $(BUILD_DIR)/sort_lines $(LIB)
binding: $(LIB)

$(LIB): $(LIB_SRC) $(EX2_HDR)
	$(CC) $(CFLAGS) -fPIC -shared $(LIB_SRC) -o $@

clean:
	$(RM) -r $(BUILD_DIR) $(LIB)
```
The header comment "Build output goes in build/" changes to mention `binding/libbus.so` as the one
exception. The `demo` target stays the planner placeholder.

## A12: ctypes declarations (in bus_module.py)

Loaded with `ctypes.CDLL(<dir of bus_module.py>/libbus.so)`. On `OSError`, raise `ImportError`
with "run `make binding` first". No fallback.

```python
NAME_LEN = 21
class BusLine(ctypes.Structure):
    _fields_ = [("name", ctypes.c_char * NAME_LEN),
                ("distance", ctypes.c_int),
                ("duration", ctypes.c_int),
                ("frequency", ctypes.c_int)]
# Expected layout on x86-64 gcc: sizeof 36; offsets 0, 24, 28, 32 (3 bytes padding after name)

DISTANCE, DURATION, FREQUENCY = 0, 1, 2      # enum SortType {DISTANCE, DURATION, FREQUENCY} -> c_int
P = ctypes.POINTER(BusLine)
```

### argtypes / restype next to the exact header lines

`ex2/sort_bus_lines.h`:

| Exact line | argtypes | restype |
|---|---|---|
| `void bus_bubble_sort (BusLine *start, BusLine *end);` (l.20) | `[P, P]` | `None` |
| `void bus_quick_sort (BusLine *start, BusLine *end, SortType sort_type);` (l.22) | `[P, P, c_int]` | `None` |
| `BusLine *partition (BusLine *start, BusLine *end, SortType sort_type);` (l.24) | `[P, P, c_int]` | `P` |

`ex2/test_bus_lines.h`:

| Exact line | argtypes | restype |
|---|---|---|
| `int is_sorted_by_distance (const BusLine *start, const BusLine *end);` (l.6) | `[P, P]` | `c_int` |
| `int is_sorted_by_duration (const BusLine *start, const BusLine *end);` (l.8) | `[P, P]` | `c_int` |
| `int is_sorted_by_frequency (const BusLine *start, const BusLine *end);` (l.10) | `[P, P]` | `c_int` |
| `int is_sorted_by_name (const BusLine *start, const BusLine *end);` (l.12) | `[P, P]` | `c_int` |
| `int is_equal (const BusLine *start_sorted,`<br>`const BusLine *end_sorted,`<br>`const BusLine *start_original,`<br>`const BusLine *end_original);` (l.14-17) | `[P, P, P, P]` | `c_int` |

`const BusLine *` maps to the same `POINTER(BusLine)` (ctypes has no const). `SortType` is a plain
C enum, which gcc passes as `int`, so `c_int`.

Pointers: build `arr = (BusLine * n)()`; `start = ctypes.cast(arr, P)`;
`end = ctypes.cast(ctypes.byref(arr, (n - 1) * ctypes.sizeof(BusLine)), P)`, i.e. the **last**
element, matching Ex2. `partition`'s returned pointer becomes an index via
`(ctypes.addressof(ret.contents) - ctypes.addressof(arr)) // ctypes.sizeof(BusLine)`.

## A13: wrappers (proposed CONTRACT.md Part A)

A line is a tuple `(name: str, distance: int, duration: int, frequency: int)`. Every wrapper
copies the input into a fresh C array, calls C, and returns **new** tuples. The input is never changed.

```python
bubble_sort(lines) -> list[tuple]                  # bus_bubble_sort, by name
quick_sort(lines, key) -> list[tuple]              # key: "distance" | "duration" | "frequency"
partition(lines, key) -> tuple[list[tuple], int]   # rearranged lines + pivot index
is_sorted(lines, key) -> bool                      # key also allows "name"; is_sorted_by_*
is_equal(sorted_lines, original_lines) -> bool     # C is_equal (compares names only)
```

Validation (memory safety only), raising `ValueError`/`TypeError`. It runs first, so a bad line
raises even in a list of length 0 or 1:
- each line is a 4-item sequence;
- name is a `str`, UTF-8 encoded ≤ 20 bytes, no `\0` (21 bytes would leave no terminator and
  `strcmp` would read past it);
- each number is an `int` (not `bool`) within C `int` range (ctypes would silently truncate);
- `key` is one of the allowed strings.

### Empty and one-element lists: never call C

`start + n - 1` is invalid for n = 0, and a 0- or 1-element list needs no work, so both return
before any array or pointer is built:

| Wrapper | n = 0 | n = 1 |
|---|---|---|
| `bubble_sort` | `[]` | `[that line]` (a new list) |
| `quick_sort` | `[]` | `[that line]` |
| `partition` | raises `ValueError` (no pivot) | `([that line], 0)` |
| `is_sorted` | `True` | `True` |
| `is_equal` | `True` if both empty, else `False` | ≥ 1 line on both sides: calls C |

`is_equal` skips C only when one side is empty (lengths differ or both empty). Otherwise both
arrays have at least one element and C does the comparison. These are length guards, not sorting.

## Demo: binding/demo.py
Hard-codes 5 sample lines (with one duplicate distance), prints them, then prints the result of
`bubble_sort` and of `quick_sort` for each of `distance`, `duration`, `frequency`, each followed by
the C checker (`is_sorted`, `is_equal`) result. Also shows that an empty list returns `[]`.
Run with `python3 binding/demo.py` from the repo root (it finds `libbus.so` next to itself).

## Verification (in WSL)
```
make clean && make all                                    # warning-free, builds both outputs
nm -D binding/libbus.so | grep -E ' T (bus_|partition|is_)'   # all 8 symbols exported
python3 binding/demo.py                                   # every checker prints True
printf '5\n<same 5 lines>\n' | build/sort_lines distance  # same order as the demo's distance output
git diff --stat main -- ex2/                              # must be empty
```
I'll check the demo's output against the original C program for each mode, and show you both outputs.

## Not in this plan
- `tests/test_bus_module.py`: Albert, A14.
- `.github/workflows/ci.yml` pytest step: you'll raise it with Albert.
- CONTRACT.md Part A stays marked DRAFT until both teammates agree.
- No commit or push unless you ask.
