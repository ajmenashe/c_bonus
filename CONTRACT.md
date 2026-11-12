# Interface contract

**DRAFT, to be agreed at kickoff.** Nothing here is final until all three of us sign off.

This file defines the interfaces between our parts, so each of us can build against them at the same time. Code against this file; change it only with everyone's agreement (see the change log).

## Part A: Python binding API

**DRAFT proposed by Avi (2026-11-12), not yet agreed.** Implemented in `binding/bus_module.py`, which loads `binding/libbus.so` (`make binding`). Every sort and check runs in Ex2's C code; the binding never sorts in Python and has no Python fallback.

### `BusLine` structure

A line is a Python tuple `(name, distance, duration, frequency)`:

| Field | Python type | Limits enforced by the binding |
|---|---|---|
| `name` | `str` | UTF-8 encoded at most 20 bytes, no NUL character |
| `distance`, `duration`, `frequency` | `int` (not `bool`) | fits in a C `int` |

A line that breaks these raises `TypeError` (wrong type or shape) or `ValueError` (too long, out of range). The binding does not apply Ex2's input rules (a-z0-9 names, distance 0-1000, and so on); callers that need them check them.

Internally this maps to `ctypes` `BusLine` with fields `name: c_char * 21`, `distance`, `duration`, `frequency: c_int`, matching `struct BusLine` in `ex2/sort_bus_lines.h`.

### Functions

Every function takes a list (any iterable) of lines, copies it into a new C array, and returns new tuples. The input is never changed.

| Function | Returns | C function |
|---|---|---|
| `bubble_sort(lines)` | new list sorted by name | `bus_bubble_sort` |
| `quick_sort(lines, key)` | new list sorted by `key` | `bus_quick_sort` |
| `partition(lines, key)` | `(rearranged list, pivot index)` | `partition` |
| `is_sorted(lines, key)` | `bool` | `is_sorted_by_<key>` |
| `is_equal(sorted_lines, original_lines)` | `bool`: same length and every original name present (names only) | `is_equal` |

- `key` for `quick_sort` and `partition`: `"distance"`, `"duration"` or `"frequency"`. `is_sorted` also accepts `"name"`. Anything else raises `ValueError`.
- Sorts are ascending. `quick_sort` is not stable: lines with equal keys may change order.
- **0 or 1 lines never reach C** (Ex2's `end` is `start + n - 1`, invalid for n = 0): sorts return a copy, `is_sorted` returns `True`, `partition` returns `(copy, 0)` for one line and raises `ValueError` for none, and `is_equal` returns whether both are empty when either side is empty.
- **At most `MAX_LINES` = 10,000 lines** for `bubble_sort` and `quick_sort`; more raises `ValueError` before anything reaches C. Ex2's quicksort recurses once per line on sorted or equal-key input, so a bigger list can overflow the C stack and crash Python. `partition`, `is_sorted` and `is_equal` have no limit.
- If `libbus.so` can't be loaded, `import bus_module` raises `ImportError`.

## Part C: data files

### `stops.csv`

TBD

### `routes.csv`

TBD

### `trips.csv`

TBD

### `footpaths.csv`

TBD

### `segments.csv`

TBD

## Part C: router C API

TBD

## Part C: query result format

TBD

## Change log

How a change gets agreed: TBD

| Date | Change | Agreed by |
|---|---|---|
