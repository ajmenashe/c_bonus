# Part B build rules, included by the top-level Makefile.
#   make visualizer  build the visualizer (visualizer/Makefile, output in build/visualizer/)
#   make viz-demo    run the bubble-sort demo
# visualizer/Makefile still works on its own: cd visualizer && make
# Paths are relative to the repo root. build/ is already in CLEAN_FILES.

ALL_TARGETS += visualizer
PHONY       += visualizer viz-demo

visualizer:
	$(MAKE) -C visualizer

viz-demo: visualizer
	./$(BUILD_DIR)/visualizer/visualize bubble --fake-base 0x1000
