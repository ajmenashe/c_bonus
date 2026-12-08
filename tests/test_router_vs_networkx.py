"""The C router against an independent networkx model of the same network.

For every pair of stops: the best cost must equal the model's shortest path,
"no route" must match, every route must be made of real rows whose numbers add
up, and every alternative must cost what the model says the best trip starting
on that line costs. The model itself is checked against a brute-force search on
tiny networks. Plan: docs/plans/router-checks.md

Skipped if build/router/librouter.so isn't built (`make router-lib`).
"""

import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "planner"))
sys.path.insert(0, str(ROOT / "tests"))

if not (ROOT / "build" / "router" / "librouter.so").exists():
    pytest.skip("build/router/librouter.so not built (make router-lib)", allow_module_level=True)
pytest.importorskip("networkx", reason="pip install networkx (the reference model needs it)")

from netgen import generate, read_network  # noqa: E402
from router import Router  # noqa: E402
from router_model import (MAX_ROUTES, NxModel, brute_force_costs,  # noqa: E402
                          check_against_model, check_routes)

GENERATED_SEEDS = range(40)
TINY_SEEDS = range(300)


def compare_all_pairs(net, router):
    """Checks every ordered pair; returns how many pairs had a route."""
    model = NxModel(net)
    with_route = 0
    for src in range(net.n_stops):
        costs = model.costs(src)
        for dst in range(net.n_stops):
            routes = router.route(src, dst, max_routes=MAX_ROUTES)
            check_routes(net, src, dst, routes)
            check_against_model(net, model, src, dst, routes, costs)
            with_route += bool(routes) and src != dst
    return with_route


def test_real_data_all_pairs():
    """All 24 x 24 pairs of the real network. README: 552 pairs, 190 without a route (lr3)."""
    net = read_network(ROOT / "data")
    with Router(ROOT / "data") as router:
        with_route = compare_all_pairs(net, router)
    pairs = net.n_stops * (net.n_stops - 1)
    assert pairs == 552
    assert pairs - with_route == 190


@pytest.mark.parametrize("seed", GENERATED_SEEDS)
def test_generated_all_pairs(seed, tmp_path):
    net = generate(seed)
    with Router(net.write(tmp_path)) as router:
        compare_all_pairs(net, router)


@pytest.mark.parametrize("seed", TINY_SEEDS)
def test_model_matches_brute_force(seed):
    """The networkx model agrees with trying every sequence of rides (no C involved)."""
    net = generate(f"tiny-{seed}", n_stops=2 + seed % 5, max_line_len=4)
    model = NxModel(net)
    for src in range(net.n_stops):
        assert model.costs(src) == brute_force_costs(net, src), f"{net.describe()} from {src}"


@pytest.mark.parametrize("seed", range(60))
def test_router_matches_brute_force(seed, tmp_path):
    """And the router agrees with the brute force directly, on tiny networks."""
    net = generate(f"tiny-{seed}", n_stops=2 + seed % 5, max_line_len=4)
    with Router(net.write(tmp_path)) as router:
        for src in range(net.n_stops):
            costs = brute_force_costs(net, src)
            for dst in range(net.n_stops):
                routes = router.route(src, dst, max_routes=MAX_ROUTES)
                if dst in costs:
                    assert routes and routes[0].cost_s == costs[dst], f"{net.describe()} {src}->{dst}"
                else:
                    assert routes == [], f"{net.describe()} {src}->{dst}"
