"""pytest for planner/router.py on the real data (needs `make router-lib`).

Run from the repo root: make router-py-test
Stops are looked up by name: build_data.py assigns the ids.
"""

import csv
from pathlib import Path

import pytest

import router as router_py
from router import MAX_LEG_STOPS, MAX_ROUTES, Router, Stop

DATA_DIR = Path(__file__).resolve().parent.parent / "data"
GIVAT_RAM = "Safra Campus/University Entry Terminal"
MOUNT_SCOPUS = "Hebrew University Mount Scopus/Martin Buber"
LIGHT_RAIL = "Givat Ram LR"      # lr3: not connected to any bus line


@pytest.fixture(scope="module")
def router():
    with Router(DATA_DIR) as r:
        yield r


def stop_id(router, name):
    ids = [s.id for s in router.stops() if s.name == name]
    assert ids, f"stop {name!r} missing from {DATA_DIR / 'stops.csv'}"
    return ids[0]


def check_route(route, src, dst):
    assert route.legs, "a route between different stops has legs"
    assert route.legs[0].board_id == src
    assert route.legs[-1].alight_id == dst
    for prev, leg in zip(route.legs, route.legs[1:]):
        assert leg.board_id == prev.alight_id
    assert sum(leg.wait_s + leg.ride_s for leg in route.legs) == route.travel_s
    assert route.transfers == len(route.legs) - 1
    assert route.cost_s >= route.travel_s


def test_route_between_campuses(router):
    src, dst = stop_id(router, GIVAT_RAM), stop_id(router, MOUNT_SCOPUS)
    routes = router.route(src, dst)
    assert routes
    for route in routes:
        check_route(route, src, dst)


def segment_pairs():
    """{(line, direction): {(from_stop_id, to_stop_id), ...}} from segments.csv."""
    pairs = {}
    with open(DATA_DIR / "segments.csv", newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            key = (row["line"], int(row["direction"]))
            pairs.setdefault(key, set()).add((int(row["from_stop_id"]),
                                              int(row["to_stop_id"])))
    return pairs


def test_leg_stops_between_campuses(router):
    """Every leg's stops: board first, alight last, real Stop records, legs
    joined up, and every hop a segment of that leg's line and direction."""
    src, dst = stop_id(router, GIVAT_RAM), stop_id(router, MOUNT_SCOPUS)
    all_stops = router.stops()
    pairs = segment_pairs()
    routes = router.route(src, dst, max_routes=MAX_ROUTES)
    assert routes
    for route in routes:
        for prev, leg in zip((None,) + route.legs, route.legs):
            assert isinstance(leg.stops, tuple)
            assert all(isinstance(s, Stop) for s in leg.stops)
            assert 2 <= len(leg.stops) <= MAX_LEG_STOPS
            assert leg.stops[0].id == leg.board_id
            assert leg.stops[-1].id == leg.alight_id
            assert leg.stops[0].name == leg.board_name
            assert leg.stops[-1].name == leg.alight_name
            for s in leg.stops:
                assert s == all_stops[s.id]
            if prev is not None:
                assert leg.stops[0] == prev.stops[-1]
            run = pairs[(leg.line, leg.direction)]
            for a, b in zip(leg.stops, leg.stops[1:]):
                assert (a.id, b.id) in run, (leg.line, leg.direction, a.id, b.id)
    # The path from the first stop to the last, without repeats at the joins.
    path = [routes[0].legs[0].stops[0]] + [s for leg in routes[0].legs for s in leg.stops[1:]]
    assert path[0].id == src and path[-1].id == dst


def test_start_equals_destination(router):
    src = stop_id(router, GIVAT_RAM)
    routes = router.route(src, src)
    assert len(routes) == 1
    assert routes[0].legs == ()
    assert routes[0].travel_s == 0
    assert routes[0].transfers == 0


def test_light_rail_to_mount_scopus_is_empty(router):
    assert router.route(stop_id(router, LIGHT_RAIL), stop_id(router, MOUNT_SCOPUS)) == []


@pytest.mark.parametrize("bad", [-1, "n"])
def test_bad_ids_raise_value_error(router, bad):
    n = len(router.stops())
    bad_id = n if bad == "n" else bad
    good = stop_id(router, GIVAT_RAM)
    with pytest.raises(ValueError):
        router.route(bad_id, good)
    with pytest.raises(ValueError):
        router.route(good, bad_id)


@pytest.mark.parametrize("max_routes", [0, -1, MAX_ROUTES + 1])
def test_max_routes_out_of_range_raises_value_error(router, max_routes):
    src = stop_id(router, GIVAT_RAM)
    with pytest.raises(ValueError):
        router.route(src, stop_id(router, MOUNT_SCOPUS), max_routes=max_routes)


def test_max_routes_limits_accepted(router):
    src, dst = stop_id(router, GIVAT_RAM), stop_id(router, MOUNT_SCOPUS)
    assert len(router.route(src, dst, max_routes=1)) == 1
    assert 1 <= len(router.route(src, dst, max_routes=MAX_ROUTES)) <= MAX_ROUTES


def test_constants_match_c(router):
    router_py._check_constants(router_py._load_lib())   # raises on any mismatch


@pytest.mark.parametrize("name, wrong", [("ERR_MSG_LEN", 255), ("MAX_ROUTES", 9),
                                         ("NO_ROUTE", 7), ("MAX_LEG_STOPS", 63),
                                         ("ERR_TOO_MANY_STOPS", 7)])
def test_constant_mismatch_is_refused(router, monkeypatch, name, wrong):
    monkeypatch.setattr(router_py, name, wrong)
    with pytest.raises(RuntimeError, match=f"ROUTER_{name}"):
        router_py._check_constants(router_py._load_lib())


def test_failed_stops_read_closes_handle(monkeypatch):
    lib = router_py._load_lib()
    real_close = lib.router_close
    closed = []

    def counting_close(handle):
        closed.append(handle)
        real_close(handle)

    def broken_reader(*args, **kwargs):
        raise OSError("simulated stops.csv read failure")

    monkeypatch.setattr(lib, "router_close", counting_close)
    monkeypatch.setattr(router_py.csv, "DictReader", broken_reader)
    with pytest.raises(OSError, match="simulated"):
        Router(DATA_DIR)
    assert len(closed) == 1, "the C handle must be freed before the error leaves __init__"


MAX_EXTRA_COST_S = 30 * 60      # DIJKSTRA_MAX_EXTRA_COST


def test_alternatives_never_backtrack_or_cost_30_min_more(router):
    """Every pair of stops: no alternative visits a stop twice or costs more
    than the best route + 30 min (the best route itself isn't filtered)."""
    ids = [s.id for s in router.stops()]
    for src in ids:
        for dst in ids:
            if src == dst:
                continue
            routes = router.route(src, dst, max_routes=8)
            for alt in routes[1:]:
                stops = [alt.legs[0].board_id] + [leg.alight_id for leg in alt.legs]
                assert len(stops) == len(set(stops)), (src, dst, alt)
                assert alt.cost_s <= routes[0].cost_s + MAX_EXTRA_COST_S, (src, dst, alt)


def test_alternatives_sorted_by_cost(router):
    routes = router.route(stop_id(router, GIVAT_RAM), stop_id(router, MOUNT_SCOPUS))
    assert len(routes) >= 2, "need alternatives for the order check to mean anything"
    costs = [r.cost_s for r in routes]
    assert costs == sorted(costs)
