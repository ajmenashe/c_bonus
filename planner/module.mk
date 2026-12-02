# planner/ build rules, included by the top-level Makefile.
#   make data  build data/stops.csv and data/segments.csv from data/input/
# Paths are relative to the repo root. Not in ALL_TARGETS: make all builds C only.
# data/stops.csv and data/segments.csv are committed shared data (map, C loader,
# tests read them), so they are not in CLEAN_FILES: make clean must not delete them.

PHONY       += data

data:
	$(PYTHON) planner/build_data.py

# make map  run the map UI on http://127.0.0.1:8000/ (Albert; plan: docs/plans/map-ui.md).
# Needs librouter.so (router/module.mk). Not in ALL_TARGETS: it runs a server until Ctrl+C.
PHONY       += map

map: router-lib
	$(PYTHON) planner/map_server.py
