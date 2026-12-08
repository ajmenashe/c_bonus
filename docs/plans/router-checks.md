# Plan: router checks against networkx, property checks, C vs Python benchmark (Albert)

Approved by Albert on 2026-12-08 ("approve all your steps"), including installing
networkx (3.7) here and in CI, and going up to the loader's 100,000-segment limit
in the benchmark (fewer pure-Python queries at that size).

## Shared pieces

| File | Purpose |
|---|---|
| `tests/netgen.py` | Seeded random networks that follow `CONTRACT.md` (shapes: random, loops, hub, parallel, islands, long, extreme), `read_network()` for `data/`, `generate_large()` grids for the benchmark, and the transforms the properties need (`slow_down`, `add_line`, `permute_stops`). Standard library only. |
| `tests/router_model.py` | `NxModel`: a networkx graph built from the cost rules in `router/dijkstra.h`, not from the C code ("on foot at stop" and "on the vehicle after segment e" nodes). `brute_force_costs`: tries every sequence of rides, to check `NxModel` on tiny networks. `check_routes` / `check_against_model`: the checks on one router answer. |

## 1. Comparison with networkx: `tests/test_router_vs_networkx.py`

- Every ordered pair of the real network (552; 190 with no route, as the README says) and of 40 generated networks: best cost equals the model's, "no route" matches, every route is made of real rows whose numbers add up, every alternative costs what the model says the best trip starting on that line costs.
- `NxModel` equals the brute force on 300 tiny networks; the router equals the brute force on 60.

## 2. Property checks: `tests/test_router_properties.py`

Ten properties (listed in the file) on `PROPS_NETWORKS` generated networks (50 in `make test`; the README numbers come from a 2,000-network run).

## 3. Benchmark: `bench/`

- `bench/py_router.py`: the same best-route search in pure Python (`heapq`).
- `bench/bench_c.c`: times `dijkstra_route()` directly (`-O2`).
- `bench/bench.py`: the real network and grids of about 1k, 10k and 100k segments. Python must agree with C on every query before anything is timed. Three columns: C core, C via ctypes (full query with alternatives), pure Python. Writes `bench/results.md`.
- `bench/module.mk`: `make bench`, `make bench-smoke` (CI).

## Checking the checks

Each suite was run against scratch builds with planted bugs (the old "same line = staying on" bug, and a transfer that forgets its wait) and must fail on both, while the real code passes.

## If the router is wrong

`router/` is Avi's: save a minimal failing network as a test, report it, no change to `router/` without Avi.
