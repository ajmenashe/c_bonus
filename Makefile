# Top-level build for c_bonus.
#   make all    build all C code
#   make test   run all tests
#   make demo   run the demo
#   make clean  remove build output
# Each folder adds its own targets (e.g. make binding, make viz-demo) in its module.mk.
# Build output goes in build/ so nothing is ever written into ex2/.
#
# Don't edit this file to add a part. Instead, create <your-folder>/module.mk:
#   - paths are relative to the repo root (visualizer/..., not ...)
#   - add to the shared lists with += only: ALL_TARGETS, PHONY, CLEAN_FILES
#   - prefix your own variables with your folder name (VIZ_..., BINDING_...)
# Changes to this file need all three of us to agree (see CLAUDE.md, rule 10).

CC     = gcc
CFLAGS = -Wall -Wextra -Werror -std=c99
PYTHON ?= python3

BUILD_DIR := build
EX2_SRC   := $(wildcard ex2/*.c)
EX2_HDR   := $(wildcard ex2/*.h)

# Shared lists. Each module.mk adds to them with +=.
ALL_TARGETS := $(BUILD_DIR)/sort_lines
PHONY       :=
CLEAN_FILES := $(BUILD_DIR)

# Must come before the all: line, which reads $(ALL_TARGETS) when it's parsed.
include $(sort $(wildcard */module.mk))

# Without this, the first rule in an included module.mk would become the default goal.
.DEFAULT_GOAL := all

.PHONY: all test demo clean $(PHONY)

all: $(ALL_TARGETS)

# Ex2's program. It's built here because ex2/ can't be edited, so it has no module.mk.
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
	$(RM) -r $(CLEAN_FILES)
