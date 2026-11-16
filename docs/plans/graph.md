# Plan: router graph loader (`router/graph.{h,c}`)

Approved by Avi on 2026-11-15. Owner: Avi (`router/`).

Load `data/stops.csv` and `data/segments.csv` (CONTRACT.md Part C, draft from `avi/contract`)
into an adjacency list: stops are nodes, each segment row is an edge. Any contract violation
rejects the load, with a status code for the kind of error and a message naming the file
and the 1-based line number. The loader will be fuzzed, so it has no fixed buffers that
can overflow, a line-length limit, a check on every allocation, and no leaks on any error path.

**Before coding:** Avi merges `avi/contract` and `avi/data-input` into `avi/graph`.
The real-data test needs `data/stops.csv` (24 stops) and `data/segments.csv` (54 rows) from there.

Not touched: `ex2/`, the top-level `Makefile`, `CONTRACT.md` (lines to add are listed at the
end; Avi adds them), `fuzz/` and CI (Albert's).

## Files

| File | Change |
|---|---|
| `router/graph.h` | new: types, status codes, API |
| `router/graph.c` | new: line reader, parsers, validation, CSR build |
| `router/test_graph.c` | new: real data, broken files, allocation-failure injection |
| `router/module.mk` | add `test_graph` build and the `router-graph-test` target; `router-test` runs both tests |
| `AI_LOG.md` | one line after the coding session |

## API (`router/graph.h`)

```c
#include <stdio.h>
#include "../ex2/sort_bus_lines.h"

#define GRAPH_MAX_LINE       512      /* bytes, not counting "\n" or "\r\n" */
#define GRAPH_STOP_NAME_MAX  64
#define GRAPH_MIN_STOPS      2
#define GRAPH_MAX_STOPS      10000
#define GRAPH_MIN_SEGMENTS   1
#define GRAPH_MAX_SEGMENTS   100000

typedef struct Stop { char name[GRAPH_STOP_NAME_MAX + 1]; double lat, lon; } Stop;

typedef struct Edge {
    BusLine line;   /* name = line; distance = metres, duration = seconds,
                       frequency = minutes (not Ex2's km/min) */
    int from, to;   /* stop ids */
    int direction;  /* 0 or 1 */
} Edge;

typedef struct Graph Graph;   /* opaque */

typedef enum GraphStatus {
    GRAPH_OK = 0,
    GRAPH_ERR_NULL,            /* a required pointer argument was NULL */
    GRAPH_ERR_NOMEM,           /* malloc/realloc failed */
    GRAPH_ERR_IO,              /* file can't be opened, or a read error */
    GRAPH_ERR_LINE_TOO_LONG,   /* line longer than GRAPH_MAX_LINE */
    GRAPH_ERR_BAD_BYTE,        /* NUL byte, or '\r' not directly before '\n' */
    GRAPH_ERR_BLANK_LINE,      /* empty line anywhere */
    GRAPH_ERR_HEADER,          /* missing or not exactly the contract header */
    GRAPH_ERR_FIELD_COUNT,     /* wrong number of comma-separated fields */
    GRAPH_ERR_NOT_INTEGER,     /* integer field isn't digits only */
    GRAPH_ERR_NOT_DECIMAL,     /* lat/lon doesn't match the decimal grammar */
    GRAPH_ERR_RANGE,           /* number outside its column's range */
    GRAPH_ERR_STOP_ID_ORDER,   /* stop_id isn't the row index */
    GRAPH_ERR_STOP_NAME,       /* stop name length or characters */
    GRAPH_ERR_LINE_NAME,       /* line name not [a-z0-9]{1,20} */
    GRAPH_ERR_UNKNOWN_STOP,    /* from/to stop id >= number of stops */
    GRAPH_ERR_SAME_STOP,       /* from_stop_id == to_stop_id */
    GRAPH_ERR_CHAIN,           /* from_stop_id != previous row's to_stop_id */
    GRAPH_ERR_FREQUENCY,       /* frequency differs within (line, direction) */
    GRAPH_ERR_NOT_CONTIGUOUS,  /* (line, direction) group appears twice */
    GRAPH_ERR_TOO_FEW_ROWS,
    GRAPH_ERR_TOO_MANY_ROWS
} GraphStatus;

typedef struct GraphError {
    GraphStatus status;
    long line;           /* 1-based (header = 1); 0 if not tied to a line */
    char message[256];   /* "segments.csv:12: from_stop_id 99 is not a stop (0..23)" */
} GraphError;

GraphStatus graph_load (const char *stops_path, const char *segments_path,
                        Graph **out, GraphError *err);

/* Same, from open streams; *_name is used in messages. Entry point for a fuzz
 * harness (e.g. fmemopen). Doesn't close the streams. */
GraphStatus graph_load_streams (FILE *stops, const char *stops_name,
                                FILE *segs, const char *segs_name,
                                Graph **out, GraphError *err);

void graph_free (Graph *g);                       /* NULL is a no-op */
const char *graph_status_str (GraphStatus s);     /* short constant name */

int         graph_num_stops (const Graph *g);
const Stop *graph_stop      (const Graph *g, int id);      /* NULL if out of range */
int         graph_num_edges (const Graph *g);
const Edge *graph_edge      (const Graph *g, int i);       /* file order; NULL if out of range */
const int  *graph_out_edges (const Graph *g, int stop, int *count); /* edge indices */
```

- On error, `*out` is NULL, `err` (may be NULL) is filled, and nothing is leaked.
- `err->message` is built with `snprintf`, so a long path is truncated, never overflowed.
  It is always `<file name>:<line>: <what's wrong>`, with the file name as passed in.
- `GRAPH_ERR_NULL` is returned for a NULL path, stream or `out`.

## Internals (`router/graph.c`)

`struct Graph { int n_stops; Stop *stops; int n_edges; Edge *edges; int *adj_start; int *adj_edges; }`:
edges stay in file order (RAPTOR needs ride order). The adjacency list is in CSR form:
the outgoing edge indices of stop `v` are `adj_edges[adj_start[v] .. adj_start[v+1])`.
`adj_start` has `n_stops + 1` entries. Built by counting out-degrees, prefix sums, then filling.

### Line reader

- One `malloc`'d buffer of `GRAPH_MAX_LINE + 1` bytes per file, filled with `getc`.
  The length is checked before every store, so the buffer can't overflow.
- Line end is `\n` or `\r\n`. A `\r` anywhere else (including a lone `\r` at EOF) gives `BAD_BYTE`.
  So does a NUL byte.
- More than `GRAPH_MAX_LINE` bytes gives `LINE_TOO_LONG`, reported as soon as the limit is passed.
- The last line may or may not end with a newline. A line with zero bytes (after removing
  the line end) gives `BLANK_LINE`, including a trailing empty line (`...\n\n`).
- `ferror` gives `GRAPH_ERR_IO`.

### Checks, in the order they run on each row

1. **Row count.** Once a file passes its maximum (10,000 stops / 100,000 segments, not counting
   the header) the load stops with `TOO_MANY_ROWS` at that line. Because of this and the line
   limit, memory stays bounded for any input. At EOF, too few rows gives `TOO_FEW_ROWS`.
   A 0-byte file gives `HEADER` at line 1.
2. **Header**: byte-for-byte equal to the contract header. A UTF-8 BOM fails.
3. **Fields**: split on `,`. Exactly 4 (stops) or 7 (segments), otherwise `FIELD_COUNT`.
4. **Integers**: non-empty `[0-9]+`, else `NOT_INTEGER`. The value is accumulated with a cap
   (stop once it passes the column maximum), so no overflow, and over the cap gives `RANGE`.
   Leading zeros are accepted. Digits are checked before range, so `12a` is `NOT_INTEGER`.
5. **Decimals** (lat, lon): `-?[0-9]+(\.[0-9]+)?`, else `NOT_DECIMAL`. Then `strtod`
   (C locale; the router never calls `setlocale`), then the range check.
6. **stops.csv**:
   - `stop_id` must equal the row index (0-based), else `STOP_ID_ORDER`.
   - The name must be 1–64 bytes, each in 0x20–0x7E and not `,` `"` `'`, else `STOP_NAME`.
   - lat must be in [-90, 90] and lon in [-180, 180], else `RANGE`.
7. **segments.csv** (read after stops, so N is known):
   - `line` must be `[a-z0-9]{1,20}`, else `LINE_NAME`.
   - `direction` must be 0 or 1, else `RANGE`.
   - Both stop ids must be below N, else `UNKNOWN_STOP`. Equal ids give `SAME_STOP`.
   - distance 0–100,000, duration 1–7,200, frequency 1–1,440, else `RANGE`.
   - Same (line, direction) as the previous row: `from` must equal the previous `to` (`CHAIN`),
     and frequency must be the same (`FREQUENCY`).
   - New (line, direction): append `{name, direction, first line}` to a growable group array.
8. **Contiguity** (after the whole file is read): `qsort` the groups by (name, direction, line)
   and compare neighbours. A repeated key gives `NOT_CONTIGUOUS`, reported at the first line where a
   group reappears (the lowest such line over all repeated keys). O(G log G), not O(G²).

The first error found is reported. Row-level errors are found during the read, so they come
before a contiguity error.

### Memory

- Growable arrays (stops, edges, groups) double with `realloc`. A size overflow can't happen
  because the row limits are checked first. The result of every `realloc` goes into a temporary first.
- Each load function has a single `cleanup:` exit that frees the line buffer, the group array and,
  on failure, the partly built graph. `graph_load` closes any file it opened on every path.
- Test-only hook: when compiled with `-DGRAPH_TEST_ALLOC`, `graph.c` maps `malloc`/`realloc`/`free`
  to `test_malloc`/`test_realloc`/`test_free`, which `test_graph.c` defines. Production builds
  don't define it.

## Tests (`router/test_graph.c`)

Same style as `test_heap.c` (`CHECK` macro, exit status 0 only if all pass).
argv: `<stops.csv> <segments.csv> <case dir>`.

1. **Real data**: loads with `GRAPH_OK`, 24 stops and 54 edges. Spot-checks stop 0's name/lat/lon,
   the first edge (`42`, dir 0, 0→1, 701 m, 240 s, 20 min), and that the out-degrees sum to 54.
   Checks that every `graph_out_edges(v)` entry has `from == v`.
2. **Broken files**: written at run time into `build/router/graph_cases/`, from a small valid
   base (3 stops, 2 segments) with one change per case. Each case asserts the exact status code,
   the line number, and that the message starts with the file name. About 40 cases:
   - The line reader: line of 512 bytes accepted and 513 rejected, NUL byte, lone `\r`,
     `\r` at EOF, a blank line in the middle, a trailing blank line, a 0-byte file.
   - Line ends: all `\r\n` accepted, mixed `\n`/`\r\n` accepted, no final newline accepted.
   - Header: wrong header, BOM before the header.
   - Fields: 3, 5 and 8 fields, an empty field.
   - Integers: `-1`, `1.0`, ` 1`, `+1`, a 30-digit value, `007` accepted. Every range limit
     is tested just inside and just outside.
   - Decimals: `1e5`, `.5`, `5.`, `nan`, `+1`, and -90/90/-180/180 accepted
     with the value just past each limit rejected.
   - Stops: stop_id gap, ids out of order, ids starting at 1, names of 0, 64 and 65 bytes,
     `"`, `'` and `\x7f` in a name, 1 stop, 10,000 stops accepted, 10,001 stops.
   - Segments: upper-case line, 21-byte line name, direction 2, unknown stop, from == to,
     broken chain, frequency change mid-group, non-contiguous group (`a,0` `b,0` `a,0`),
     header only (0 segments), 100,001 segments.
   - Calling with a NULL argument, and a missing file (`GRAPH_ERR_IO`).
3. **Allocation-failure injection**: with allocation k set to fail, k = 1, 2, …, load the real
   data until a load succeeds. Every failing load must return `GRAPH_ERR_NOMEM` with `*out == NULL`
   and zero outstanding allocations. After the successful load and `graph_free`, outstanding is 0.
   This shows that every allocation result is checked and that error paths don't leak, without valgrind.

## `router/module.mk`

```make
ROUTER_GRAPH_SRC   := router/graph.c
ROUTER_GRAPH_HDR   := router/graph.h
ROUTER_TEST_GRAPH  := $(ROUTER_BUILD)/test_graph
ALL_TARGETS += $(ROUTER_TEST_GRAPH)
PHONY       += router-graph-test

$(ROUTER_TEST_GRAPH): router/test_graph.c $(ROUTER_GRAPH_SRC) $(ROUTER_GRAPH_HDR) $(EX2_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) -DGRAPH_TEST_ALLOC router/test_graph.c $(ROUTER_GRAPH_SRC) -o $@

router-graph-test: $(ROUTER_TEST_GRAPH)
	./$(ROUTER_TEST_GRAPH) data/stops.csv data/segments.csv $(ROUTER_BUILD)/graph_cases
```

`router-test` gets `router-graph-test` added, so it runs both tests. Everything goes under `build/`, so there's no new
`CLEAN_FILES` entry. Built warning-free with `-Wall -Wextra -Werror -std=c99` (in WSL).

## Lines for Avi to add to CONTRACT.md (Part C, "Rules for both files")

These are decisions the loader already makes; the contract should state them:

- Lines end with `\n` or `\r\n`. A `\r` anywhere else is an error. The last line may omit the line end.
- A line is at most 512 bytes, not counting the line end. Blank lines are not allowed anywhere,
  including at the end of the file.
- A file must not contain NUL bytes or a byte-order mark.
- Integer columns may have leading zeros (`007` is 7).
- Decimal columns (`lat`, `lon`) match `-?[0-9]+(\.[0-9]+)?`: no `+`, no exponent, at least one
  digit on each side of the `.`.
- When a file has several errors, the loader reports the first one found. Row errors are found
  before a non-contiguous (`line`, `direction`) group.

## Out of scope

- The Ex2 validation report (per-route totals). It's a separate step on a loaded graph.
- The fuzz harness and CI (Albert's). `graph_load_streams` is the entry point for them.