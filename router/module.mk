# router/: heap, graph loader, Dijkstra (RAPTOR later). Included by the
# top-level Makefile; paths are relative to the repo root.
ROUTER_BUILD      := $(BUILD_DIR)/router
ROUTER_HEAP_SRC   := router/heap.c
ROUTER_HEAP_HDR   := router/heap.h
ROUTER_TEST_HEAP  := $(ROUTER_BUILD)/test_heap
ROUTER_GRAPH_SRC  := router/graph.c
ROUTER_GRAPH_HDR  := router/graph.h
ROUTER_TEST_GRAPH := $(ROUTER_BUILD)/test_graph
ROUTER_GRAPH_CASES := $(ROUTER_BUILD)/graph_cases
ROUTER_DIJKSTRA_SRC  := router/dijkstra.c
ROUTER_DIJKSTRA_HDR  := router/dijkstra.h
ROUTER_TEST_DIJKSTRA := $(ROUTER_BUILD)/test_dijkstra
ROUTER_DIJKSTRA_CASES := $(ROUTER_BUILD)/dijkstra_cases
# Only Ex2's sort code (bus_quick_sort ranks the routes); not main.c.
ROUTER_EX2_SORT_SRC  := ex2/sort_bus_lines.c

# C API as a shared library for planner/router.py (ctypes). Sources are listed
# explicitly: router/*.c would also pull in the test_*.c mains.
ROUTER_API_SRC := router/router_api.c
ROUTER_API_HDR := router/router_api.h
ROUTER_LIB     := $(ROUTER_BUILD)/librouter.so
ROUTER_LIB_SRC := $(ROUTER_API_SRC) $(ROUTER_DIJKSTRA_SRC) $(ROUTER_GRAPH_SRC) \
                  $(ROUTER_HEAP_SRC) $(ROUTER_EX2_SORT_SRC)
ROUTER_TEST_API := $(ROUTER_BUILD)/test_router_api
ROUTER_API_CASES := $(ROUTER_BUILD)/api_cases

ALL_TARGETS += $(ROUTER_TEST_HEAP) $(ROUTER_TEST_GRAPH) $(ROUTER_TEST_DIJKSTRA) $(ROUTER_LIB) \
               $(ROUTER_TEST_API)
PHONY       += router-test router-heap-test router-graph-test router-dijkstra-test \
               router-lib router-demo router-py-test router-api-test
# No CLEAN_FILES entry: everything is under build/, which clean already removes.

$(ROUTER_TEST_HEAP): router/test_heap.c $(ROUTER_HEAP_SRC) $(ROUTER_HEAP_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) router/test_heap.c $(ROUTER_HEAP_SRC) -o $@

# -DGRAPH_TEST_ALLOC routes graph.c's malloc/realloc/free through counting
# wrappers in test_graph.c (allocation-failure and leak checks).
$(ROUTER_TEST_GRAPH): router/test_graph.c $(ROUTER_GRAPH_SRC) $(ROUTER_GRAPH_HDR) $(EX2_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) -DGRAPH_TEST_ALLOC router/test_graph.c $(ROUTER_GRAPH_SRC) -o $@

# -DDIJKSTRA_TEST_HOOKS routes dijkstra.c's malloc/free and cost limit through
# test_dijkstra.c (allocation-failure, leak and overflow checks).
$(ROUTER_TEST_DIJKSTRA): router/test_dijkstra.c $(ROUTER_DIJKSTRA_SRC) $(ROUTER_DIJKSTRA_HDR) \
		$(ROUTER_GRAPH_SRC) $(ROUTER_GRAPH_HDR) $(ROUTER_HEAP_SRC) $(ROUTER_HEAP_HDR) \
		$(ROUTER_EX2_SORT_SRC) $(EX2_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) -DDIJKSTRA_TEST_HOOKS router/test_dijkstra.c $(ROUTER_DIJKSTRA_SRC) \
		$(ROUTER_GRAPH_SRC) $(ROUTER_HEAP_SRC) $(ROUTER_EX2_SORT_SRC) -o $@

$(ROUTER_LIB): $(ROUTER_LIB_SRC) $(ROUTER_API_HDR) $(ROUTER_DIJKSTRA_HDR) \
		$(ROUTER_GRAPH_HDR) $(ROUTER_HEAP_HDR) $(EX2_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) -fPIC -shared $(ROUTER_LIB_SRC) -o $@

# The API test links the same sources as the library (no hooks).
$(ROUTER_TEST_API): router/test_router_api.c $(ROUTER_LIB_SRC) $(ROUTER_API_HDR) \
		$(ROUTER_DIJKSTRA_HDR) $(ROUTER_GRAPH_HDR) $(ROUTER_HEAP_HDR) $(EX2_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) router/test_router_api.c $(ROUTER_LIB_SRC) -o $@

$(ROUTER_BUILD):
	mkdir -p $@

.PHONY: router-test router-heap-test router-graph-test router-dijkstra-test \
        router-lib router-demo router-py-test router-api-test
router-test: router-heap-test router-graph-test router-dijkstra-test router-api-test

router-api-test: $(ROUTER_TEST_API)
	mkdir -p $(ROUTER_API_CASES)
	./$(ROUTER_TEST_API) data/stops.csv data/segments.csv $(ROUTER_API_CASES)

router-heap-test: $(ROUTER_TEST_HEAP)
	./$(ROUTER_TEST_HEAP)

router-graph-test: $(ROUTER_TEST_GRAPH)
	mkdir -p $(ROUTER_GRAPH_CASES)
	./$(ROUTER_TEST_GRAPH) data/stops.csv data/segments.csv $(ROUTER_GRAPH_CASES)

router-dijkstra-test: $(ROUTER_TEST_DIJKSTRA)
	mkdir -p $(ROUTER_DIJKSTRA_CASES)
	./$(ROUTER_TEST_DIJKSTRA) data/stops.csv data/segments.csv $(ROUTER_DIJKSTRA_CASES)

router-lib: $(ROUTER_LIB)

# planner/router.py loads $(ROUTER_LIB); these run its demo and pytest file.
router-demo: $(ROUTER_LIB)
	$(PYTHON) planner/router_demo.py

router-py-test: $(ROUTER_LIB)
	$(PYTHON) -m pytest planner/test_router.py

# Same three tests built with AddressSanitizer + UBSan into build/router/asan/
# (make router-asan-test). Not in ALL_TARGETS. -fno-sanitize-recover=all makes
# any UBSan report fatal, so the target fails instead of only printing it.
ROUTER_ASAN_BUILD    := $(ROUTER_BUILD)/asan
ROUTER_ASAN_FLAGS    := -g -fsanitize=address,undefined -fno-omit-frame-pointer \
                        -fno-sanitize-recover=all
ROUTER_ASAN_HEAP     := $(ROUTER_ASAN_BUILD)/test_heap
ROUTER_ASAN_GRAPH    := $(ROUTER_ASAN_BUILD)/test_graph
ROUTER_ASAN_DIJKSTRA := $(ROUTER_ASAN_BUILD)/test_dijkstra
ROUTER_ASAN_API      := $(ROUTER_ASAN_BUILD)/test_router_api

PHONY += router-asan-test

$(ROUTER_ASAN_HEAP): router/test_heap.c $(ROUTER_HEAP_SRC) $(ROUTER_HEAP_HDR) | $(ROUTER_ASAN_BUILD)
	$(CC) $(CFLAGS) $(ROUTER_ASAN_FLAGS) router/test_heap.c $(ROUTER_HEAP_SRC) -o $@

$(ROUTER_ASAN_GRAPH): router/test_graph.c $(ROUTER_GRAPH_SRC) $(ROUTER_GRAPH_HDR) $(EX2_HDR) | $(ROUTER_ASAN_BUILD)
	$(CC) $(CFLAGS) $(ROUTER_ASAN_FLAGS) -DGRAPH_TEST_ALLOC router/test_graph.c $(ROUTER_GRAPH_SRC) -o $@

$(ROUTER_ASAN_DIJKSTRA): router/test_dijkstra.c $(ROUTER_DIJKSTRA_SRC) $(ROUTER_DIJKSTRA_HDR) \
		$(ROUTER_GRAPH_SRC) $(ROUTER_GRAPH_HDR) $(ROUTER_HEAP_SRC) $(ROUTER_HEAP_HDR) \
		$(ROUTER_EX2_SORT_SRC) $(EX2_HDR) | $(ROUTER_ASAN_BUILD)
	$(CC) $(CFLAGS) $(ROUTER_ASAN_FLAGS) -DDIJKSTRA_TEST_HOOKS router/test_dijkstra.c \
		$(ROUTER_DIJKSTRA_SRC) $(ROUTER_GRAPH_SRC) $(ROUTER_HEAP_SRC) $(ROUTER_EX2_SORT_SRC) -o $@

$(ROUTER_ASAN_API): router/test_router_api.c $(ROUTER_LIB_SRC) $(ROUTER_API_HDR) \
		$(ROUTER_DIJKSTRA_HDR) $(ROUTER_GRAPH_HDR) $(ROUTER_HEAP_HDR) $(EX2_HDR) | $(ROUTER_ASAN_BUILD)
	$(CC) $(CFLAGS) $(ROUTER_ASAN_FLAGS) router/test_router_api.c $(ROUTER_LIB_SRC) -o $@

$(ROUTER_ASAN_BUILD):
	mkdir -p $@

.PHONY: router-asan-test
router-asan-test: $(ROUTER_ASAN_HEAP) $(ROUTER_ASAN_GRAPH) $(ROUTER_ASAN_DIJKSTRA) $(ROUTER_ASAN_API)
	./$(ROUTER_ASAN_HEAP)
	mkdir -p $(ROUTER_ASAN_BUILD)/graph_cases
	./$(ROUTER_ASAN_GRAPH) data/stops.csv data/segments.csv $(ROUTER_ASAN_BUILD)/graph_cases
	mkdir -p $(ROUTER_ASAN_BUILD)/dijkstra_cases
	./$(ROUTER_ASAN_DIJKSTRA) data/stops.csv data/segments.csv $(ROUTER_ASAN_BUILD)/dijkstra_cases
	mkdir -p $(ROUTER_ASAN_BUILD)/api_cases
	./$(ROUTER_ASAN_API) data/stops.csv data/segments.csv $(ROUTER_ASAN_BUILD)/api_cases
