# Top-level build for c_bonus.
#   make all    build all C code
#   make test   run all tests
#   make demo   run the demo
#   make clean  remove build output
#   make binding  build only binding/libbus.so (Part A)
# Build output goes in build/ so nothing is ever written into ex2/.
# The one exception is binding/libbus.so, which bus_module.py loads from its own folder.

CC     = gcc
CFLAGS = -Wall -Wextra -Werror -std=c99
PYTHON ?= python3

BUILD_DIR := build
EX2_SRC   := $(wildcard ex2/*.c)
EX2_HDR   := $(wildcard ex2/*.h)

# Part A: shared library from Ex2's sort and checker code (no main.c).
LIB_SRC := ex2/sort_bus_lines.c ex2/test_bus_lines.c
LIB     := binding/libbus.so

.PHONY: all test demo clean binding visualizer viz-demo

all: $(BUILD_DIR)/sort_lines $(LIB) visualizer

binding: $(LIB)

# Part B visualizer (visualizer/Makefile builds into build/visualizer/).
visualizer:
	$(MAKE) -C visualizer

viz-demo: visualizer
	./$(BUILD_DIR)/visualizer/visualize bubble --fake-base 0x1000

$(BUILD_DIR)/sort_lines: $(EX2_SRC) $(EX2_HDR) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(EX2_SRC) -o $@

$(LIB): $(LIB_SRC) $(EX2_HDR)
	$(CC) $(CFLAGS) -fPIC -shared $(LIB_SRC) -o $@

$(BUILD_DIR):
	mkdir -p $@

# Runs pytest once tests/ has test files; until then it's a no-op.
test: all
	@if ls tests/test_*.py >/dev/null 2>&1; then \
		$(PYTHON) -m pytest tests; \
	else \
		echo "No tests yet (tests/ has no test_*.py files)."; \
	fi

# Placeholder until planner/ has the map UI.
demo:
	@echo "No demo yet: planner/ isn't built."

clean:
	$(RM) -r $(BUILD_DIR) $(LIB)
