#ifndef FUZZ_GRAPH_H
#define FUZZ_GRAPH_H

/* The fuzz harness (fuzz_graph.c), for fuzz/driver.c. Plan: docs/plans/fuzzing.md */

#include <stddef.h>
#include <stdint.h>

#include "../router/graph.h"

/* libFuzzer's entry point: loads one input and checks every invariant.
 * Returns 0; calls abort() if anything is wrong. */
int LLVMFuzzerTestOneInput (const uint8_t *data, size_t size);

/* The status of the normal load of the last input (for the driver's stats). */
extern GraphStatus fuzz_graph_last_status;

/* Its error's line number (GraphError.line), or 0 on success. */
extern long fuzz_graph_last_line;

#endif /* FUZZ_GRAPH_H */
