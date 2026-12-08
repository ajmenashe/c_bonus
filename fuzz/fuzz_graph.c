/*
 * Fuzz harness for the graph loader, graph_load_streams (router/graph.h).
 * Plan: docs/plans/fuzzing.md
 *
 * Input: the text of stops.csv, then a line "----SEGMENTS----", then the text
 * of segments.csv. Without that line, the whole input is stops.csv and
 * segments.csv is empty.
 *
 * Each input is loaded three times:
 *   1. normally, checking every invariant below;
 *   2. again, which must give the same status (determinism);
 *   3. with one allocation, chosen from a hash of the input, made to fail,
 *      which must give GRAPH_ERR_NOMEM and leak nothing.
 * Any broken invariant prints what broke and calls abort().
 *
 * Built with -DGRAPH_TEST_ALLOC, so graph.c's malloc/realloc/free go through
 * the counting wrappers here. The harness's own allocations don't.
 *
 * Works with libFuzzer (clang -fsanitize=fuzzer) and with fuzz/driver.c (gcc).
 */

#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../router/graph.h"
#include "fuzz_graph.h"

/* ---------- allocation hooks used by graph.c ---------- */

static long g_alloc_calls = 0;    /* malloc/realloc calls since the last reset */
static long g_fail_at = 0;        /* fail this call (1-based); 0 = never */
static long g_outstanding = 0;    /* live blocks */

void *test_malloc (size_t size);
void *test_realloc (void *ptr, size_t size);
void test_free (void *ptr);

void *test_malloc (size_t size)
{
    if (++g_alloc_calls == g_fail_at)
    {
        return NULL;
    }
    void *p = malloc (size);
    if (p != NULL)
    {
        g_outstanding++;
    }
    return p;
}

void *test_realloc (void *ptr, size_t size)
{
    if (++g_alloc_calls == g_fail_at)
    {
        return NULL;
    }
    void *p = realloc (ptr, size);
    if (p != NULL && ptr == NULL)
    {
        g_outstanding++;
    }
    return p;
}

void test_free (void *ptr)
{
    if (ptr != NULL)
    {
        g_outstanding--;
    }
    free (ptr);
}

/* ---------- checks ---------- */

GraphStatus fuzz_graph_last_status = GRAPH_OK;
long fuzz_graph_last_line = 0;
static long g_load_line = 0;      /* err.line of the last load; 0 on success */

static void broken (const char *what, long line)
{
    fprintf (stderr, "fuzz_graph.c:%ld: invariant broken: %s\n", line, what);
    abort ();
}

#define REQUIRE(cond) do { if (!(cond)) broken (#cond, (long) __LINE__); } while (0)

static const char STOPS_NAME[] = "stops.csv";
static const char SEGS_NAME[] = "segments.csv";

/* An address *out must never be left holding after a failed load. */
static int g_sentinel;
#define SENTINEL ((Graph *) (void *) &g_sentinel)

static void check_graph (const Graph *g)
{
    int n = graph_num_stops (g);
    REQUIRE (n >= GRAPH_MIN_STOPS && n <= GRAPH_MAX_STOPS);
    for (int i = 0; i < n; i++)
    {
        const Stop *s = graph_stop (g, i);
        REQUIRE (s != NULL);
        size_t len = strnlen (s->name, sizeof s->name);
        REQUIRE (len >= 1 && len <= GRAPH_STOP_NAME_MAX);
        REQUIRE (isfinite (s->lat) && s->lat >= -90.0 && s->lat <= 90.0);
        REQUIRE (isfinite (s->lon) && s->lon >= -180.0 && s->lon <= 180.0);
    }
    REQUIRE (graph_stop (g, -1) == NULL);
    REQUIRE (graph_stop (g, n) == NULL);

    int m = graph_num_edges (g);
    REQUIRE (m >= GRAPH_MIN_SEGMENTS && m <= GRAPH_MAX_SEGMENTS);
    for (int i = 0; i < m; i++)
    {
        const Edge *e = graph_edge (g, i);
        REQUIRE (e != NULL);
        REQUIRE (e->from >= 0 && e->from < n);
        REQUIRE (e->to >= 0 && e->to < n);
        REQUIRE (e->from != e->to);
        REQUIRE (e->direction == 0 || e->direction == 1);
        size_t len = strnlen (e->line.name, sizeof e->line.name);
        REQUIRE (len >= 1 && len < sizeof e->line.name);
        REQUIRE (e->line.distance >= 0 && e->line.distance <= 100000);
        REQUIRE (e->line.duration >= 1 && e->line.duration <= 7200);
        REQUIRE (e->line.frequency >= 1 && e->line.frequency <= 1440);
    }
    REQUIRE (graph_edge (g, -1) == NULL);
    REQUIRE (graph_edge (g, m) == NULL);

    long total = 0;
    for (int stop = 0; stop < n; stop++)
    {
        int count = -1;
        const int *out = graph_out_edges (g, stop, &count);
        REQUIRE (count >= 0 && count <= m);
        REQUIRE (count == 0 || out != NULL);
        for (int k = 0; k < count; k++)
        {
            REQUIRE (out[k] >= 0 && out[k] < m);
            REQUIRE (graph_edge (g, out[k])->from == stop);
            REQUIRE (k == 0 || out[k] > out[k - 1]);     /* file order */
        }
        total += count;
    }
    REQUIRE (total == m);
    int count = -1;
    REQUIRE (graph_out_edges (g, n, &count) == NULL || count == 0);
}

static void check_error (GraphStatus status, const GraphError *err)
{
    REQUIRE (err->status == status);
    REQUIRE (err->line >= 0);
    REQUIRE (memchr (err->message, '\0', sizeof err->message) != NULL);
    REQUIRE (err->message[0] != '\0');
    /* "<file>:<line>: ..." for an error on a line, "<file>: ..." for one in a
     * file but on no line, and no prefix at all (line 0) for one in neither,
     * such as running out of memory after both files were read. */
    int from_stops = strncmp (err->message, STOPS_NAME, strlen (STOPS_NAME)) == 0;
    int from_segs = strncmp (err->message, SEGS_NAME, strlen (SEGS_NAME)) == 0;
    if (!from_stops && !from_segs)
    {
        REQUIRE (err->line == 0);
    }
    else if (err->line > 0)
    {
        char prefix[64];
        snprintf (prefix, sizeof prefix, "%s:%ld: ", from_stops ? STOPS_NAME : SEGS_NAME,
                  err->line);
        REQUIRE (strncmp (err->message, prefix, strlen (prefix)) == 0);
    }
}

/* ---------- one load ---------- */

/* A read-only stream over an exact-size heap copy of data[0..len), so ASan
 * sees any read past the input. *copy must be freed after fclose. */
static FILE *open_input (const uint8_t *data, size_t len, char **copy)
{
    *copy = NULL;
    if (len == 0)
    {
        return fopen ("/dev/null", "r");     /* fmemopen may refuse size 0 */
    }
    *copy = malloc (len);
    if (*copy == NULL)
    {
        return NULL;
    }
    memcpy (*copy, data, len);
    return fmemopen (*copy, len, "r");
}

/* Loads once with g_fail_at = fail_at; checks everything; returns the status.
 * *calls gets the number of malloc/realloc calls the loader made. */
static GraphStatus load_once (const uint8_t *stops, size_t stops_len,
                              const uint8_t *segs, size_t segs_len,
                              long fail_at, long *calls)
{
    char *stops_copy, *segs_copy;
    FILE *fs = open_input (stops, stops_len, &stops_copy);
    FILE *fg = open_input (segs, segs_len, &segs_copy);
    if (fs == NULL || fg == NULL)
    {
        perror ("fuzz_graph: opening the input");
        abort ();
    }

    g_alloc_calls = 0;
    g_fail_at = fail_at;
    g_outstanding = 0;

    Graph *g = SENTINEL;
    GraphError err;
    memset (&err, 0x5a, sizeof err);     /* must be overwritten on error */
    GraphStatus status = graph_load_streams (fs, STOPS_NAME, fg, SEGS_NAME, &g, &err);
    *calls = g_alloc_calls;
    g_load_line = 0;

    REQUIRE ((int) status >= (int) GRAPH_OK && (int) status <= (int) GRAPH_ERR_TOO_MANY_ROWS);
    REQUIRE (status != GRAPH_ERR_NULL);
    if (status == GRAPH_OK)
    {
        REQUIRE (g != NULL && g != SENTINEL);
        check_graph (g);
        graph_free (g);
    }
    else
    {
        REQUIRE (g == NULL);
        check_error (status, &err);
        g_load_line = err.line;
    }
    REQUIRE (g_outstanding == 0);        /* nothing leaked, either way */
    g_fail_at = 0;

    fclose (fs);
    fclose (fg);
    free (stops_copy);
    free (segs_copy);
    return status;
}

/* ---------- entry point ---------- */

static const char SEPARATOR[] = "----SEGMENTS----\n";

int LLVMFuzzerTestOneInput (const uint8_t *data, size_t size)
{
    const uint8_t *stops = data, *segs = data + size;
    size_t stops_len = size, segs_len = 0;
    size_t sep_len = sizeof SEPARATOR - 1;
    for (size_t i = 0; i + sep_len <= size; i++)
    {
        if ((i == 0 || data[i - 1] == '\n') && memcmp (data + i, SEPARATOR, sep_len) == 0)
        {
            stops_len = i;
            segs = data + i + sep_len;
            segs_len = size - i - sep_len;
            break;
        }
    }

    long calls = 0, calls_again = 0, unused = 0;
    GraphStatus status = load_once (stops, stops_len, segs, segs_len, 0, &calls);
    long line = g_load_line;
    GraphStatus again = load_once (stops, stops_len, segs, segs_len, 0, &calls_again);
    REQUIRE (again == status);
    REQUIRE (calls_again == calls);

    if (calls > 0)
    {
        uint64_t h = 1469598103934665603ULL;          /* FNV-1a */
        for (size_t i = 0; i < size; i++)
        {
            h = (h ^ data[i]) * 1099511628211ULL;
        }
        long fail_at = 1 + (long) (h % (uint64_t) calls);
        GraphStatus oom = load_once (stops, stops_len, segs, segs_len, fail_at, &unused);
        REQUIRE (oom == GRAPH_ERR_NOMEM);
    }

    fuzz_graph_last_status = status;
    fuzz_graph_last_line = line;
    return 0;
}
