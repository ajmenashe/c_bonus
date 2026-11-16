# Part B build rules, included by the top-level Makefile.
#   make visualizer  build the visualizer (visualizer/Makefile, output in build/visualizer/)
#   make viz-demo    run the bubble-sort demo
#   make viz-demo-quick  run the quick-sort demo (B.6 example)
#   make viz-test    run the B.8 tests (C + pytest); make viz-asan-test: under ASan/UBSan
# visualizer/Makefile still works on its own: cd visualizer && make
# Paths are relative to the repo root. build/ is already in CLEAN_FILES.

ALL_TARGETS += visualizer
PHONY       += visualizer viz-demo viz-demo-quick

visualizer:
	$(MAKE) -C visualizer

viz-demo: visualizer
	./$(BUILD_DIR)/visualizer/visualize bubble --fake-base 0x1000

# B.6's example array, quick sort by distance (matches docs/part-b/b6-quicksort-trace.md).
viz-demo-quick: visualizer
	./$(BUILD_DIR)/visualizer/visualize quick distance --fake-base 0x1000

# ---------------------------------------------------------------------------
# B.8 tests (sources in tests/c/, plan in docs/plans/b8-visualizer-tests.md)
#   make viz-test       C tests + the visualizer's pytest files
#   make viz-asan-test  the same C tests and the CLI on every input file,
#                       built with AddressSanitizer + UBSan (not in `all`)
# ---------------------------------------------------------------------------

VIZ_TEST_BUILD  := $(BUILD_DIR)/visualizer/tests
VIZ_SORTS_SRC   := visualizer/viz_sorts.c
VIZ_SORTS_HDR   := visualizer/viz_sorts.h visualizer/viz_events.h
VIZ_TEST_HDR    := tests/c/viz_check.h tests/c/ex2_trace_hooks.h
VIZ_TEST_MIRROR := $(VIZ_TEST_BUILD)/test_viz_mirror
VIZ_TEST_ADDR   := $(VIZ_TEST_BUILD)/test_viz_addresses
VIZ_EX2_TRACED  := $(VIZ_TEST_BUILD)/ex2_sort_traced.o

# ex2/sort_bus_lines.c compiled UNCHANGED, with hooks on its strcmp call and
# on get_value's switch (see tests/c/ex2_trace_hooks.h). Test build only.
VIZ_TRACE_FLAGS := -include tests/c/ex2_trace_hooks.h -Dstrcmp=viz_trace_strcmp \
                   '-Dswitch(x)=switch (viz_trace_key (line, x))'

ALL_TARGETS += $(VIZ_TEST_MIRROR) $(VIZ_TEST_ADDR)
PHONY       += viz-test viz-asan-test

$(VIZ_EX2_TRACED): ex2/sort_bus_lines.c $(EX2_HDR) tests/c/ex2_trace_hooks.h | $(VIZ_TEST_BUILD)
	$(CC) $(CFLAGS) -Iex2 $(VIZ_TRACE_FLAGS) -c ex2/sort_bus_lines.c -o $@

# ex2/test_bus_lines.c (is_sorted_by_*, is_equal) is linked without hooks.
$(VIZ_TEST_MIRROR): tests/c/test_viz_mirror.c $(VIZ_EX2_TRACED) $(VIZ_SORTS_SRC) $(VIZ_SORTS_HDR) \
		$(VIZ_TEST_HDR) ex2/test_bus_lines.c $(EX2_HDR) | $(VIZ_TEST_BUILD)
	$(CC) $(CFLAGS) -Iex2 -Ivisualizer tests/c/test_viz_mirror.c $(VIZ_SORTS_SRC) \
		ex2/test_bus_lines.c $(VIZ_EX2_TRACED) -o $@

$(VIZ_TEST_ADDR): tests/c/test_viz_addresses.c $(VIZ_SORTS_SRC) $(VIZ_SORTS_HDR) $(VIZ_TEST_HDR) \
		$(EX2_HDR) | $(VIZ_TEST_BUILD)
	$(CC) $(CFLAGS) -Iex2 -Ivisualizer tests/c/test_viz_addresses.c $(VIZ_SORTS_SRC) -o $@

$(VIZ_TEST_BUILD):
	mkdir -p $@

viz-test: visualizer $(VIZ_TEST_MIRROR) $(VIZ_TEST_ADDR) $(BUILD_DIR)/sort_lines
	./$(VIZ_TEST_MIRROR)
	./$(VIZ_TEST_ADDR)
	$(PYTHON) -m pytest tests/test_visualizer_c.py tests/test_visualizer_cli.py \
		tests/test_visualizer_memory.py

# Same flags as router-asan-test: any ASan or UBSan report is fatal.
VIZ_ASAN_BUILD  := $(BUILD_DIR)/visualizer/asan
VIZ_ASAN_FLAGS  := -g -fsanitize=address,undefined -fno-omit-frame-pointer \
                   -fno-sanitize-recover=all
VIZ_ASAN_MIRROR := $(VIZ_ASAN_BUILD)/test_viz_mirror
VIZ_ASAN_ADDR   := $(VIZ_ASAN_BUILD)/test_viz_addresses
VIZ_ASAN_CLI    := $(VIZ_ASAN_BUILD)/visualize
VIZ_CLI_SRC     := visualizer/viz_main.c visualizer/viz_sorts.c visualizer/viz_render.c \
                   visualizer/viz_input.c
VIZ_CLI_HDR     := $(VIZ_SORTS_HDR) visualizer/viz_render.h visualizer/viz_input.h

$(VIZ_ASAN_BUILD)/ex2_sort_traced.o: ex2/sort_bus_lines.c $(EX2_HDR) tests/c/ex2_trace_hooks.h \
		| $(VIZ_ASAN_BUILD)
	$(CC) $(CFLAGS) $(VIZ_ASAN_FLAGS) -Iex2 $(VIZ_TRACE_FLAGS) -c ex2/sort_bus_lines.c -o $@

$(VIZ_ASAN_MIRROR): tests/c/test_viz_mirror.c $(VIZ_ASAN_BUILD)/ex2_sort_traced.o $(VIZ_SORTS_SRC) \
		$(VIZ_SORTS_HDR) $(VIZ_TEST_HDR) ex2/test_bus_lines.c $(EX2_HDR) | $(VIZ_ASAN_BUILD)
	$(CC) $(CFLAGS) $(VIZ_ASAN_FLAGS) -Iex2 -Ivisualizer tests/c/test_viz_mirror.c \
		$(VIZ_SORTS_SRC) ex2/test_bus_lines.c $(VIZ_ASAN_BUILD)/ex2_sort_traced.o -o $@

$(VIZ_ASAN_ADDR): tests/c/test_viz_addresses.c $(VIZ_SORTS_SRC) $(VIZ_SORTS_HDR) $(VIZ_TEST_HDR) \
		$(EX2_HDR) | $(VIZ_ASAN_BUILD)
	$(CC) $(CFLAGS) $(VIZ_ASAN_FLAGS) -Iex2 -Ivisualizer tests/c/test_viz_addresses.c \
		$(VIZ_SORTS_SRC) -o $@

$(VIZ_ASAN_CLI): $(VIZ_CLI_SRC) $(VIZ_CLI_HDR) $(EX2_HDR) | $(VIZ_ASAN_BUILD)
	$(CC) $(CFLAGS) $(VIZ_ASAN_FLAGS) -Iex2 $(VIZ_CLI_SRC) -o $@

$(VIZ_ASAN_BUILD):
	mkdir -p $@

viz-asan-test: $(VIZ_ASAN_MIRROR) $(VIZ_ASAN_ADDR) $(VIZ_ASAN_CLI)
	./$(VIZ_ASAN_MIRROR)
	./$(VIZ_ASAN_ADDR)
	sh tests/viz_asan_cli.sh ./$(VIZ_ASAN_CLI) tests/data/viz
