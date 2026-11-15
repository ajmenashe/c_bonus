# Interface contract

**DRAFT, to be agreed at kickoff.** Nothing here is final until both of us (Avi and Albert) sign off.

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

**DRAFT proposed by Avi (2026-11-14), not yet agreed.** Covers `stops.csv` and `segments.csv` only.

### Rules for both files

- UTF-8. The first row is exactly the header shown; fields are comma-separated with no quoting.
- Integer columns contain digits only: no sign, decimal point or spaces.
- Any malformed row rejects the whole file. The error names the file and the 1-based line number (the header is line 1).
- Size limits, not counting the header: `stops.csv` has 2 to 10,000 stops and `segments.csv` has 1 to 100,000 rows. A file outside these limits, including an empty one, is rejected.

### `stops.csv`

Header: `stop_id,name,lat,lon`

| Column | Type | Rule |
|---|---|---|
| `stop_id` | integer | exactly 0, 1, ..., N-1 in file order |
| `name` | text | 1 to 64 bytes, printable English ASCII, no `,`, `"` or `'` |
| `lat` | decimal | -90 to 90 |
| `lon` | decimal | -180 to 180 |

### `routes.csv`

TBD

### `trips.csv`

TBD

### `footpaths.csv`

TBD

### `segments.csv`

Header: `line,direction,from_stop_id,to_stop_id,distance_m,duration_s,frequency_min`

One row per hop between consecutive stops of a line, in ride order.

| Column | Type | Rule |
|---|---|---|
| `line` | text | Ex2's name rule: only `a-z0-9`, 1 to 20 bytes |
| `direction` | integer | 0 or 1 |
| `from_stop_id`, `to_stop_id` | integer | a `stop_id` in `stops.csv`; the two must differ |
| `distance_m` | integer | 0 to 100,000 |
| `duration_s` | integer | 1 to 7,200 |
| `frequency_min` | integer | 1 to 1,440; identical on every row of the same (`line`, `direction`) |

- **Contiguity:** all rows of one (`line`, `direction`) are next to each other in the file.
- **Chaining:** within one (`line`, `direction`), each row's `to_stop_id` equals the next row's `from_stop_id`.

### Ex2 validation report

For each (`line`, `direction`), the report sums `distance_m` and `duration_s` over its rows and checks the exact sums, with no rounding, against Ex2's ranges:

| Total | Allowed | Ex2 range |
|---|---|---|
| distance (sum of `distance_m`) | 0 to 1,000,000 m | 0 to 1000 km |
| duration (sum of `duration_s`) | 600 to 6,000 s | 10 to 100 min |
| `frequency_min` | 1 to 50 | 1 to 50 min |

Values are rounded only when printed (km and minutes). Single hops are not checked against Ex2.

## Part C: router C API

TBD

## Part C: query result format

TBD

## Change log

How a change gets agreed: a PR that changes this file, approved by the other person.

| Date | Change | Agreed by |
|---|---|---|
| 2026-11-14 | Draft Part C stops.csv / segments.csv | pending (Albert) |
