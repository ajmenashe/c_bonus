# fuzz/: fuzzing the graph loader (Albert). Plan: docs/plans/fuzzing.md
# Included by the top-level Makefile; paths are relative to the repo root.
#   make fuzz-smoke        replay the seeds and regressions, then fuzz for FUZZ_SMOKE_TIME s (CI)
#   make fuzz              fuzz for FUZZ_TIME s (default 600) with seed FUZZ_SEED
#   make fuzz-replay       replay FUZZ_INPUTS (default: seeds and regressions), printing each status
#   make fuzz-libfuzzer    build and run the same harness under clang's libFuzzer
#                          (needs libFuzzer, e.g. Ubuntu's libclang-rt-18-dev)
# None are in ALL_TARGETS: make all stays fast. Crashing inputs go to build/fuzz/crashes/.

FUZZ_BUILD       := $(BUILD_DIR)/fuzz
FUZZ_CRASHES     := $(FUZZ_BUILD)/crashes
FUZZ_DRIVER      := $(FUZZ_BUILD)/driver
FUZZ_LIBFUZZER   := $(FUZZ_BUILD)/fuzz_graph_libfuzzer
FUZZ_SRC         := fuzz/fuzz_graph.c
FUZZ_HDR         := fuzz/fuzz_graph.h
# Named directly: router/module.mk is included after this file, so its variables
# are still empty when these prerequisite lists are read.
FUZZ_GRAPH_SRC   := router/graph.c
FUZZ_GRAPH_HDR   := router/graph.h
FUZZ_DICT        := fuzz/graph.dict
FUZZ_SEEDS       := fuzz/seeds fuzz/regressions
FUZZ_INPUTS      ?= $(FUZZ_SEEDS)
FUZZ_TIME        ?= 600
FUZZ_SMOKE_TIME  ?= 60
FUZZ_SEED        ?= 1
# Same sanitizer flags as viz-asan-test: any ASan or UBSan report is fatal.
# GRAPH_TEST_ALLOC sends graph.c's allocations through fuzz_graph.c's counters.
FUZZ_FLAGS       := -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer \
                    -fno-sanitize-recover=all -DGRAPH_TEST_ALLOC
FUZZ_ENV         := ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 \
                    UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1

PHONY += fuzz fuzz-smoke fuzz-replay fuzz-libfuzzer

$(FUZZ_DRIVER): fuzz/driver.c $(FUZZ_SRC) $(FUZZ_HDR) $(FUZZ_GRAPH_SRC) $(FUZZ_GRAPH_HDR) \
		$(EX2_HDR) | $(FUZZ_CRASHES)
	$(CC) $(CFLAGS) $(FUZZ_FLAGS) fuzz/driver.c $(FUZZ_SRC) $(FUZZ_GRAPH_SRC) -lm -o $@

$(FUZZ_CRASHES):
	mkdir -p $@

fuzz-replay: $(FUZZ_DRIVER)
	$(FUZZ_ENV) ./$(FUZZ_DRIVER) replay -v $(FUZZ_INPUTS)

fuzz-smoke: $(FUZZ_DRIVER)
	$(FUZZ_ENV) ./$(FUZZ_DRIVER) replay $(FUZZ_SEEDS)
	$(FUZZ_ENV) ./$(FUZZ_DRIVER) fuzz -t $(FUZZ_SMOKE_TIME) -s $(FUZZ_SEED) -o $(FUZZ_CRASHES) \
		-d $(FUZZ_DICT) $(FUZZ_SEEDS)

fuzz: $(FUZZ_DRIVER)
	$(FUZZ_ENV) ./$(FUZZ_DRIVER) fuzz -t $(FUZZ_TIME) -s $(FUZZ_SEED) -o $(FUZZ_CRASHES) \
		-d $(FUZZ_DICT) $(FUZZ_SEEDS)

# libFuzzer keeps the inputs it finds in fuzz/corpus/ (git-ignored), starting from the seeds.
$(FUZZ_LIBFUZZER): $(FUZZ_SRC) $(FUZZ_HDR) $(FUZZ_GRAPH_SRC) $(FUZZ_GRAPH_HDR) $(EX2_HDR) \
		| $(FUZZ_CRASHES)
	clang $(CFLAGS) $(FUZZ_FLAGS) -fsanitize=fuzzer $(FUZZ_SRC) $(FUZZ_GRAPH_SRC) -lm -o $@

fuzz-libfuzzer: $(FUZZ_LIBFUZZER)
	mkdir -p fuzz/corpus
	$(FUZZ_ENV) ./$(FUZZ_LIBFUZZER) -max_total_time=$(FUZZ_TIME) -dict=$(FUZZ_DICT) \
		-max_len=4194304 -artifact_prefix=$(FUZZ_CRASHES)/ fuzz/corpus $(FUZZ_SEEDS)
