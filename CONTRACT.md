# Interface contract

**Agreed by both of us (Avi and Albert).** Every section below is signed off; the change log records who agreed to what and when.

This file defines the interfaces between our parts, so each of us can build against them at the same time. Code against this file; change it only with everyone's agreement (see the change log).

## Part A: Python binding API

**Agreed.** Proposed by Avi (2026-11-12), signed off by Albert (2026-11-16) after the A.14 tests (`tests/test_bus_module.py`) checked every rule below. Implemented in `binding/bus_module.py`, which loads `binding/libbus.so` (`make binding`). Every sort and check runs in Ex2's C code; the binding never sorts in Python and has no Python fallback.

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
- **At most `MAX_LINES` = 10,000 lines** for `bubble_sort`, `quick_sort` and each argument of `is_equal`; more raises `ValueError` before anything reaches C. Ex2's quicksort recurses once per line on sorted or equal-key input, and both sorts and `is_equal` are quadratic in the worst case. `partition` and `is_sorted` have no limit.
- **Safe from any thread:** the C calls of `bubble_sort`, `quick_sort` and `partition` run on a dedicated worker thread with a fixed 16 MB stack (10,000 recursion levels need about 650 KB), so a caller on a small-stack thread can't crash Python. The caller waits for the result; an exception in the worker is re-raised in the caller.
- If `libbus.so` can't be loaded, `import bus_module` raises `ImportError`.

## Part C: data files

**Agreed.** Proposed by Avi (2026-11-14), signed off by Albert (2026-12-08). Covers `stops.csv` and `segments.csv` only. Checked by the loader fuzzing (`fuzz/`) and by `tests/netgen.py`, which writes only files that follow these rules.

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

**Agreed.** Proposed by Avi (2026-11-16), signed off by Albert (2026-12-08) after the map (`planner/map_server.py`) and the router checks (`tests/test_router_vs_networkx.py`, `tests/test_router_properties.py`) were built against it. Declared in `router/router_api.h`, built as `build/router/librouter.so` (`make router-lib`, Linux only; run under WSL on Windows). It wraps the graph loader and Dijkstra with a fixed transfer penalty of 300 s.

### Functions

```c
int router_open (const char *stops_path, const char *segments_path,
                 RouterHandle **out, char *err_msg);
int router_query (const RouterHandle *h, int from_id, int to_id, int max_routes,
                  RouterRoute *results, int *count);
void router_close (RouterHandle *h);
int router_num_stops (const RouterHandle *h, int *out);
size_t router_layout (const char *name);
int router_constant (const char *name, int *out);
const char *router_status_str (int status);
```

- `RouterHandle` is opaque. Every function that returns `int` returns a `RouterStatus` value (a plain `int`, so ctypes never depends on the size of an enum).
- `router_open`: loads and validates both files (rules in "Part C: data files"). `err_msg` may be NULL; otherwise it holds `ROUTER_ERR_MSG_LEN` (256) bytes and receives the reason on any error, e.g. `"segments.csv:12: ..."` on `ROUTER_ERR_LOAD` (`""` on success). On any error `*out` is NULL.
- `router_query`: the best route, then ranked alternatives (`cost_s` never decreases). `results` holds `max_routes` entries, `max_routes` is 1 to `ROUTER_MAX_ROUTES`, and `results[0..*count)` are filled. On any status other than `ROUTER_OK`, `*count` is 0. `from_id == to_id` gives one route with no legs. An alternative with more than `ROUTER_MAX_LEGS` legs, or with a leg of more than `ROUTER_MAX_LEG_STOPS` stops, is left out (so `*count` may be less than the number of routes found); if the best route is like that, the query fails with `ROUTER_ERR_TOO_MANY_LEGS` or `ROUTER_ERR_TOO_MANY_STOPS`. A leg's stops are never truncated.
- `router_close`: frees the handle. NULL is a no-op. Call it once per handle: a second call on the same handle is a double free.
- `router_num_stops`: the number of stops loaded.
- `router_layout`: `sizeof` a struct (`"RouterLeg"`, `"RouterRoute"`) or `offsetof` a field (`"RouterLeg.ride_s"`, `"RouterLeg.stops"`, `"RouterRoute.legs"`, ...); `(size_t)-1` if the name is unknown. Python uses it to check its ctypes classes at load time.
- `router_constant`: the value of a limit (`"ROUTER_MAX_ROUTES"`, `"ROUTER_MAX_LEGS"`, `"ROUTER_MAX_LEG_STOPS"`, `"ROUTER_LINE_LEN"`, `"ROUTER_ERR_MSG_LEN"`) or a status code (`"ROUTER_OK"` ... `"ROUTER_ERR_TOO_MANY_STOPS"`) by name. Returns `ROUTER_ERR_NULL` for a NULL argument and `ROUTER_ERR_BAD_ARG` for an unknown name, leaving `*out` unchanged. Python checks all its copies of these values with it at load time.
- `router_status_str`: the constant's name, e.g. `"ROUTER_NO_ROUTE"`; `"ROUTER_UNKNOWN"` otherwise.

### Status codes (`RouterStatus`)

| Value | Name | Meaning |
|---|---|---|
| 0 | `ROUTER_OK` | success |
| 1 | `ROUTER_NO_ROUTE` | normal result: the stops aren't connected |
| 2 | `ROUTER_ERR_NULL` | a required pointer was NULL |
| 3 | `ROUTER_ERR_BAD_STOP` | `from_id` or `to_id` not in [0, number of stops) |
| 4 | `ROUTER_ERR_BAD_ARG` | `max_routes` not in [1, `ROUTER_MAX_ROUTES`] |
| 5 | `ROUTER_ERR_NOMEM` | out of memory |
| 6 | `ROUTER_ERR_LOAD` | a data file is missing or breaks the contract |
| 7 | `ROUTER_ERR_TOO_MANY_LEGS` | the best route has more than `ROUTER_MAX_LEGS` legs |
| 8 | `ROUTER_ERR_TOO_MANY_STOPS` | the best route has a leg with more than `ROUTER_MAX_LEG_STOPS` stops |

### Python API (`planner/router.py`)

```python
with Router("data") as r:
    for route in r.route(0, 5):        # best first; [] if no route
        print(route.travel_min, route.transfers, route.legs)
```

- `Router(data_dir)`: opens `data_dir/stops.csv` and `data_dir/segments.csv`. The library is loaded from `build/router/librouter.so` relative to `router.py`, never the current directory. A missing library, a ctypes layout or constant that doesn't match C, or a failed `router_open` raises `RuntimeError` (with the loader's message for a bad or missing data file).
- `stops()`: all stops as `Stop(id, name, lat, lon)` in `stop_id` order (a new list each call).
- `route(from_id, to_id, max_routes=5)`: a list of `Route`, best first.
  - **No route** between the stops returns `[]`, not an exception.
  - A non-`int` (or `bool`) argument raises `TypeError`.
  - A stop id outside 0 to `len(stops()) - 1`, or `max_routes` outside 1 to 8, raises `ValueError`.
  - Any other C error, or calling it after `close()`, raises `RuntimeError`.
- `close()`: frees the C handle; safe to call more than once. `Router` is a context manager (`with` calls `close()`), and `__del__` also calls it.
- All routing runs in C; Python only converts results and adds stop names.

## Part C: query result format

**Agreed.** Proposed by Avi (2026-11-16), signed off by Albert (2026-12-08). `tests/router_model.py` checks every field of every route against the network's own rows.

### Limits

| Constant | Value | Meaning |
|---|---|---|
| `ROUTER_MAX_ROUTES` | 8 | best route + alternatives per query (Python `MAX_ROUTES`) |
| `ROUTER_MAX_LEGS` | 16 | legs per route (Python `MAX_LEGS`) |
| `ROUTER_MAX_LEG_STOPS` | 64 | stops per leg, board and alight included, so at most 63 segments (Python `MAX_LEG_STOPS`) |
| `ROUTER_LINE_LEN` | 21 | line name buffer, including the `'\0'` (Ex2's `NAME_LEN`; names are 1 to 20 bytes) |
| `ROUTER_ERR_MSG_LEN` | 256 | `router_open`'s `err_msg` buffer |

### C structs

The structs hold no pointers: the caller owns the results array and nothing needs freeing. Python's ctypes classes keep the same field order and types.

`RouterLeg`: one continuous ride, consecutive segments of one line and direction.

| Field | Type | Meaning |
|---|---|---|
| `direction` | `int` | 0 or 1 |
| `board_stop` | `int` | `stop_id` where the leg starts |
| `alight_stop` | `int` | `stop_id` where the leg ends |
| `wait_s` | `int` | `frequency_min * 30` (half the headway) |
| `ride_s` | `int` | sum of `duration_s` over the segments ridden |
| `line` | `char[21]` | line name, NUL-terminated |
| `num_stops` | `int` | 2 to 64 |
| `stops` | `int[64]` | `stops[0..num_stops)` valid: every `stop_id` the leg passes, in ride order; `stops[0]` is `board_stop`, `stops[num_stops - 1]` is `alight_stop`. Never truncated (see `router_query`) |

`RouterRoute`:

| Field | Type | Meaning |
|---|---|---|
| `travel_s` | `int` | sum of `wait_s + ride_s` over the legs |
| `cost_s` | `int` | `travel_s + 300 * transfers`; the ranking key |
| `transfers` | `int` | `num_legs - 1`, or 0 for a route with no legs |
| `num_legs` | `int` | 0 to 16 |
| `legs` | `RouterLeg[16]` | `legs[0..num_legs)` valid, in ride order |

### Python result types

- `Route`: `travel_s`, `cost_s`, `transfers` (`int`), `legs` (tuple of `Leg`, in ride order), and the property `travel_min` (`travel_s / 60`).
- `Leg`: `line` (`str`), `direction`, `board_id`, `alight_id`, `wait_s`, `ride_s` (`int`), `board_name`, `alight_name` (`str`, from `stops.csv`), `stops` (a tuple of `Stop`, every stop the leg passes in ride order: `stops[0]` is the board stop, `stops[-1]` the alight stop; for drawing the path), and the properties `wait_min` and `ride_min`.
- `Stop`: `id` (`int`), `name` (`str`), `lat`, `lon` (`float`).
- Both `Route` and `Leg` are frozen (immutable).

## Change log

How a change gets agreed: a PR that changes this file, approved by the other person.

| Date | Change | Agreed by |
|---|---|---|
| 2026-11-12 | Part A Python binding API (proposed by Avi) | Avi; Albert, 2026-11-16 |
| 2026-11-14 | Part C stops.csv / segments.csv (proposed by Avi) | Avi; Albert, 2026-12-08 |
| 2026-11-16 | Part C router C API and query result format (proposed by Avi) | Avi; Albert, 2026-12-08 |
| 2026-11-17 | Part A: sort and partition C calls run on a 16 MB worker-thread stack; `MAX_LINES` now also applies to `is_equal` (Avi, from the A.15 review) | Avi; Albert, 2026-12-08 |
| 2026-11-17 | Leg stops: `RouterLeg.num_stops` / `stops`, `ROUTER_MAX_LEG_STOPS` = 64, status 8 `ROUTER_ERR_TOO_MANY_STOPS` (too-long alternatives left out, too-long best route errors), Python `Leg.stops` (tuple of `Stop`) (Avi) | Avi; Albert, 2026-12-08 |
