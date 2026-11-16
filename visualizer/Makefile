# Build for the Part B visualizer. Run from the top level with `make`,
# or here with `make -C visualizer`. Output goes in ../build/visualizer/.
# ex2/ is only read (its header gives the exact BusLine layout).

CC     = gcc
CFLAGS = -Wall -Wextra -Werror -std=c99

EX2_DIR   := ../ex2
BUILD_DIR := ../build/visualizer

SRCS := viz_main.c viz_sorts.c viz_render.c viz_input.c
HDRS := viz_events.h viz_sorts.h viz_render.h viz_input.h $(EX2_DIR)/sort_bus_lines.h

.PHONY: all clean

all: $(BUILD_DIR)/visualize

$(BUILD_DIR)/visualize: $(SRCS) $(HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -I$(EX2_DIR) $(SRCS) -o $@

$(BUILD_DIR):
	mkdir -p $@

clean:
	$(RM) -r $(BUILD_DIR)
