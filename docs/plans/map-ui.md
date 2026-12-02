# Plan: Part C map UI (Albert)

Approved by Albert on 2026-12-02: Leaflet with OpenStreetMap tiles, and a `make map` target.

## Goal

A map page you open in your browser: pick two stops and see the best route and its
alternatives drawn on a street map of Jerusalem, coloured by line, with a side panel
listing each route. All routing runs in C through `planner/router.py`; the map only
draws what it returns.

## Files

| File | Change |
|---|---|
| `planner/map_server.py` | New. Built-in `http.server` on `127.0.0.1` (default port 8000). Opens one `Router` at startup. Serves `/` (the page), `/api/stops` and `/api/route?from=I&to=J` as JSON. Bad input gives 400 with a message, no route gives `"routes": []`, any other path gives 404. Only the one page file is served, so no other file can be read. |
| `planner/static/index.html` | New. Leaflet 1.9.4 from unpkg (pinned, with SRI hashes) and OSM tiles. Stop markers (click to set from, then to) plus two dropdowns. Best route thick and solid, alternatives thin and dashed, one colour per line, legend. A sidebar lists the routes; clicking one highlights it. Stop names go into the page as text, never as HTML. |
| `planner/module.mk` | Add `make map` (depends on `router-lib`), not in `ALL_TARGETS`. This file is Avi's: say so in the PR. |
| `tests/test_map_server.py` | New. Starts the server on a free port in a thread. Checks: 24 stops; Givat Ram to Mount Scopus gives 68 then 42 (the README table); the JSON shape matches `router.py`; bad, missing and out-of-range ids give 400; a pair with no route (lr3 island) gives `[]`; unknown paths give 404. Skips if `librouter.so` isn't built. |
| `README.md` | Rewrite "The map" with the real command and remove its `VERIFY` marker. The GIF stays a TODO until it's captured on a machine that can reach the tiles. |

## Not in scope

No new packages (Flask is not installed; `http.server` is enough). No routing in
Python or JavaScript. No change to `router.py` or `CONTRACT.md`.

## Checks

- `python3 -m pytest tests/test_map_server.py -v`, with the output shown.
- `make test` still passes.
- A Playwright screenshot of the page, if Leaflet can be loaded.
