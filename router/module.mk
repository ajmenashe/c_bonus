# router/: heap and graph loader (more engines later). Included by the
# top-level Makefile; paths are relative to the repo root.
ROUTER_BUILD      := $(BUILD_DIR)/router
ROUTER_HEAP_SRC   := router/heap.c
ROUTER_HEAP_HDR   := router/heap.h
ROUTER_TEST_HEAP  := $(ROUTER_BUILD)/test_heap
ROUTER_GRAPH_SRC  := router/graph.c
ROUTER_GRAPH_HDR  := router/graph.h
ROUTER_TEST_GRAPH := $(ROUTER_BUILD)/test_graph
ROUTER_GRAPH_CASES := $(ROUTER_BUILD)/graph_cases

ALL_TARGETS += $(ROUTER_TEST_HEAP) $(ROUTER_TEST_GRAPH)
PHONY       += router-test router-heap-test router-graph-test
# No CLEAN_FILES entry: everything is under build/, which clean already removes.

$(ROUTER_TEST_HEAP): router/test_heap.c $(ROUTER_HEAP_SRC) $(ROUTER_HEAP_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) router/test_heap.c $(ROUTER_HEAP_SRC) -o $@

# -DGRAPH_TEST_ALLOC routes graph.c's malloc/realloc/free through counting
# wrappers in test_graph.c (allocation-failure and leak checks).
$(ROUTER_TEST_GRAPH): router/test_graph.c $(ROUTER_GRAPH_SRC) $(ROUTER_GRAPH_HDR) $(EX2_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) -DGRAPH_TEST_ALLOC router/test_graph.c $(ROUTER_GRAPH_SRC) -o $@

$(ROUTER_BUILD):
	mkdir -p $@

.PHONY: router-test router-heap-test router-graph-test
router-test: router-heap-test router-graph-test

router-heap-test: $(ROUTER_TEST_HEAP)
	./$(ROUTER_TEST_HEAP)

router-graph-test: $(ROUTER_TEST_GRAPH)
	mkdir -p $(ROUTER_GRAPH_CASES)
	./$(ROUTER_TEST_GRAPH) data/stops.csv data/segments.csv $(ROUTER_GRAPH_CASES)
