"""Map UI for the C router: a small local web server and one page.

Run from the repo root after `make router-lib` (Linux / WSL):
    make map                      # or: python3 planner/map_server.py [--port N]
then open http://127.0.0.1:8000/ in a browser.

Endpoints (JSON):
    GET /api/stops                -> {"stops": [{"id", "name", "lat", "lon"}, ...]}
    GET /api/route?from=I&to=J    -> {"from": I, "to": J, "routes": [...]}, best first;
                                     "routes" is [] when there is no route
Bad or missing ids give 400 {"error": "..."}; any other path gives 404.

All routing runs in C through router.py. This file only turns its results into
JSON. It listens on 127.0.0.1 only and serves exactly one file, static/index.html.
Plan: docs/plans/map-ui.md
"""

import argparse
import json
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from router import MAX_ROUTES, Router

HOST = "127.0.0.1"
DEFAULT_PORT = 8000
DATA_DIR = Path(__file__).resolve().parent.parent / "data"
PAGE_PATH = Path(__file__).resolve().parent / "static" / "index.html"

# The page loads Leaflet from unpkg and tiles from OpenStreetMap; nothing else.
CSP = ("default-src 'self'; "
       "script-src 'self' 'unsafe-inline' https://unpkg.com; "
       "style-src 'self' 'unsafe-inline' https://unpkg.com; "
       "img-src 'self' data: https://tile.openstreetmap.org https://unpkg.com; "
       "connect-src 'self'; frame-ancestors 'none'")


def stop_json(stop):
    return {"id": stop.id, "name": stop.name, "lat": stop.lat, "lon": stop.lon}


def route_json(route):
    return {
        "travel_s": route.travel_s,
        "cost_s": route.cost_s,
        "transfers": route.transfers,
        "legs": [{
            "line": leg.line,
            "direction": leg.direction,
            "board_id": leg.board_id,
            "board_name": leg.board_name,
            "alight_id": leg.alight_id,
            "alight_name": leg.alight_name,
            "wait_s": leg.wait_s,
            "ride_s": leg.ride_s,
            "stops": [s.id for s in leg.stops],   # coordinates come from /api/stops
        } for leg in route.legs],
    }


def parse_stop_id(query, key, num_stops):
    """query[key] as a stop id, or raise ValueError with a message for the page."""
    values = query.get(key)
    if not values or len(values) != 1:
        raise ValueError(f"give exactly one '{key}' stop id")
    text = values[0]
    # Digits only: int() would also accept '+3', ' 3' and '3_0'.
    if not text.isascii() or not text.isdigit() or len(text) > 6:
        raise ValueError(f"'{key}' must be a stop id, 0 to {num_stops - 1}")
    value = int(text)
    if value >= num_stops:
        raise ValueError(f"'{key}' must be a stop id, 0 to {num_stops - 1}")
    return value


class MapHandler(BaseHTTPRequestHandler):
    server_version = "CampusRouteMap/1.0"
    router = None          # set by make_server
    page = b""

    def do_GET(self):
        url = urlsplit(self.path)
        if url.path in ("/", "/index.html"):
            self._send(200, self.page, "text/html; charset=utf-8")
        elif url.path == "/api/stops":
            self._send_json(200, {"stops": [stop_json(s) for s in self.router.stops()]})
        elif url.path == "/api/route":
            self._route(parse_qs(url.query, keep_blank_values=True))
        else:
            self._send_json(404, {"error": "not found"})

    def do_HEAD(self):
        self._send_json(405, {"error": "use GET"})

    def _route(self, query):
        num_stops = len(self.router.stops())
        try:
            src = parse_stop_id(query, "from", num_stops)
            dst = parse_stop_id(query, "to", num_stops)
        except ValueError as err:
            self._send_json(400, {"error": str(err)})
            return
        routes = self.router.route(src, dst, max_routes=MAX_ROUTES)
        self._send_json(200, {"from": src, "to": dst,
                              "routes": [route_json(r) for r in routes]})

    def _send_json(self, status, obj):
        self._send(status, json.dumps(obj).encode("utf-8"), "application/json")

    def _send(self, status, body, content_type):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Security-Policy", CSP)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def log_message(self, fmt, *args):
        if not getattr(self.server, "quiet", False):
            super().log_message(fmt, *args)


def make_server(router, port=DEFAULT_PORT, quiet=False):
    """An HTTPServer on 127.0.0.1:port (0 picks a free port) serving the map.
    Single-threaded, so the one Router handle is never used by two requests at once."""
    handler = type("BoundMapHandler", (MapHandler,),
                   {"router": router, "page": PAGE_PATH.read_bytes()})
    server = HTTPServer((HOST, port), handler)
    server.quiet = quiet
    return server


def main(argv=None):
    parser = argparse.ArgumentParser(description="CampusRoute map on http://127.0.0.1")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    args = parser.parse_args(argv)
    with Router(DATA_DIR) as router:
        server = make_server(router, args.port)
        print(f"CampusRoute map: http://{HOST}:{server.server_port}/  (Ctrl+C to stop)")
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            print()
        finally:
            server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
