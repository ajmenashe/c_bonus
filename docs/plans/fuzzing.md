# Plan: fuzzing the graph loader (Albert)

Approved by Albert on 2026-12-08, with the defaults: no libFuzzer install in the
cloud container, and about 60 s of fuzzing in CI.

## Target

`graph_load_streams` (`router/graph.h`), Avi's CSV loader, the entry point meant
for a fuzz harness. It reads untrusted text, and a bug there is a crash or memory
corruption inside the Python process that loaded `librouter.so`.

## Files (all in `fuzz/`, plus one CI step)

| File | Purpose |
|---|---|
| `fuzz/fuzz_graph.c` | The harness, `LLVMFuzzerTestOneInput`. Splits the input at a `----SEGMENTS----` line into stops and segments, opens each half with `fmemopen` from an exact-size heap copy, and loads it. Built with `-DGRAPH_TEST_ALLOC`, so it counts allocations. Each input runs twice: normally, then with one allocation (chosen from a hash of the input) made to fail. Aborts on any broken invariant (below). |
| `fuzz/driver.c` | A `main` for gcc, so no libFuzzer is needed. Replays files or folders, or fuzzes with a seeded mutator: byte-level (bit flips, insert, delete, `\r`, NUL) and CSV-aware (duplicate, swap or drop a line, put a boundary number in a field, an over-long line). A crashing input is written to `build/fuzz/crashes/` with its seed before the harness runs it. |
| `fuzz/seeds/` | Committed seed inputs: the real `data/` files joined, and small hand-written edge cases. (`fuzz/corpus/` is git-ignored for libFuzzer's own output.) |
| `fuzz/graph.dict` | Dictionary for libFuzzer and the driver: the headers, separators and boundary numbers. |
| `fuzz/module.mk` | `make fuzz-smoke` (seeds, then a fixed-seed run of about 60 s, for CI), `make fuzz FUZZ_TIME=600`, `make fuzz-libfuzzer` (clang, where libFuzzer is installed). None in `ALL_TARGETS`. Flags: the repo's `-Wall -Wextra -Werror -std=c99` plus `-g -fsanitize=address,undefined -fno-sanitize-recover=all`. |
| `.github/workflows/ci.yml` | A "Fuzz smoke (ASan/UBSan)" step running `make fuzz-smoke`. |

## Invariants checked on every input

- Nothing is still allocated after `graph_free` (or after a failed load), including when an allocation was made to fail.
- The status is one of the known `GraphStatus` values. On error, `*out` is NULL, the message is NUL-terminated, starts with the file name given, and the line number is ≥ 0.
- A forced allocation failure gives `GRAPH_ERR_NOMEM` or the same result as the normal run (if the failing call didn't matter).
- On success: 2 to 10,000 stops; every name 1 to 64 bytes; lat in [-90, 90], lon in [-180, 180]; 1 to 100,000 edges; every edge's stops exist and differ, its direction is 0 or 1; each stop's out-edges start at that stop and their counts add up to the number of edges.
- The same input gives the same status twice.

## If it finds a bug

`router/graph.c` is Avi's. Minimise the input, save it to `fuzz/regressions/` (replayed by `fuzz-smoke`), and report it. No change to `router/` without Avi.

## Write-up

README line "Fuzzing of the loader": real numbers from runs actually done. `AI_LOG.md` line.
