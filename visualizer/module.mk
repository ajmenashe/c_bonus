# Part B build rules, included by the top-level Makefile.
#   make visualizer  build the visualizer (visualizer/Makefile, output in build/visualizer/)
#   make viz-demo    run the bubble-sort demo
#   make viz-demo-quick  run the quick-sort demo (B.6 example)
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
