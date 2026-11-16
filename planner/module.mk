# planner/ build rules, included by the top-level Makefile.
#   make data  build data/stops.csv and data/segments.csv from data/input/
# Paths are relative to the repo root. Not in ALL_TARGETS: make all builds C only.
# data/stops.csv and data/segments.csv are committed shared data (map, C loader,
# tests read them), so they are not in CLEAN_FILES: make clean must not delete them.

PHONY       += data

data:
	$(PYTHON) planner/build_data.py
