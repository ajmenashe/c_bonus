"""Properties the C router must have on any valid network, checked on seeded
random networks from tests/netgen.py. Plan: docs/plans/router-checks.md

 1. optimal         the best cost equals the networkx model's
 2. valid path      legs connect src to dst; each leg is a real run of its rows
 3. arithmetic      ride, wait, travel, transfers and cost add up
 4. ranking         best first, costs never decrease, <= 8 routes, no duplicates,
                    alternatives within best + 1,800 s and never revisit a stop
 5. same stop       src == dst gives one route with no legs and cost 0
 6. deterministic   the same query twice, and the network loaded twice, agree
 7. slower segment  making one segment slower never lowers any best cost
 8. extra line      adding a line never raises any best cost
 9. stop ids        reordering stops.csv gives the same costs, ids mapped
10. reachability    adding a line never takes a route away

`make test` runs PROPS_NETWORKS networks (default 50); a longer run:
    PROPS_NETWORKS=2000 python3 -m pytest tests/test_router_properties.py -q
Each failure message starts with the network's seed and shape, so it can be
regenerated with netgen.generate(seed).

Skipped if build/router/librouter.so isn't built (`make router-lib`).
"""

import os
import random
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "planner"))
sys.path.insert(0, str(ROOT / "tests"))

if not (ROOT / "build" / "router" / "librouter.so").exists():
    pytest.skip("build/router/librouter.so not built (make router-lib)", allow_module_level=True)
pytest.importorskip("networkx", reason="pip install networkx (the reference model needs it)")

from netgen import add_line, generate, permute_stops, slow_down  # noqa: E402
from router import Router  # noqa: E402
from router_model import MAX_ROUTES, NxModel, check_against_model, check_routes  # noqa: E402

NETWORKS = int(os.environ.get("PROPS_NETWORKS", "50"))
SEEDS = [f"props-{i}" for i in range(NETWORKS)]


def all_routes(router, n):
    return {(s, d): router.route(s, d, max_routes=MAX_ROUTES) for s in range(n) for d in range(n)}


def best_costs(router, n):
    """{(src, dst): best cost_s, or None if there's no route}."""
    return {k: (r[0].cost_s if r else None) for k, r in all_routes(router, n).items()}


def open_router(net, folder):
    return Router(net.write(folder))


@pytest.fixture
def net(request):
    return generate(request.param)


def seeds(fn):
    return pytest.mark.parametrize("net", SEEDS, indirect=True)(fn)


@seeds
def test_1_optimal(net, tmp_path):
    model = NxModel(net)
    with open_router(net, tmp_path) as router:
        for src in range(net.n_stops):
            costs = model.costs(src)
            for dst in range(net.n_stops):
                routes = router.route(src, dst, max_routes=MAX_ROUTES)
                check_against_model(net, model, src, dst, routes, costs)


@seeds
def test_2_to_5_valid_routes(net, tmp_path):
    """Properties 2 to 5: check_routes covers paths, arithmetic, ranking and src == dst."""
    with open_router(net, tmp_path) as router:
        for (src, dst), routes in all_routes(router, net.n_stops).items():
            check_routes(net, src, dst, routes)


@seeds
def test_6_deterministic(net, tmp_path):
    with open_router(net, tmp_path / "a") as one, open_router(net, tmp_path / "b") as two:
        first = all_routes(one, net.n_stops)
        assert all_routes(one, net.n_stops) == first, f"{net.describe()}: same query, new answer"
        assert all_routes(two, net.n_stops) == first, f"{net.describe()}: reloaded, new answer"


def _no_better(before, after, net, what):
    """Every best cost in `after` is >= the one in `before` (None = no route = infinite)."""
    for key, old in before.items():
        new = after[key]
        if old is None:
            continue
        assert new is None or new >= old, f"{net.describe()} {key}: {what}: {old} -> {new}"


@seeds
def test_7_slower_segment_never_helps(net, tmp_path):
    rng = random.Random(f"slow-{net.seed}")
    index = rng.randrange(len(net.segments))
    slower = slow_down(net, index, rng.randint(1, 900))
    with open_router(net, tmp_path / "a") as r1, open_router(slower, tmp_path / "b") as r2:
        before, after = best_costs(r1, net.n_stops), best_costs(r2, net.n_stops)
    _no_better(before, after, net, f"segment {index} slower")
    for key, old in before.items():                 # only durations changed: still reachable
        assert (old is None) == (after[key] is None), f"{net.describe()} {key}: reachability"


@seeds
def test_8_and_10_extra_line_never_hurts(net, tmp_path):
    bigger = add_line(net, random.Random(f"add-{net.seed}"))
    with open_router(net, tmp_path / "a") as r1, open_router(bigger, tmp_path / "b") as r2:
        before, after = best_costs(r1, net.n_stops), best_costs(r2, net.n_stops)
    for key, old in before.items():
        new = after[key]
        if old is not None:
            assert new is not None, f"{bigger.describe()} {key}: a new line took the route away"
            assert new <= old, f"{bigger.describe()} {key}: a new line raised the cost {old} -> {new}"


@seeds
def test_9_stop_ids_dont_matter(net, tmp_path):
    perm = list(range(net.n_stops))
    random.Random(f"perm-{net.seed}").shuffle(perm)
    renamed = permute_stops(net, perm)
    with open_router(net, tmp_path / "a") as r1, open_router(renamed, tmp_path / "b") as r2:
        before, after = best_costs(r1, net.n_stops), best_costs(r2, net.n_stops)
    for (src, dst), cost in before.items():
        assert after[(perm[src], perm[dst])] == cost, \
            f"{net.describe()} {src}->{dst} (now {perm[src]}->{perm[dst]}): {cost} vs {after[(perm[src], perm[dst])]}"
