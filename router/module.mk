# router/: heap (more engines later). Included by the top-level Makefile;
# paths are relative to the repo root.
# Until the module.mk collector is merged, run:
#   make -f Makefile -f router/module.mk router-test
ROUTER_BUILD     := $(BUILD_DIR)/router
ROUTER_HEAP_SRC  := router/heap.c
ROUTER_HEAP_HDR  := router/heap.h
ROUTER_TEST_HEAP := $(ROUTER_BUILD)/test_heap

ALL_TARGETS += $(ROUTER_TEST_HEAP)
PHONY       += router-test
# No CLEAN_FILES entry: everything is under build/, which clean already removes.

$(ROUTER_TEST_HEAP): router/test_heap.c $(ROUTER_HEAP_SRC) $(ROUTER_HEAP_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) router/test_heap.c $(ROUTER_HEAP_SRC) -o $@

$(ROUTER_BUILD):
	mkdir -p $@

.PHONY: router-test
router-test: $(ROUTER_TEST_HEAP)
	./$(ROUTER_TEST_HEAP)
