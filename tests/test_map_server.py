"""Tests for the map UI server, planner/map_server.py (plan: docs/plans/map-ui.md).

Each test talks to a real server on 127.0.0.1 (a free port, in a thread) backed by
the real C router and data/. Skipped if build/router/librouter.so isn't built
(`make router-lib`, Linux / WSL).
"""

import http.client
import json
import sys
import threading
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "planner"))

if not (ROOT / "build" / "router" / "librouter.so").exists():
    pytest.skip("build/router/librouter.so not built (make router-lib)", allow_module_level=True)

import map_server  # noqa: E402
from router import Router  # noqa: E402

GIVAT_RAM = "Safra Campus/University Entry Terminal"
MOUNT_SCOPUS = "Hebrew University Mount Scopus/Martin Buber"


@pytest.fixture(scope="module")
def router():
    with Router(ROOT / "data") as r:
        yield r


@pytest.fixture(scope="module")
def server(router):
    srv = map_server.make_server(router, port=0, quiet=True)
    thread = threading.Thread(target=srv.serve_forever, daemon=True)
    thread.start()
    yield srv
    srv.shutdown()
    srv.server_close()
    thread.join(timeout=5)


def get(server, path, method="GET"):
    conn = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=10)
    try:
        conn.request(method, path)
        res = conn.getresponse()
        return res.status, res.getheader("Content-Type"), res.read()
    finally:
        conn.close()


def get_json(server, path):
    status, ctype, body = get(server, path)
    assert ctype == "application/json"
    return status, json.loads(body)


def stop_id(router, name):
    return next(s.id for s in router.stops() if s.name == name)


def test_listens_on_localhost_only(server):
    assert server.server_address[0] == "127.0.0.1"


def test_page_is_served(server):
    status, ctype, body = get(server, "/")
    assert status == 200
    assert ctype == "text/html; charset=utf-8"
    assert b"leaflet@1.9.4" in body and b"/api/route" in body
    assert get(server, "/index.html")[2] == body


def test_stops_match_router(server, router):
    status, data = get_json(server, "/api/stops")
    assert status == 200
    assert len(data["stops"]) == 24
    assert data["stops"] == [{"id": s.id, "name": s.name, "lat": s.lat, "lon": s.lon}
                             for s in router.stops()]


def test_campus_route_matches_readme(server, router):
    """README table: Givat Ram -> Mount Scopus is line 68 (31.5 min), then line 42 (34.0 min)."""
    src, dst = stop_id(router, GIVAT_RAM), stop_id(router, MOUNT_SCOPUS)
    status, data = get_json(server, f"/api/route?from={src}&to={dst}")
    assert status == 200
    assert (data["from"], data["to"]) == (src, dst)
    best, alt = data["routes"][0], data["routes"][1]
    assert [leg["line"] for leg in best["legs"]] == ["68"]
    assert (best["travel_s"], best["cost_s"], best["transfers"]) == (1890, 1890, 0)
    assert [leg["line"] for leg in alt["legs"]] == ["42"]
    assert alt["travel_s"] == 2040


def test_route_json_matches_router_for_every_pair(server, router):
    """The server only converts: every field equals router.py's, for all 24 x 24 pairs."""
    n = len(router.stops())
    for src in range(n):
        for dst in range(n):
            status, data = get_json(server, f"/api/route?from={src}&to={dst}")
            assert status == 200
            expected = router.route(src, dst, max_routes=map_server.MAX_ROUTES)
            assert len(data["routes"]) == len(expected)
            for got, want in zip(data["routes"], expected):
                assert (got["travel_s"], got["cost_s"], got["transfers"]) == \
                       (want.travel_s, want.cost_s, want.transfers)
                assert len(got["legs"]) == len(want.legs)
                for g, w in zip(got["legs"], want.legs):
                    assert g == {"line": w.line, "direction": w.direction,
                                 "board_id": w.board_id, "board_name": w.board_name,
                                 "alight_id": w.alight_id, "alight_name": w.alight_name,
                                 "wait_s": w.wait_s, "ride_s": w.ride_s,
                                 "stops": [s.id for s in w.stops]}
                    assert g["stops"][0] == g["board_id"] and g["stops"][-1] == g["alight_id"]


def test_no_route_is_empty_list(server, router):
    """lr3 is an island (README, Known limits): find a pair with no route through router.py."""
    n = len(router.stops())
    src, dst = next((a, b) for a in range(n) for b in range(n)
                    if a != b and not router.route(a, b))
    status, data = get_json(server, f"/api/route?from={src}&to={dst}")
    assert status == 200
    assert data["routes"] == []


@pytest.mark.parametrize("query", [
    "",                       # both missing
    "from=0",                 # to missing
    "to=0",                   # from missing
    "from=&to=1",             # empty
    "from=24&to=0",           # one past the last stop
    "from=0&to=999999",
    "from=-1&to=0",
    "from=+1&to=0",
    "from=%201&to=0",         # leading space
    "from=1_0&to=0",          # int() accepts this; we don't
    "from=1.0&to=0",
    "from=abc&to=0",
    "from=%D9%A1&to=0",       # Arabic-Indic digit one: isdigit() but not ASCII
    "from=0&from=1&to=2",     # repeated
    "from=99999999999999999999&to=0",
])
def test_bad_query_is_400(server, query):
    status, data = get_json(server, "/api/route?" + query)
    assert status == 400
    assert isinstance(data["error"], str) and data["error"]


@pytest.mark.parametrize("path", [
    "/static/index.html", "/map_server.py", "/../data/stops.csv",
    "/%2e%2e/data/stops.csv", "/api", "/api/stops/", "/favicon.ico",
])
def test_other_paths_are_404(server, path):
    status, data = get_json(server, path)
    assert status == 404


def test_security_headers(server):
    conn = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=10)
    try:
        conn.request("GET", "/")
        res = conn.getresponse()
        res.read()
        assert res.getheader("X-Content-Type-Options") == "nosniff"
        csp = res.getheader("Content-Security-Policy")
        assert "default-src 'self'" in csp and "frame-ancestors 'none'" in csp
    finally:
        conn.close()


def test_server_survives_bad_requests(server):
    """After every kind of bad request, a good one still works."""
    get(server, "/api/route?from=x&to=y")
    get(server, "/nope")
    get(server, "/", method="POST")
    status, data = get_json(server, "/api/stops")
    assert status == 200 and len(data["stops"]) == 24
