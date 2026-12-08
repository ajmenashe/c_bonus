# bench/: C vs Python benchmark for the router (Albert). Plan: docs/plans/router-checks.md
# Included by the top-level Makefile; paths are relative to the repo root.
#   make bench         time C and Python on the real and generated networks,
#                      write bench/results.md (takes several minutes)
#   make bench-smoke   the real network only, one rep (CI: checks the benchmark still runs)
# Not in ALL_TARGETS. Generated networks and query lists go in build/bench/.
# router/ sources are named directly: router/module.mk is included after this file.

BENCH_BUILD := $(BUILD_DIR)/bench
BENCH_C     := $(BENCH_BUILD)/bench_c
BENCH_C_SRC := bench/bench_c.c router/dijkstra.c router/graph.c router/heap.c ex2/sort_bus_lines.c
BENCH_C_HDR := router/dijkstra.h router/graph.h router/heap.h $(EX2_HDR)

PHONY += bench bench-smoke

$(BENCH_C): $(BENCH_C_SRC) $(BENCH_C_HDR) | $(BENCH_BUILD)
	$(CC) $(CFLAGS) -O2 $(BENCH_C_SRC) -o $@

$(BENCH_BUILD):
	mkdir -p $@

bench: router-lib $(BENCH_C)
	$(PYTHON) bench/bench.py --out bench/results.md

bench-smoke: router-lib $(BENCH_C)
	$(PYTHON) bench/bench.py --smoke
