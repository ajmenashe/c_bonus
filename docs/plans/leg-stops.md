# Plan: the stops each leg passes through (`RouterLeg.stops`, `Leg.stops`)

Approved by Avi on 2026-11-17 with these decisions: limit 64; too-long alternatives dropped and
only a too-long best route is an error (as for legs); an overflow test with a generated 65-stop
line; `Leg.stops` is a tuple of `Stop`. Owner: Avi (`router/`, and `planner/router.py` /
`planner/test_router.py`, the router wrapper half of `planner/`).

Today a `RouterLeg` gives only its board and alight stop, so the map can draw a straight line
between them but not the road the bus takes. This adds every stop the leg passes through, in
ride order, so Albert's map can draw the full path.

Not touched: `ex2/`, `tests/`, CI, the top-level `Makefile`, `router/graph.*`,
`router/dijkstra.*`, `router/heap.*`, `README.md`.

## How it works today (the code this builds on)

- `router_api.c: to_router_route` walks `Route.edges` (edge indices from Dijkstra). An edge
  starts a new leg unless it `continues` the previous one (next edge index, same line name and
  direction). For each edge it sets `alight_stop = e->to` and adds `e->line.duration` to
  `ride_s`. It returns 0 if a route needs more than `ROUTER_MAX_LEGS` legs.
- Within one leg, consecutive edges chain (`e[k].to == e[k+1].from`): the loader enforces the
  contract's chaining rule for each (`line`, `direction`). So a leg's stops are
  `e[first].from`, then `e.to` for each of its edges.
- `router_query` drops an alternative that `to_router_route` rejects and fails with
  `ROUTER_ERR_TOO_MANY_LEGS` only if the best route is rejected.
- `planner/router.py` mirrors the structs in ctypes. At load time `_check_layout` compares
  every ctypes field offset and size with C's `router_layout(name)`, and `_check_constants`
  compares every constant with `router_constant(name)`.

## Sizing `ROUTER_MAX_LEG_STOPS` = 64

The real data (`data/segments.csv`) has 10 (line, direction) runs; the longest is line 68
direction 0 with 8 hops, so today's longest possible leg has 9 stops. 64 leaves room for
real bus lines if the data grows:

| | Now | With 64 stops |
|---|---|---|
| `sizeof (RouterLeg)` | 44 B | 304 B |
| `sizeof (RouterRoute)` | 720 B | 4,880 B |
| 8 routes (one full query) | 5.8 KB | 39 KB |

## C changes

### `router/router_api.h`

- `#define ROUTER_MAX_LEG_STOPS 64`: stops per leg including board and alight, so at most
  63 segments ridden in one leg.
- New status `ROUTER_ERR_TOO_MANY_STOPS = 8`: the best route has a leg with more than
  `ROUTER_MAX_LEG_STOPS` stops.
- Two new fields **at the end** of `RouterLeg`, so the existing fields keep their offsets:

  ```c
  int num_stops;                     /* 2..ROUTER_MAX_LEG_STOPS */
  int stops[ROUTER_MAX_LEG_STOPS];   /* stops[0] == board_stop,
                                        stops[num_stops - 1] == alight_stop */
  ```

- `router_query` comment: an alternative with more than `ROUTER_MAX_LEGS` legs or a leg with
  more than `ROUTER_MAX_LEG_STOPS` stops is left out; only a best route like that gives
  `ROUTER_ERR_TOO_MANY_LEGS` / `ROUTER_ERR_TOO_MANY_STOPS`. A leg is never truncated.
- `router_constant` comment: the new names.

### `router/router_api.c`

- `to_router_route` returns a `RouterStatus` instead of 0/1: `ROUTER_OK`,
  `ROUTER_ERR_TOO_MANY_LEGS`, or `ROUTER_ERR_TOO_MANY_STOPS`.
  - Starting a leg: `stops[0] = e->from`, `num_stops = 1`.
  - Every edge of the leg: if `num_stops == ROUTER_MAX_LEG_STOPS`, return
    `ROUTER_ERR_TOO_MANY_STOPS`; otherwise `stops[num_stops++] = e->to`.
- `router_query`: when the best route (`i == 0`) is rejected, return the status
  `to_router_route` gave; a rejected alternative is left out.
- `router_layout`: `RouterLeg.num_stops`, `RouterLeg.stops`.
- `router_constant`: `ROUTER_MAX_LEG_STOPS`, `ROUTER_ERR_TOO_MANY_STOPS`.
- `router_status_str`: the `ROUTER_ERR_TOO_MANY_STOPS` case.

### `router/test_router_api.c`

Usage becomes `test_router_api <stops.csv> <segments.csv> <case dir>` (like `test_graph`).

- `test_constants`: the two new names, and `ROUTER_MAX_LEG_STOPS == 64` with the other
  hard-coded limits.
- `test_status_str_and_layout`: `ROUTER_ERR_TOO_MANY_STOPS` maps to its name; the
  "unknown" probe moves from 8 to 9; layout checks for `RouterLeg.num_stops` and
  `RouterLeg.stops`.
- `check_route` (gets the number of stops as a new parameter), for every leg:
  - `2 <= num_stops <= ROUTER_MAX_LEG_STOPS`;
  - `stops[0] == board_stop` and `stops[num_stops - 1] == alight_stop`;
  - every id in `[0, number of stops)` and no two neighbours equal (a segment's two stops
    differ);
  - legs chain through their stops: `legs[i].stops[0] == legs[i-1].stops[last]`.
- `test_query` runs the route checks from **every** start stop, not just stop 0 (25 x 25
  queries on the real data), so every line's legs are covered.
- New `test_leg_stop_limit (case dir)`, on generated files in the case dir:
  - `stops.csv`: 65 stops, ids 0..64.
  - `long_only.csv`: line `long`, direction 0, 64 hops 0 -> 1 -> ... -> 64 (a 65-stop line).
  - `shortcut.csv`: the same `long` line plus line `short`, one hop 0 -> 64.
  - **Boundary:** `long_only`, 0 -> 63: `ROUTER_OK`, one leg with exactly 64 stops, 0..63.
  - **Too-long best route:** `long_only`, 0 -> 64: `ROUTER_ERR_TOO_MANY_STOPS`, `*count == 0`.
  - **Too-long alternative dropped:** `shortcut`, 0 -> 64. Dijkstra tries one alternative
    per line leaving stop 0, so it finds the best route (`short`, 1 leg, cost 31 s) and the
    `long` alternative (65 stops, cost 94 s, within best + 30 min). The test first calls
    `dijkstra_routes` directly (linked into the test already) and checks it returns those
    2 routes, so the next check isn't vacuous; then `router_query` must return `ROUTER_OK`
    with `count == 1`, that one route on line `short` with stops {0, 64}.

### `router/module.mk`

`router-api-test` and the ASan run pass a third argument, `$(ROUTER_BUILD)/api_cases`
(`$(ROUTER_ASAN_BUILD)/api_cases`), created with `mkdir -p`, the way `router-graph-test`
does.

## Python changes (`planner/router.py`)

- Constants: `MAX_LEG_STOPS = 64`, `ERR_TOO_MANY_STOPS = 8`, both in `_constants()` so the
  load-time check compares them with C.
- `_RouterLeg._fields_`: append `("num_stops", c_int)` and
  `("stops", c_int * MAX_LEG_STOPS)`, in the header's order.
- Layout check: `_check_layout` already loops over `_fields_`, so the new fields are checked
  against C's `router_layout` (which now lists them) with no new code.
- `Leg.stops`: a **tuple of `Stop`** (`id`, `name`, `lat`, `lon`) in ride order, built in
  `_to_route` from `leg.stops[:leg.num_stops]`. A tuple, because `Leg` is frozen and
  `Route.legs` is already a tuple.
- `route()` docstring: `ERR_TOO_MANY_LEGS` / `ERR_TOO_MANY_STOPS` raise `RuntimeError`
  naming the status (the existing "other C error" branch).

## Python test (`planner/test_router.py`)

New `test_leg_stops_between_campuses`, on every Givat Ram to Mount Scopus route:

- `leg.stops` is a tuple of `Stop`, at least 2 long, `stops[0].id == leg.board_id`,
  `stops[-1].id == leg.alight_id`;
- each stop equals `router.stops()[stop.id]` (right name and coordinates);
- consecutive legs chain: `leg.stops[0] == prev.stops[-1]`;
- every consecutive pair of stops is a segment of that leg's line and direction in
  `data/segments.csv`, so the drawn path is the bus's path.

Plus `MAX_LEG_STOPS` and `ERR_TOO_MANY_STOPS` in `test_constant_mismatch_is_refused`.

## `CONTRACT.md`

- "Part C: router C API": `router_query` bullet (too-long alternative left out, too-long best
  route errors), `router_constant` names, status-code table row 8.
- "Part C: query result format": Limits row `ROUTER_MAX_LEG_STOPS` = 64; `RouterLeg` rows
  `num_stops`, `stops`; `Leg.stops` as a tuple of `Stop`.
- Change-log row, pending Albert.

## Verification

- `make router-api-test`, `make router-asan-test` (warning-free with
  `-Wall -Wextra -Werror -std=c99`, 0 failures).
- `make router-py-test` under WSL.
- `make test`.
- `AI_LOG.md` line for the session.
