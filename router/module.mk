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

ALL_TARGETS += $(ROUTER_TEST_HEAP) $(ROUTER_TEST_GRAPH) $(ROUTER_TEST_DIJKSTRA)
PHONY       += router-test router-heap-test router-graph-test router-dijkstra-test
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

$(ROUTER_BUILD):
	mkdir -p $@

.PHONY: router-test router-heap-test router-graph-test router-dijkstra-test
router-test: router-heap-test router-graph-test router-dijkstra-test

router-heap-test: $(ROUTER_TEST_HEAP)
	./$(ROUTER_TEST_HEAP)

router-graph-test: $(ROUTER_TEST_GRAPH)
	mkdir -p $(ROUTER_GRAPH_CASES)
	./$(ROUTER_TEST_GRAPH) data/stops.csv data/segments.csv $(ROUTER_GRAPH_CASES)

router-dijkstra-test: $(ROUTER_TEST_DIJKSTRA)
	mkdir -p $(ROUTER_DIJKSTRA_CASES)
	./$(ROUTER_TEST_DIJKSTRA) data/stops.csv data/segments.csv $(ROUTER_DIJKSTRA_CASES)
