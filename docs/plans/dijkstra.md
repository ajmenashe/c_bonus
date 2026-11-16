# Plan: Dijkstra router (`router/dijkstra.{h,c}`)

Approved by Avi on 2026-11-15 (with corrections: frequency waits count, alternatives,
all-pairs Bellman-Ford check). Owner: Avi (`router/`).

Shortest-cost route between two stops of a loaded `Graph` (`router/graph.h`), using the
min-heap in `router/heap.h`, plus alternative routes,
one per line leaving the start stop, ranked with Ex2's `bus_quick_sort`.

Not touched: `ex2/` (only linked: `ex2/sort_bus_lines.c`), the top-level `Makefile`,
`router/heap.c` and `router/graph.c`, `CONTRACT.md`, `tests/` and CI (Albert's).

## Files

| File | Change |
|---|---|
| `router/dijkstra.h` | new: `Route`, `RouteList`, status codes, API |
| `router/dijkstra.c` | new: state-graph Dijkstra, forced-first-line alternatives, ranking |
| `router/test_dijkstra.c` | new: hand-calculated graphs, real-data all-pairs Bellman-Ford check, allocation failures |
| `router/module.mk` | `test_dijkstra` build, `router-dijkstra-test`; `router-test` runs it too |
| `AI_LOG.md` | one line after the session |

## Cost model

All values in seconds. For a route that rides edges e1..ek:

- **ride**: sum of `duration_s`.
- **wait**: every boarding, including the first, costs the expected wait
  `frequency_min × 30` (half the headway) of the (line, direction) boarded.
- **transfer**: every boarding after the first.
- **staying on** (no wait, no penalty) means riding the next segment of the same run: after
  edge e, only edge e+1, and only if it has the same (line, direction). Every other edge is a
  boarding: the same line in the opposite direction, and the same (line, direction) taken
  anywhere but the next segment, e.g. the second pass of a line that visits a stop twice.
  (Changed 2026-11-15 after review: any edge of the same group used to count as staying on,
  which let a line that visits a stop twice skip or replay part of its run for free.)
- `travel_s = ride_s + wait_s`
- `cost_s = travel_s + P × transfers`, where P = `transfer_penalty_s`
  (default `DIJKSTRA_DEFAULT_TRANSFER_PENALTY` = 300, allowed 0..3600).

Dijkstra minimises `cost_s`.

## Search

- **Groups.** Edge i gets a group id for its (line, direction): a new id whenever name or
  direction differs from edge i-1. Correct because the loader rejects non-contiguous groups.
- **States.** State 0 = "at `from`, not on a vehicle". State e+1 = "just arrived by edge e"
  (at stop `edge[e].to`, on group `group[e]`). At most `n_edges + 1` = 100,001 states.
- **Relaxing** state s at stop v, for each out-edge e of v whose line isn't banned:
  - s = 0: add `wait(e) + ride(e)`
  - s = e (s is the state "arrived by edge e−1", so e is the next edge in the file) and
    group[e] == group[e−1]: add `ride(e)`
  - otherwise: add `wait(e) + P + ride(e)`
- The heap pops by (cost, state), so ties are broken the same way every run. Lazy deletion:
  stale pops are skipped. The first popped state whose stop is `to` is optimal; the path is
  rebuilt from a `prev` array. `from == to` gives an empty route with every total 0.
- **Cost limit.** A single step adds at most 7,200 + 43,200 + 3,600; a path can still exceed
  `INT_MAX` in theory (100,000 edges). Every addition is checked against the limit
  (`INT_MAX`); an edge that would pass it is skipped, so routes costing more than `INT_MAX`
  are unreachable (`DIJKSTRA_NO_PATH`). (Changed 2026-11-15 after review: it used to return
  `DIJKSTRA_ERR_OVERFLOW` for the whole query, even when the answer fitted; that status is
  gone.) The test build lowers the limit through a hook to exercise this.

## Alternatives

(Changed 2026-11-15 per the team plan: was "ban each line of the best route".)

`dijkstra_routes` first finds the best route (unrestricted search, same as `dijkstra_route`).
Then, for each distinct line **name** among the edges leaving `from` (in out-edge order), it
runs the search once more with the **first boarding forced onto that line**: from state 0 only
edges of that line (either direction) may be taken; later boardings are free, including back
onto the same line. A result is kept if it exists and its edge sequence differs from every
route already kept (the forced search for the best route's first line usually reproduces the
best route and is dropped). At most `DIJKSTRA_MAX_ROUTES` (8) routes in total, and at most
`DIJKSTRA_MAX_SEARCHES` (32) searches per call, the first one included; searches that give
`NO_PATH` or a duplicate count too. Line names are compared only with the lines already
searched, so the dedup is O(out-degree × 32), not O(out-degree²).

Every route starts with some line leaving `from`, so the best route's cost equals the
cheapest forced search: no alternative is cheaper than the best.

**Filters** (added 2026-11-16, Avi's request after the router-api demo showed a line-7
route riding out and back before the real trip). After the duplicate check, an alternative
is dropped if:
- **it backtracks:** its stops (`from`, then each edge's `to`) include one twice. Checked
  in O(route length) with a per-stop `seen` array allocated once in `search_init`.
- **it is much slower:** `cost_s > best.cost_s + DIJKSTRA_MAX_EXTRA_COST` (1800 s =
  30 min; exactly +1800 is kept). Compared in `long long`.

Only alternatives are filtered: the best route is always returned, even if it revisits a stop
(Graph D 0→4). A dropped route doesn't count toward the 8 routes; its search counts toward
the 32. In the test build each drop is reported through the `test_dropped (route, reason)`
hook (`DIJKSTRA_DROP_REVISIT` checked first, then `DIJKSTRA_DROP_COST`).

**Ranking.** With 2+ routes: build a `BusLine` array (`duration` = `cost_s`, `distance` =
index into the routes, `name` = `"r<index>"`), call `bus_quick_sort (keys, keys + k - 1,
DURATION)` (Ex2's `end` points **at** the last element), then reorder the routes by
`keys[i].distance`. With 1 route the sort isn't called.

**Best first.** `bus_quick_sort` isn't stable: with `[best 160, alt 160]` its `partition` swaps
the last element to the front. So after sorting, the best route (key index 0) is moved to
position 0, shifting the routes before it back by one. Those all have the minimum cost, so the
list stays non-decreasing. Other equal-cost routes may come in any order. With Ex2's Lomuto
partition the best only ever lands at position 0 or 1 (nothing is cheaper, so it moves only when
an equal pivot swaps it to the end, and it is then the next pivot), so "move back by more than
one" can't be tested; the code stays general.

## API (`router/dijkstra.h`)

```c
#include "graph.h"

#define DIJKSTRA_DEFAULT_TRANSFER_PENALTY 300
#define DIJKSTRA_MAX_TRANSFER_PENALTY     3600
#define DIJKSTRA_MAX_ROUTES               8
#define DIJKSTRA_MAX_SEARCHES             32

typedef enum DijkstraStatus {
    DIJKSTRA_OK = 0,
    DIJKSTRA_ERR_NULL,         /* g or out is NULL */
    DIJKSTRA_ERR_BAD_STOP,     /* from/to not in [0, graph_num_stops) */
    DIJKSTRA_ERR_BAD_PENALTY,  /* penalty outside [0, DIJKSTRA_MAX_TRANSFER_PENALTY] */
    DIJKSTRA_ERR_NOMEM,
    DIJKSTRA_NO_PATH           /* no route costing <= INT_MAX */
} DijkstraStatus;

typedef struct Route {
    int cost_s, travel_s, ride_s, wait_s, transfers;
    int n_edges;
    int *edges;                /* graph_edge indices in ride order; NULL if n_edges == 0 */
} Route;

typedef struct RouteList { int count; Route *routes; } RouteList;  /* routes[0] cheapest */

DijkstraStatus dijkstra_route  (const Graph *g, int from, int to, int penalty_s, Route *out);
DijkstraStatus dijkstra_routes (const Graph *g, int from, int to, int penalty_s, RouteList *out);
void route_free (Route *r);           /* frees edges, zeroes *r; NULL-safe */
void route_list_free (RouteList *l);  /* NULL-safe */
const char *dijkstra_status_str (DijkstraStatus s);
```

On any non-OK status `*out` is zeroed and nothing is leaked.

## Tests (`router/test_dijkstra.c`)

`CHECK` style of `test_graph.c`. argv: `<stops.csv> <segments.csv> <case dir>`. Small graphs
are written as CSV into the case dir and loaded with `graph_load`.

**Graph A** (4 stops), file order: `slow` 0→3 1500 s freq 10 (wait 300); `a` 0→1 600 s freq 4
(wait 120); `b` 1→3 700 s freq 6 (wait 180); `c` 1→3 1000 s freq 2 (wait 60);
`d` 0→3 1600 s freq 2 (wait 60). Lines leaving 0, in order: slow, a, d.

| Query | Expected |
|---|---|
| 0→3, P=0 | best a+b: ride 1300, wait 300, travel 1600, 1 transfer, cost 1600 |
| 0→3, P=0, alternatives | collected [a+b 1600, slow 1800, d 1660] (forced a = a+b, dropped); ranked [a+b 1600, d 1660, slow 1800] (sort must reorder) |
| 0→3, P=300 | best d: wait 60, ride 1600, 0 transfers, cost 1660 (a+b would be 1900, slow 1800) |
| 0→3, P=300, alternatives | [d 1660, slow 1800, a+b 1900 (travel 1600, 1 transfer)] |
| 0→1, P=300 | a: wait 120, ride 600, cost 720; alternatives: forced slow and forced d end at 3, which has no out-edges → `NO_PATH`, skipped → only [a] |

**Graph C** (2 stops, the tie): `x` 0→1 100 s freq 2, `y` 0→1 100 s freq 2. Both cost 160.
Best (heap tie-break, lower state) is x. `dijkstra_routes` must return [x, y], although
`bus_quick_sort` alone would put y first.

**Graph B** (6 stops): `m` dir 0: 0→1 100 s, 1→2 200 s, 2→3 300 s, freq 10 (wait 300);
`m` dir 1: 2→4 50 s, freq 4 (wait 120); stop 5 isolated.

| Query (P=300) | Expected |
|---|---|
| 0→3 | one line, 3 edges: wait 300, ride 600, cost 900, 0 transfers |
| 0→4 | m dir 0 then m dir 1: ride 350, wait 420, travel 770, 1 transfer, cost 1070 |
| 0→4, alternatives | only `m` leaves 0, and the forced-`m` search repeats the best → 1 route |
| 0→5, 3→0 | `NO_PATH` |

**Graph D** (5 stops, a line visiting a stop twice): `q` dir 0: 0→1→2→3→1→4, each 100 s,
freq 10 (wait 300).

| Query | Expected |
|---|---|
| 0→4, P=300 | the whole run {0,1,2,3,4}: ride 500, wait 300, cost 800 (old shortcut {0,4} cost 500) |
| 3→2, P=300 | {3,1}, edge 1 re-boarded: ride 200, wait 600, travel 800, 1 transfer, cost 1100 |
| 3→2, P=0 | same edges, cost 800 |

**Graph E** (8-route cap): `l0`..`l9`, all 0→1, freq 1, duration 1000 − 100k. Best `l9` (130);
forced `l0`..`l6` fill 8 routes; ranked [l9, l6, l5, l4, l3, l2, l1, l0] (130, 430 … 1030).

**Graph F** (32-search cap): N dead-end lines 0→2, then `x` 0→1 100 s and `y` 0→1 200 s, freq 1.
N = 29: forced `y` is the 32nd search → [x 130, y 230]. N = 30: `y` would be the 33rd → [x].

**Graph G** (revisit filter, freq 1, P=300): `a` 0→3 100 s; `b` dir 0 0→1 and dir 1 1→0,
100 s each; `c` 0→2→3, 100 s per segment. Best a 130; forced b = b, b back, a: cost 990
(within best + 1800, but stop 0 twice) → dropped with `DIJKSTRA_DROP_REVISIT`; forced c 230.
Result [a 130, c 230].

**Graph H** (cost filter): `x` 0→1 100 s (130), `y` 1900 s (1930 = best + 1800, kept),
`z` 1901 s (1931) → dropped with `DIJKSTRA_DROP_COST`. Result [x, y].

**Arguments**: `from == to` (OK, empty, cost 0), stop -1 and N, penalty -1 and 3601,
NULL graph/out → exact status, `*out` zeroed.

**Cost limit** (test hook), Graph A, P=300: limit 1000, 0→1 → `a` 720 (slow and d leaving 0 are
skipped; `dijkstra_routes` gives 1 route); limit 1660, 0→3 → `d` 1660; limit 1659 → `NO_PATH`.

**Real data, all n × (n − 1) pairs** (P = 300): an independent Bellman-Ford over the same
state model (written separately in the test, with its own "next segment" check rather than
dijkstra.c's group ids) gives the optimal cost or "unreachable". Nothing about the data is
hard-coded: whether a pair should have a route comes from a plain BFS over the loaded graph.
For each pair:
- Bellman-Ford finds a path exactly when the BFS does.
- `NO_PATH` exactly when Bellman-Ford finds no path; otherwise `cost_s` equals Bellman-Ford's.
- The route chains from `from` to `to`, and its totals recomputed from the edges match.
- `dijkstra_routes`: routes[0] has exactly the edges of `dijkstra_route`'s result, `cost_s`
  never decreases, each route is valid and has a distinct edge sequence, and there are at most
  1 + (lines leaving `from`) routes.
- Bellman-Ford is also run once per line L leaving `from`, with the first boarding restricted
  to L (no cap on the number of lines). Each route's `cost_s` equals that optimum for its own
  first line, and every line L among the first `DIJKSTRA_MAX_SEARCHES − 1` with a reachable
  optimum is the first line of some kept or dropped route (unless 8 routes were already kept).
- Kept alternatives never revisit a stop and cost at most best + 1800. Each dropped route
  (from the `test_dropped` hook) is valid, equals Bellman-Ford's optimum for its first line,
  and breaks the rule it was dropped for (the test's own O(n²) revisit check).

On the 2026-11-15 data (24 stops) this gives 362 pairs with a route and 190 `NO_PATH` (lr3,
stops 19–23, connects only to itself); the test prints the counts but doesn't depend on them.

**Allocation failures**: built with `-DDIJKSTRA_TEST_HOOKS`, `dijkstra.c`'s
`malloc`/`realloc`/`free` go through counting wrappers. Failing allocation k = 1, 2, … of
`dijkstra_routes` (Graph A 0→3 P=0) until it succeeds: each failure returns `DIJKSTRA_ERR_NOMEM`
with `*out` zeroed and no outstanding allocation. `heap.c` has no hooks, so heap allocation
failures aren't injected.

## `router/module.mk`

```make
ROUTER_DIJKSTRA_SRC  := router/dijkstra.c
ROUTER_DIJKSTRA_HDR  := router/dijkstra.h
ROUTER_TEST_DIJKSTRA := $(ROUTER_BUILD)/test_dijkstra
ALL_TARGETS += $(ROUTER_TEST_DIJKSTRA)
PHONY       += router-dijkstra-test

$(ROUTER_TEST_DIJKSTRA): router/test_dijkstra.c $(ROUTER_DIJKSTRA_SRC) $(ROUTER_DIJKSTRA_HDR) \
        $(ROUTER_GRAPH_SRC) $(ROUTER_GRAPH_HDR) $(ROUTER_HEAP_SRC) $(ROUTER_HEAP_HDR) \
        ex2/sort_bus_lines.c $(EX2_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) -DDIJKSTRA_TEST_HOOKS router/test_dijkstra.c $(ROUTER_DIJKSTRA_SRC) \
	    $(ROUTER_GRAPH_SRC) $(ROUTER_HEAP_SRC) ex2/sort_bus_lines.c -o $@

router-dijkstra-test: $(ROUTER_TEST_DIJKSTRA)
	mkdir -p $(ROUTER_BUILD)/dijkstra_cases
	./$(ROUTER_TEST_DIJKSTRA) data/stops.csv data/segments.csv $(ROUTER_BUILD)/dijkstra_cases
```

Built warning-free with `-Wall -Wextra -Werror -std=c99`, in WSL (no compiler on the Windows side).

## Known limits (from the 2026-11-15 review; not fixed)

- **Cost grows with in-degree × out-degree.** Each arrival edge at a stop is its own state and
  relaxes every out-edge of that stop, so one search does about Σ in-degree × out-degree
  relaxations. A hub with ~50k single-segment lines in and ~50k out is ~2.5×10⁹ relaxations,
  with heap growth to match. Fix if needed: one "at stop, not on a vehicle" state per stop.
- **Alternatives depend on file order.** Forced searches go in out-edge (file) order and stop at
  8 routes or 32 searches, so later lines aren't tried even if cheaper. The alternatives are
  ranked, but they aren't the k best routes.

## Out of scope

- CONTRACT.md "router C API" / "query result format" (still TBD; this API is a proposal for it).
- RAPTOR, timetables, footpaths, walking between stops.
