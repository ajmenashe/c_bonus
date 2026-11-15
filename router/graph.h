#ifndef ROUTER_GRAPH_H
#define ROUTER_GRAPH_H

/*
 * Loads data/stops.csv and data/segments.csv (CONTRACT.md Part C) into a
 * directed graph: stops are nodes, each segments.csv row is an edge.
 *
 *     Graph *g;
 *     GraphError err;
 *     if (graph_load ("data/stops.csv", "data/segments.csv", &g, &err) != GRAPH_OK)
 *     {
 *         fprintf (stderr, "%s\n", err.message);   // "segments.csv:12: ..."
 *         return 1;
 *     }
 *     int count;
 *     const int *out = graph_out_edges (g, stop, &count);
 *     for (int i = 0; i < count; i++)
 *     {
 *         const Edge *e = graph_edge (g, out[i]);
 *         ...e->to, e->line.duration...
 *     }
 *     graph_free (g);
 *
 * Any contract violation rejects the whole load. The first error found is
 * reported; row errors come before a non-contiguous (line, direction) group.
 * Besides the contract, the loader also requires:
 *   - lines end in "\n" or "\r\n" (the last one may have no line end);
 *     any other '\r', and any NUL byte, is an error
 *   - at most GRAPH_MAX_LINE bytes per line, not counting the line end
 *   - no blank lines anywhere, including at the end
 *   - integers may have leading zeros; lat/lon match -?[0-9]+(\.[0-9]+)?
 */

#include <stdio.h>

#include "../ex2/sort_bus_lines.h"

#define GRAPH_MAX_LINE      512      /* bytes, not counting "\n" or "\r\n" */
#define GRAPH_STOP_NAME_MAX 64
#define GRAPH_MIN_STOPS     2
#define GRAPH_MAX_STOPS     10000
#define GRAPH_MIN_SEGMENTS  1
#define GRAPH_MAX_SEGMENTS  100000

typedef struct Stop
{
    char name[GRAPH_STOP_NAME_MAX + 1];
    double lat, lon;
} Stop;

typedef struct Edge
{
    /* name = the line; distance in metres, duration in seconds,
     * frequency in minutes (not Ex2's km and minutes). */
    BusLine line;
    int from, to;    /* stop ids */
    int direction;   /* 0 or 1 */
} Edge;

typedef struct Graph Graph;   /* opaque */

typedef enum GraphStatus
{
    GRAPH_OK = 0,
    GRAPH_ERR_NULL,            /* a required pointer argument was NULL */
    GRAPH_ERR_NOMEM,           /* malloc/realloc failed */
    GRAPH_ERR_IO,              /* file can't be opened, or a read error */
    GRAPH_ERR_LINE_TOO_LONG,   /* line longer than GRAPH_MAX_LINE */
    GRAPH_ERR_BAD_BYTE,        /* NUL byte, or '\r' not directly before '\n' */
    GRAPH_ERR_BLANK_LINE,      /* empty line anywhere */
    GRAPH_ERR_HEADER,          /* missing, or not exactly the contract header */
    GRAPH_ERR_FIELD_COUNT,     /* wrong number of comma-separated fields */
    GRAPH_ERR_NOT_INTEGER,     /* integer field isn't digits only */
    GRAPH_ERR_NOT_DECIMAL,     /* lat/lon doesn't match -?[0-9]+(\.[0-9]+)? */
    GRAPH_ERR_RANGE,           /* number outside its column's range */
    GRAPH_ERR_STOP_ID_ORDER,   /* stop_id isn't the row index */
    GRAPH_ERR_STOP_NAME,       /* stop name length or characters */
    GRAPH_ERR_LINE_NAME,       /* line name isn't [a-z0-9]{1,20} */
    GRAPH_ERR_UNKNOWN_STOP,    /* from/to stop id >= number of stops */
    GRAPH_ERR_SAME_STOP,       /* from_stop_id == to_stop_id */
    GRAPH_ERR_CHAIN,           /* from_stop_id != previous row's to_stop_id */
    GRAPH_ERR_FREQUENCY,       /* frequency differs within (line, direction) */
    GRAPH_ERR_NOT_CONTIGUOUS,  /* a (line, direction) group appears twice */
    GRAPH_ERR_TOO_FEW_ROWS,
    GRAPH_ERR_TOO_MANY_ROWS
} GraphStatus;

typedef struct GraphError
{
    GraphStatus status;
    long line;            /* 1-based (header = 1); 0 if not tied to a line */
    char message[256];    /* "<file>:<line>: <what's wrong>", maybe truncated */
} GraphError;

/* Loads both files. On success *out is the graph; on error *out is NULL,
 * err (may be NULL) is filled in, and nothing is leaked. */
GraphStatus graph_load (const char *stops_path, const char *segments_path,
                        Graph **out, GraphError *err);

/* Same, from open streams. The names are used only in messages. Doesn't
 * close the streams. Entry point for a fuzz harness (e.g. fmemopen). */
GraphStatus graph_load_streams (FILE *stops, const char *stops_name,
                                FILE *segs, const char *segs_name,
                                Graph **out, GraphError *err);

/* Frees the graph. NULL is a no-op. */
void graph_free (Graph *g);

/* The enum constant's name, e.g. "GRAPH_ERR_CHAIN". */
const char *graph_status_str (GraphStatus s);

/* Accessors. Each returns 0 or NULL if g is NULL or the index is out of range. */
int graph_num_stops (const Graph *g);
const Stop *graph_stop (const Graph *g, int id);
int graph_num_edges (const Graph *g);
const Edge *graph_edge (const Graph *g, int i);             /* file order */

/* Indices (for graph_edge) of the edges leaving stop, in file order.
 * *count gets their number (0 on a bad argument). */
const int *graph_out_edges (const Graph *g, int stop, int *count);

#endif /* ROUTER_GRAPH_H */