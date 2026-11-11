# Top-level build for c_bonus.
#   make all    build all C code
#   make test   run all tests
#   make demo   run the demo
#   make clean  remove build output
# Build output goes in build/ so nothing is ever written into ex2/.

CC     = gcc
CFLAGS = -Wall -Wextra -Werror -std=c99
PYTHON ?= python3

BUILD_DIR := build
EX2_SRC   := $(wildcard ex2/*.c)
EX2_HDR   := $(wildcard ex2/*.h)

.PHONY: all test demo clean visualizer viz-demo

all: $(BUILD_DIR)/sort_lines visualizer

# Part B visualizer (visualizer/Makefile builds into build/visualizer/).
visualizer:
	$(MAKE) -C visualizer

viz-demo: visualizer
	./$(BUILD_DIR)/visualizer/visualize bubble --fake-base 0x1000

$(BUILD_DIR)/sort_lines: $(EX2_SRC) $(EX2_HDR) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(EX2_SRC) -o $@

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
	$(RM) -r $(BUILD_DIR)
