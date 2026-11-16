# Plan: router C API and Python wrapper (`router/router_api.{h,c}`, `planner/router.py`)

Approved by Avi on 2026-11-16, with corrections (the checklist below). Owner: Avi
(`router/`; the `planner/` files at Avi's request, see "Ownership").

A C API with an opaque handle over `graph_load` + `dijkstra_routes`, built as
`build/router/librouter.so`, and a ctypes wrapper so Albert's map can ask for the best route
and ranked alternatives between two stops.

Not touched: `ex2/` (only linked: `ex2/sort_bus_lines.c`), the top-level `Makefile`,
`router/heap.*`, `router/graph.*`, `router/dijkstra.*`, `CONTRACT.md` (text drafted below
for Avi to add), `tests/` and CI (Albert's).

## Review checklist (from the approval)

- **No pointers inside the result structs.** `RouterRoute` and `RouterLeg` hold only `int`s
  and a fixed `char` array. The caller owns the results array; Python frees nothing.
- **Field order and types identical in C and ctypes.** The ctypes classes copy the header's
  field order and types line by line. When it loads, `router.py` asks C for `sizeof` of each struct
  and `offsetof` of every field by name (`router_layout`) and refuses to run on any
  mismatch, so a swapped pair of `int` fields is caught, not just a size change.
- **"No route" = empty list**, not an exception (`ROUTER_NO_ROUTE` is a normal status).
- **The library loads relative to `router.py`'s folder**, never the current directory:
  `Path(__file__).resolve().parent.parent / "build" / "router" / "librouter.so"`.

## Decisions

- Test/demo stops are looked up **by exact name**, not id (`build_data.py` assigns ids):
  Givat Ram = `Safra Campus/University Entry Terminal`, Mount Scopus =
  `Hebrew University Mount Scopus/Martin Buber`, light rail = `Givat Ram LR` (lr3, stops
  19-23, is not connected to the buses; `Givat Hamivtar LR Station` and
  `Shimon HaTzadik LR Station` are on bus lines and do reach Mount Scopus).
- The library lists its sources explicitly (`router/*.c` would include the `test_*.c` mains).
- `router_open` takes an optional 4th argument `err_msg` (256 bytes) for the loader's message.
- Extra functions: `router_num_stops` (Python checks its `stops.csv` read against C's) and
  `router_layout` (struct layout check).
- Fixed transfer penalty: `DIJKSTRA_DEFAULT_TRANSFER_PENALTY` (300 s).
- Linux only: run Python under WSL on Windows.

## Files

| File | Change |
|---|---|
| `router/router_api.h`, `router/router_api.c` | new |
| `router/module.mk` | `librouter.so` in `ALL_TARGETS`; `router-lib`, `router-demo`, `router-py-test` |
| `planner/router.py` | new: `Router`, `Stop`, `Leg`, `Route` |
| `planner/router_demo.py` | new |
| `planner/test_router.py` | new (pytest) |
| `AI_LOG.md` | one line |

## C API (`router/router_api.h`)

```c
#define ROUTER_MAX_ROUTES  DIJKSTRA_MAX_ROUTES   /* 8 */
#define ROUTER_MAX_LEGS    16
#define ROUTER_LINE_LEN    NAME_LEN              /* 21, incl. '\0' */
#define ROUTER_ERR_MSG_LEN 256

typedef enum RouterStatus {
    ROUTER_OK = 0, ROUTER_NO_ROUTE = 1, ROUTER_ERR_NULL = 2, ROUTER_ERR_BAD_STOP = 3,
    ROUTER_ERR_BAD_ARG = 4, ROUTER_ERR_NOMEM = 5, ROUTER_ERR_LOAD = 6,
    ROUTER_ERR_TOO_MANY_LEGS = 7
} RouterStatus;

typedef struct RouterLeg {
    int direction, board_stop, alight_stop, wait_s, ride_s;
    char line[ROUTER_LINE_LEN];
} RouterLeg;

typedef struct RouterRoute {
    int travel_s, cost_s, transfers, num_legs;
    RouterLeg legs[ROUTER_MAX_LEGS];
} RouterRoute;

typedef struct RouterHandle RouterHandle;

int router_open (const char *stops_path, const char *segments_path,
                 RouterHandle **out, char *err_msg);
int router_query (const RouterHandle *h, int from_id, int to_id, int max_routes,
                  RouterRoute *results, int *count);
void router_close (RouterHandle *h);
int router_num_stops (const RouterHandle *h, int *out);
size_t router_layout (const char *name);   /* "RouterLeg", "RouterLeg.ride_s", ...; (size_t)-1 if unknown */
const char *router_status_str (int status);
```

Functions return `int` (a `RouterStatus` value) so ctypes never depends on enum size.

- `router_query`: checks args, calls `dijkstra_routes` (penalty 300), converts the first
  `max_routes` routes to legs, frees the `RouteList`. `NO_PATH` → `ROUTER_NO_ROUTE`,
  `*count = 0`. Any non-OK status: `*count = 0`.
- **Legs**: consecutive route edges `a, b` are one leg iff `b == a + 1` and same line name
  and direction (dijkstra.c's "staying on" rule). Leg `wait_s = frequency_min * 30`,
  `ride_s` = sum of `duration_s`. Leg sums must equal `travel_s` and
  `transfers == num_legs - 1`; a mismatch would be a bug (asserted in pytest).
- A route with more than 16 legs is dropped; if it is the best route →
  `ROUTER_ERR_TOO_MANY_LEGS`.
- `from == to`: `ROUTER_OK`, one route, 0 legs, totals 0.

## Build (`router/module.mk`)

```make
ROUTER_LIB     := $(ROUTER_BUILD)/librouter.so
ROUTER_LIB_SRC := router/router_api.c $(ROUTER_DIJKSTRA_SRC) $(ROUTER_GRAPH_SRC) \
                  $(ROUTER_HEAP_SRC) $(ROUTER_EX2_SORT_SRC)
$(ROUTER_LIB): $(ROUTER_LIB_SRC) router/router_api.h ...headers | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) -fPIC -shared $(ROUTER_LIB_SRC) -o $@
```

`router-demo` and `router-py-test` run `planner/router_demo.py` and
`pytest planner/test_router.py`. Warning-free with `-Wall -Wextra -Werror -std=c99`, built in WSL.

## Python (`planner/router.py`)

- `Stop(id, name, lat, lon)` NamedTuple; `Leg` (`line`, `direction`, `board_id`,
  `board_name`, `alight_id`, `alight_name`, `wait_s`, `ride_s`, `wait_min`, `ride_min`);
  `Route` (`travel_s`, `travel_min`, `cost_s`, `transfers`, `legs`).
- `Router(data_dir)`: load the library (missing → `RuntimeError` "run make router-lib"),
  check the layout, `router_open` (failure → `RuntimeError` with the loader's message),
  read `stops.csv`, compare its count with `router_num_stops`.
- `stops()` returns a copy. `route(from_id, to_id, max_routes=5)`: non-int or bool id →
  `TypeError`; id out of range or `max_routes` not in 1..8 → `ValueError`;
  `ROUTER_NO_ROUTE` → `[]`; `ROUTER_ERR_BAD_STOP` → `ValueError`; other → `RuntimeError`.
- `close()` idempotent; context manager and `__del__` call it; `route()` after close →
  `RuntimeError`. No routing logic in Python.

## Demo and tests

`router_demo.py`: best route and alternatives Givat Ram → Mount Scopus (by name).

`test_router.py` (pytest, one module-scoped `Router`):
1. campus → campus: non-empty; legs chain from start to destination; legs sum to
   `travel_s`; `transfers == len(legs) - 1`.
2. start = destination: one route, 0 legs, travel 0.
3. `Givat Ram LR` → Mount Scopus: `[]`.
4. ids -1 and `len(stops)`, as start and as destination → `ValueError`.
5. campus → campus has 2+ routes and `cost_s` is non-decreasing.
6. (added 2026-11-16) every pair of stops: no alternative repeats a board/alight stop or
   costs more than the best + 30 min (filters in `dijkstra_routes`, docs/plans/dijkstra.md).
   Python sees only leg ends, not stops passed mid-leg; the C test checks every stop.

`make test` runs only `tests/` (Albert's), so CI won't run this file until Albert adds it.

## Ownership

`planner/` is listed for Eitan in CODEOWNERS; Eitan left and planner's owner is unsettled.
Avi asked for these files there; the PR says so.

## Review fixes (2026-11-16, approved by Avi)

- `int router_constant (const char *name, int *out)`: the 4 limits and 8 status codes by
  name. `router.py` checks every copy it holds at load time (`_check_constants`), next
  to `_check_layout`, so a changed `ROUTER_ERR_MSG_LEN` can't overrun Python's buffer.
- `Router.__init__` closes the C handle before re-raising if the `stops.csv` read or the
  stop-count check fails, and checks `router_num_stops`'s status.
- `max_routes` was already checked in Python; a test now covers it.
- `router_api.h` comments: `err_msg` filled on any error; alternatives over 16 legs are
  dropped; `router_close` once per handle.
- Tests: `router/test_router_api.c` (`make router-api-test`, part of `router-test` and
  `router-asan-test`) and new pytest cases in `planner/test_router.py`.

## CONTRACT.md

"Part C: router C API" and "Part C: query result format" are drafted in the session for Avi
to add (not edited by the agent). They follow this plan.
