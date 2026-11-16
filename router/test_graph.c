/*
 * Standalone test for router/graph.c. Build and run: make router-graph-test
 *   test_graph <stops.csv> <segments.csv> <case dir>
 * The case dir must exist; broken input files are written there at run time.
 * Built with -DGRAPH_TEST_ALLOC so allocations in graph.c are counted and can
 * be made to fail. Exits 0 only if every check passes.
 */

#include "graph.h"

#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond)                                                    \
    do                                                                 \
    {                                                                  \
        g_checks++;                                                    \
        if (!(cond))                                                   \
        {                                                              \
            g_failures++;                                              \
            fprintf (stderr, "%s:%d: CHECK failed: %s\n",              \
                     __FILE__, __LINE__, #cond);                       \
        }                                                              \
    } while (0)

/* ---------- allocation hooks used by graph.c ---------- */

static long g_alloc_calls = 0;     /* malloc/realloc calls so far */
static long g_fail_at = 0;         /* fail this call (1-based); 0 = never */
static long g_outstanding = 0;     /* live blocks */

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

/* ---------- helpers ---------- */

static char g_stops_path[1024];
static char g_segs_path[1024];

static int write_file (const char *path, const char *data, size_t len)
{
    FILE *fp = fopen (path, "wb");
    if (fp == NULL)
    {
        fprintf (stderr, "can't write %s\n", path);
        return 0;
    }
    size_t written = fwrite (data, 1, len, fp);
    int ok = (fclose (fp) == 0) && written == len;
    return ok;
}

#define HS "stop_id,name,lat,lon\n"
#define HG "line,direction,from_stop_id,to_stop_id,distance_m,duration_s,frequency_min\n"

/* A small valid network: 3 stops, one line with 2 hops. */
static const char BASE_STOPS[] =
    HS "0,Alpha,31.5,35.1\n1,Beta,31.6,35.2\n2,Gamma,-31.7,-35.3\n";
static const char BASE_SEGS[] =
    HG "a1,0,0,1,500,60,10\na1,0,1,2,700,90,10\n";

/* Loads the two case files. Checks status, line and that the message starts
 * with "<path of the bad file>:<line>: ". bad_file: 0 = stops, 1 = segments. */
static void run_case (const char *label,
                      const char *stops, size_t stops_len,
                      const char *segs, size_t segs_len,
                      GraphStatus want, long want_line, int bad_file)
{
    g_checks++;
    if (!write_file (g_stops_path, stops, stops_len)
        || !write_file (g_segs_path, segs, segs_len))
    {
        g_failures++;
        return;
    }
    Graph *g = (Graph *) 1;
    GraphError err;
    GraphStatus st = graph_load (g_stops_path, g_segs_path, &g, &err);

    int ok = (st == want) && (err.status == want);
    if (want == GRAPH_OK)
    {
        ok = ok && g != NULL;
    }
    else
    {
        char prefix[1200];
        snprintf (prefix, sizeof prefix, "%s:%ld: ",
                  bad_file ? g_segs_path : g_stops_path, want_line);
        ok = ok && g == NULL && err.line == want_line
             && strncmp (err.message, prefix, strlen (prefix)) == 0;
    }
    if (!ok)
    {
        g_failures++;
        fprintf (stderr, "case \"%s\": want %s line %ld, got %s line %ld: %s\n",
                 label, graph_status_str (want), want_line, graph_status_str (st),
                 err.line, err.message);
    }
    graph_free (g == (Graph *) 1 ? NULL : g);
    if (g_outstanding != 0)
    {
        g_failures++;
        fprintf (stderr, "case \"%s\": %ld blocks leaked\n", label, g_outstanding);
        g_outstanding = 0;
    }
}

/* Valid segments that only use stops 0 and 1, for stops cases with 2 stops. */
static const char TWO_STOP_SEGS[] =
    HG "a1,0,0,1,500,60,10\na1,0,1,0,700,90,10\n";

/* Broken stops.csv (string), valid segments. */
static void stops_case (const char *label, const char *stops, GraphStatus want, long line)
{
    run_case (label, stops, strlen (stops), TWO_STOP_SEGS, strlen (TWO_STOP_SEGS),
              want, line, 0);
}

/* Valid stops, broken segments.csv (string). */
static void segs_case (const char *label, const char *segs, GraphStatus want, long line)
{
    run_case (label, BASE_STOPS, strlen (BASE_STOPS), segs, strlen (segs), want, line, 1);
}

/* ---------- real data ---------- */

static void test_real_data (const char *stops_path, const char *segs_path)
{
    Graph *g = NULL;
    GraphError err;
    GraphStatus st = graph_load (stops_path, segs_path, &g, &err);
    CHECK (st == GRAPH_OK);
    if (st != GRAPH_OK)
    {
        fprintf (stderr, "real data: %s: %s\n", graph_status_str (st), err.message);
        return;
    }
    CHECK (graph_num_stops (g) == 24);
    CHECK (graph_num_edges (g) == 54);

    const Stop *s0 = graph_stop (g, 0);
    CHECK (s0 != NULL && strcmp (s0->name, "Safra Campus/University Entry Terminal") == 0);
    CHECK (s0 != NULL && s0->lat > 31.77864 && s0->lat < 31.77866);
    CHECK (s0 != NULL && s0->lon > 35.197600 && s0->lon < 35.197602);

    const Edge *e0 = graph_edge (g, 0);
    CHECK (e0 != NULL && strcmp (e0->line.name, "42") == 0 && e0->direction == 0);
    CHECK (e0 != NULL && e0->from == 0 && e0->to == 1);
    CHECK (e0 != NULL && e0->line.distance == 701 && e0->line.duration == 240
           && e0->line.frequency == 20);

    int total = 0;
    for (int v = 0; v < graph_num_stops (g); v++)
    {
        int count = -1;
        const int *out = graph_out_edges (g, v, &count);
        CHECK (count >= 0);
        for (int i = 0; i < count; i++)
        {
            const Edge *e = graph_edge (g, out[i]);
            CHECK (e != NULL && e->from == v);
            if (i > 0)
            {
                CHECK (out[i] > out[i - 1]);   /* file order */
            }
        }
        total += count;
    }
    CHECK (total == 54);

    int count = -1;
    CHECK (graph_stop (g, -1) == NULL && graph_stop (g, 24) == NULL);
    CHECK (graph_edge (g, -1) == NULL && graph_edge (g, 54) == NULL);
    CHECK (graph_out_edges (g, 24, &count) == NULL && count == 0);
    graph_free (g);
    CHECK (g_outstanding == 0);
}

/* Every allocation in turn fails: the load must report NOMEM and leak nothing. */
static void test_alloc_failures (const char *stops_path, const char *segs_path)
{
    long k;
    for (k = 1; k < 10000; k++)
    {
        g_alloc_calls = 0;
        g_fail_at = k;
        Graph *g = (Graph *) 1;
        GraphError err;
        GraphStatus st = graph_load (stops_path, segs_path, &g, &err);
        if (st == GRAPH_OK)
        {
            graph_free (g);
            CHECK (g_outstanding == 0);
            break;
        }
        CHECK (st == GRAPH_ERR_NOMEM);
        CHECK (g == NULL);
        CHECK (g_outstanding == 0);
        g_outstanding = 0;
    }
    g_fail_at = 0;
    CHECK (k > 1);         /* at least one failure was injected */
    CHECK (k < 10000);     /* and the load succeeded in the end */
    printf ("allocation failures injected: %ld\n", k - 1);
}

/* ---------- broken files ---------- */

static void test_line_reader (void)
{
    char big[2048];
    /* 4th line "2,Gamma,<lat padded with leading zeros>,0" of exactly n bytes. */
    for (int n = GRAPH_MAX_LINE; n <= GRAPH_MAX_LINE + 1; n++)
    {
        const char *prefix = HS "0,Alpha,1,1\n1,Beta,1,1\n2,Gamma,";
        size_t used = strlen (prefix);
        memcpy (big, prefix, used);
        size_t lat_len = (size_t) n - strlen ("2,Gamma,") - strlen (",0");
        memset (big + used, '0', lat_len - 1);
        big[used + lat_len - 1] = '5';
        used += lat_len;
        memcpy (big + used, ",0\n", 4);
        stops_case (n == GRAPH_MAX_LINE ? "line of max length" : "line too long", big,
                    n == GRAPH_MAX_LINE ? GRAPH_OK : GRAPH_ERR_LINE_TOO_LONG, 4);
    }

    static const char nul[] = HS "0,Al\0pha,1,1\n1,Beta,1,1\n";
    run_case ("NUL byte", nul, sizeof nul - 1, BASE_SEGS, strlen (BASE_SEGS),
              GRAPH_ERR_BAD_BYTE, 2, 0);
    stops_case ("lone CR", HS "0,Al\rpha,1,1\n1,Beta,1,1\n", GRAPH_ERR_BAD_BYTE, 2);
    stops_case ("CR at EOF", HS "0,Alpha,1,1\n1,Beta,1,1\r", GRAPH_ERR_BAD_BYTE, 3);
    stops_case ("CR CR LF", HS "0,Alpha,1,1\r\r\n1,Beta,1,1\n", GRAPH_ERR_BAD_BYTE, 2);
    stops_case ("blank line in middle", HS "0,Alpha,1,1\n\n1,Beta,1,1\n",
                GRAPH_ERR_BLANK_LINE, 3);
    stops_case ("trailing blank line", HS "0,Alpha,1,1\n1,Beta,1,1\n\n",
                GRAPH_ERR_BLANK_LINE, 4);
    stops_case ("blank CRLF line", HS "0,Alpha,1,1\r\n\r\n1,Beta,1,1\n",
                GRAPH_ERR_BLANK_LINE, 3);
    stops_case ("empty file", "", GRAPH_ERR_HEADER, 1);
    segs_case ("empty segments file", "", GRAPH_ERR_HEADER, 1);

    stops_case ("all CRLF",
                "stop_id,name,lat,lon\r\n0,Alpha,1,1\r\n1,Beta,1,1\r\n", GRAPH_OK, 0);
    stops_case ("mixed LF and CRLF",
                "stop_id,name,lat,lon\r\n0,Alpha,1,1\n1,Beta,1,1\r\n", GRAPH_OK, 0);
    stops_case ("no final newline", HS "0,Alpha,1,1\n1,Beta,1,1", GRAPH_OK, 0);
    segs_case ("segments CRLF, no final newline",
               "line,direction,from_stop_id,to_stop_id,distance_m,duration_s,frequency_min\r\n"
               "a1,0,0,1,500,60,10\r\na1,0,1,2,700,90,10", GRAPH_OK, 0);
}

static void test_header_and_fields (void)
{
    stops_case ("wrong header", "stop_id,name,lat,lng\n0,A,1,1\n1,B,1,1\n",
                GRAPH_ERR_HEADER, 1);
    stops_case ("header with space", "stop_id, name,lat,lon\n0,A,1,1\n1,B,1,1\n",
                GRAPH_ERR_HEADER, 1);
    stops_case ("BOM", "\xEF\xBB\xBF" HS "0,A,1,1\n1,B,1,1\n", GRAPH_ERR_HEADER, 1);
    stops_case ("header only", HS, GRAPH_ERR_TOO_FEW_ROWS, 1);
    segs_case ("segments header wrong", "line,dir\n", GRAPH_ERR_HEADER, 1);

    stops_case ("3 fields", HS "0,Alpha,1\n1,Beta,1,1\n", GRAPH_ERR_FIELD_COUNT, 2);
    stops_case ("5 fields", HS "0,Alpha,1,1\n1,Beta,1,1,1\n", GRAPH_ERR_FIELD_COUNT, 3);
    segs_case ("8 fields", HG "a1,0,0,1,500,60,10,1\n", GRAPH_ERR_FIELD_COUNT, 2);
    segs_case ("6 fields", HG "a1,0,0,1,500,60\n", GRAPH_ERR_FIELD_COUNT, 2);
    stops_case ("empty name", HS "0,,1,1\n1,Beta,1,1\n", GRAPH_ERR_STOP_NAME, 2);
    stops_case ("empty lat", HS "0,A,,1\n1,Beta,1,1\n", GRAPH_ERR_NOT_DECIMAL, 2);
    segs_case ("empty direction", HG "a1,,0,1,500,60,10\n", GRAPH_ERR_NOT_INTEGER, 2);
}

static void test_integers (void)
{
    stops_case ("negative stop_id", HS "-0,A,1,1\n1,B,1,1\n", GRAPH_ERR_NOT_INTEGER, 2);
    segs_case ("distance 1.0", HG "a1,0,0,1,1.0,60,10\n", GRAPH_ERR_NOT_INTEGER, 2);
    segs_case ("leading space", HG "a1,0,0,1, 1,60,10\n", GRAPH_ERR_NOT_INTEGER, 2);
    segs_case ("trailing space", HG "a1,0,0,1,1 ,60,10\n", GRAPH_ERR_NOT_INTEGER, 2);
    segs_case ("plus sign", HG "a1,0,0,1,+1,60,10\n", GRAPH_ERR_NOT_INTEGER, 2);
    segs_case ("-1 duration", HG "a1,0,0,1,1,-1,10\n", GRAPH_ERR_NOT_INTEGER, 2);
    segs_case ("30-digit distance",
               HG "a1,0,0,1,123456789012345678901234567890,60,10\n", GRAPH_ERR_RANGE, 2);
    segs_case ("30-digit stop id",
               HG "a1,0,123456789012345678901234567890,1,1,60,10\n",
               GRAPH_ERR_UNKNOWN_STOP, 2);
    segs_case ("digits then letter", HG "a1,0,0,1,12a,60,10\n", GRAPH_ERR_NOT_INTEGER, 2);
    segs_case ("leading zeros ok", HG "a1,0,0,1,0500,060,010\na1,0,1,2,7,9,10\n",
               GRAPH_OK, 0);
    stops_case ("leading zero stop_id ok", HS "00,A,1,1\n01,B,1,1\n", GRAPH_OK, 0);

    segs_case ("distance 0", HG "a1,0,0,1,0,60,10\n", GRAPH_OK, 0);
    segs_case ("distance 100000", HG "a1,0,0,1,100000,60,10\n", GRAPH_OK, 0);
    segs_case ("distance 100001", HG "a1,0,0,1,100001,60,10\n", GRAPH_ERR_RANGE, 2);
    segs_case ("duration 0", HG "a1,0,0,1,1,0,10\n", GRAPH_ERR_RANGE, 2);
    segs_case ("duration 1", HG "a1,0,0,1,1,1,10\n", GRAPH_OK, 0);
    segs_case ("duration 7200", HG "a1,0,0,1,1,7200,10\n", GRAPH_OK, 0);
    segs_case ("duration 7201", HG "a1,0,0,1,1,7201,10\n", GRAPH_ERR_RANGE, 2);
    segs_case ("frequency 0", HG "a1,0,0,1,1,1,0\n", GRAPH_ERR_RANGE, 2);
    segs_case ("frequency 1", HG "a1,0,0,1,1,1,1\n", GRAPH_OK, 0);
    segs_case ("frequency 1440", HG "a1,0,0,1,1,1,1440\n", GRAPH_OK, 0);
    segs_case ("frequency 1441", HG "a1,0,0,1,1,1,1441\n", GRAPH_ERR_RANGE, 2);
    segs_case ("direction 1", HG "a1,1,0,1,1,1,1\n", GRAPH_OK, 0);
    segs_case ("direction 2", HG "a1,2,0,1,1,1,1\n", GRAPH_ERR_RANGE, 2);
}

static void test_decimals (void)
{
    static const char *const bad[] = { "1e5", ".5", "5.", "nan", "inf", "+1", "-",
                                       "1.2.3", "1,5", "0x10", " 1", "1 " };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        char buf[128];
        snprintf (buf, sizeof buf, HS "0,A,%s,1\n1,B,1,1\n", bad[i]);
        /* "1,5" splits into an extra field. */
        GraphStatus want = strchr (bad[i], ',') ? GRAPH_ERR_FIELD_COUNT
                                                : GRAPH_ERR_NOT_DECIMAL;
        stops_case (bad[i], buf, want, 2);
    }
    stops_case ("lat 90 and -90", HS "0,A,90,1\n1,B,-90.0,1\n", GRAPH_OK, 0);
    stops_case ("lon 180 and -180", HS "0,A,1,180.000\n1,B,1,-180\n", GRAPH_OK, 0);
    stops_case ("-0 ok", HS "0,A,-0,-0.0\n1,B,1,1\n", GRAPH_OK, 0);
    stops_case ("lat 90.0001", HS "0,A,90.0001,1\n1,B,1,1\n", GRAPH_ERR_RANGE, 2);
    stops_case ("lat -90.5", HS "0,A,1,1\n1,B,-90.5,1\n", GRAPH_ERR_RANGE, 3);
    stops_case ("lon 180.1", HS "0,A,1,180.1\n1,B,1,1\n", GRAPH_ERR_RANGE, 2);
    stops_case ("lon -181", HS "0,A,1,-181\n1,B,1,1\n", GRAPH_ERR_RANGE, 2);
}

static void test_stops_rules (void)
{
    stops_case ("stop_id gap", HS "0,A,1,1\n2,B,1,1\n", GRAPH_ERR_STOP_ID_ORDER, 3);
    stops_case ("ids out of order", HS "1,A,1,1\n0,B,1,1\n", GRAPH_ERR_STOP_ID_ORDER, 2);
    stops_case ("ids start at 1", HS "1,A,1,1\n2,B,1,1\n", GRAPH_ERR_STOP_ID_ORDER, 2);
    stops_case ("duplicate id", HS "0,A,1,1\n0,B,1,1\n", GRAPH_ERR_STOP_ID_ORDER, 3);
    stops_case ("huge stop_id", HS "0,A,1,1\n99999999999999999999,B,1,1\n",
                GRAPH_ERR_STOP_ID_ORDER, 3);

    char buf[256];
    char name[80];
    memset (name, 'x', 65);
    name[64] = '\0';
    snprintf (buf, sizeof buf, HS "0,%s,1,1\n1,B,1,1\n", name);
    stops_case ("name of 64 bytes", buf, GRAPH_OK, 0);
    name[64] = 'x';
    name[65] = '\0';
    snprintf (buf, sizeof buf, HS "0,%s,1,1\n1,B,1,1\n", name);
    stops_case ("name of 65 bytes", buf, GRAPH_ERR_STOP_NAME, 2);

    stops_case ("double quote", HS "0,A\"b,1,1\n1,B,1,1\n", GRAPH_ERR_STOP_NAME, 2);
    stops_case ("single quote", HS "0,A,1,1\n1,B'c,1,1\n", GRAPH_ERR_STOP_NAME, 3);
    stops_case ("DEL byte", HS "0,A\x7f,1,1\n1,B,1,1\n", GRAPH_ERR_STOP_NAME, 2);
    stops_case ("tab", HS "0,A\tb,1,1\n1,B,1,1\n", GRAPH_ERR_STOP_NAME, 2);
    stops_case ("UTF-8 byte", HS "0,Caf\xc3\xa9,1,1\n1,B,1,1\n", GRAPH_ERR_STOP_NAME, 2);
    stops_case ("spaces and punctuation ok", HS "0, A/B (c) - d.e ,1,1\n1,B,1,1\n",
                GRAPH_OK, 0);
    stops_case ("1 stop", HS "0,A,1,1\n", GRAPH_ERR_TOO_FEW_ROWS, 2);
}

static void test_segments_rules (void)
{
    segs_case ("upper-case line", HG "A1,0,0,1,1,1,1\n", GRAPH_ERR_LINE_NAME, 2);
    segs_case ("line with dash", HG "a-1,0,0,1,1,1,1\n", GRAPH_ERR_LINE_NAME, 2);
    segs_case ("empty line", HG ",0,0,1,1,1,1\n", GRAPH_ERR_LINE_NAME, 2);
    segs_case ("20-byte line ok", HG "abcdefghij0123456789,0,0,1,1,1,1\n", GRAPH_OK, 0);
    segs_case ("21-byte line", HG "abcdefghij0123456789x,0,0,1,1,1,1\n",
               GRAPH_ERR_LINE_NAME, 2);
    segs_case ("unknown to stop", HG "a1,0,0,3,1,1,1\n", GRAPH_ERR_UNKNOWN_STOP, 2);
    segs_case ("unknown stop on 2nd row", HG "a1,0,1,2,1,1,1\na1,0,2,3,1,1,1\n",
               GRAPH_ERR_UNKNOWN_STOP, 3);
    segs_case ("from == to", HG "a1,0,1,1,1,1,1\n", GRAPH_ERR_SAME_STOP, 2);
    segs_case ("broken chain", HG "a1,0,0,1,1,1,1\na1,0,2,0,1,1,1\n", GRAPH_ERR_CHAIN, 3);
    segs_case ("chain ok across groups", HG "a1,0,0,1,1,1,1\nb2,0,2,0,1,1,1\n",
               GRAPH_OK, 0);
    segs_case ("frequency change", HG "a1,0,0,1,1,1,10\na1,0,1,2,1,1,11\n",
               GRAPH_ERR_FREQUENCY, 3);
    segs_case ("frequency may differ by direction",
               HG "a1,0,0,1,1,1,10\na1,1,1,0,1,1,12\n", GRAPH_OK, 0);
    segs_case ("not contiguous", HG "a1,0,0,1,1,1,1\nb,0,1,2,1,1,1\na1,0,1,2,1,1,1\n",
               GRAPH_ERR_NOT_CONTIGUOUS, 4);
    segs_case ("direction not contiguous",
               HG "a1,0,0,1,1,1,1\na1,1,1,0,1,1,1\na1,0,2,0,1,1,1\n",
               GRAPH_ERR_NOT_CONTIGUOUS, 4);
    segs_case ("lowest reappearance reported",
               HG "a,0,0,1,1,1,1\nb,0,0,1,1,1,1\nc,0,0,1,1,1,1\n"
                  "b,0,0,1,1,1,1\na,0,0,1,1,1,1\n",
               GRAPH_ERR_NOT_CONTIGUOUS, 5);
    segs_case ("row error beats contiguity",
               HG "a,0,0,1,1,1,1\nb,0,0,1,1,1,1\na,0,0,1,1,1,1\nc,0,2,2,1,1,1\n",
               GRAPH_ERR_SAME_STOP, 5);
    segs_case ("loop line ok", HG "a1,0,0,1,1,1,1\na1,0,1,2,1,1,1\na1,0,2,0,1,1,1\n",
               GRAPH_OK, 0);
    segs_case ("header only", HG, GRAPH_ERR_TOO_FEW_ROWS, 1);

    /* Stop 2 exists in BASE_STOPS but not here. */
    static const char two_stops[] = HS "0,A,1,1\n1,B,1,1\n";
    run_case ("segments refer to missing stop", two_stops, strlen (two_stops),
              BASE_SEGS, strlen (BASE_SEGS), GRAPH_ERR_UNKNOWN_STOP, 3, 1);
    /* Both files broken: the stops error is reported. */
    static const char bad_segs[] = HG "A,0,0,1,1,1,1\n";
    run_case ("stops checked first", HS "0,A,1,1\n", strlen (HS "0,A,1,1\n"),
              bad_segs, strlen (bad_segs), GRAPH_ERR_TOO_FEW_ROWS, 2, 0);
}

/* Writes n stops (0..n-1) to g_stops_path and base segments to g_segs_path. */
static int write_many_stops (int n)
{
    FILE *fp = fopen (g_stops_path, "wb");
    if (fp == NULL)
    {
        return 0;
    }
    fputs (HS, fp);
    for (int i = 0; i < n; i++)
    {
        fprintf (fp, "%d,Stop %d,1.5,2.5\n", i, i);
    }
    return fclose (fp) == 0 && write_file (g_segs_path, BASE_SEGS, strlen (BASE_SEGS));
}

/* Writes n chained segments of one line, alternating 0->1 and 1->0. */
static int write_many_segs (int n)
{
    FILE *fp = fopen (g_segs_path, "wb");
    if (fp == NULL)
    {
        return 0;
    }
    fputs (HG, fp);
    for (int i = 0; i < n; i++)
    {
        fprintf (fp, "a1,0,%d,%d,100,60,10\n", i % 2, (i + 1) % 2);
    }
    return fclose (fp) == 0 && write_file (g_stops_path, BASE_STOPS, strlen (BASE_STOPS));
}

/* want_stops and want_edges are checked only when want is GRAPH_OK. */
static void load_written (const char *label, GraphStatus want, long want_line,
                          int want_stops, int want_edges)
{
    Graph *g = NULL;
    GraphError err;
    GraphStatus st = graph_load (g_stops_path, g_segs_path, &g, &err);
    CHECK (st == want);
    if (st != want)
    {
        fprintf (stderr, "%s: got %s: %s\n", label, graph_status_str (st), err.message);
    }
    if (want == GRAPH_OK)
    {
        CHECK (g != NULL && graph_num_stops (g) == want_stops
               && graph_num_edges (g) == want_edges);
    }
    else
    {
        CHECK (g == NULL && err.line == want_line);
    }
    graph_free (g);
    CHECK (g_outstanding == 0);
}

static void test_size_limits (void)
{
    CHECK (write_many_stops (GRAPH_MAX_STOPS));
    load_written ("10000 stops", GRAPH_OK, 0, GRAPH_MAX_STOPS, 2);   /* BASE_SEGS */
    CHECK (write_many_stops (GRAPH_MAX_STOPS + 1));
    load_written ("10001 stops", GRAPH_ERR_TOO_MANY_ROWS, GRAPH_MAX_STOPS + 2, 0, 0);
    CHECK (write_many_segs (GRAPH_MAX_SEGMENTS));
    load_written ("100000 segments", GRAPH_OK, 0, 3, GRAPH_MAX_SEGMENTS);  /* BASE_STOPS */
    CHECK (write_many_segs (GRAPH_MAX_SEGMENTS + 1));
    load_written ("100001 segments", GRAPH_ERR_TOO_MANY_ROWS, GRAPH_MAX_SEGMENTS + 2, 0, 0);
}

/* Lat/lon parsing must not depend on LC_NUMERIC. Under a comma-decimal
 * locale, strtod would read "31.77865" as 31. Skipped if no such locale. */
static void test_locale (const char *stops_path, const char *segs_path)
{
    static const char *const names[] = { "de_DE.UTF-8", "de_DE", "German_Germany.1252" };
    const char *used = NULL;
    for (size_t i = 0; i < sizeof names / sizeof names[0] && used == NULL; i++)
    {
        if (setlocale (LC_NUMERIC, names[i]) != NULL)
        {
            used = names[i];
        }
    }
    if (used == NULL)
    {
        printf ("locale test skipped (no comma-decimal locale installed)\n");
        return;
    }
    Graph *g = NULL;
    GraphError err;
    GraphStatus st = graph_load (stops_path, segs_path, &g, &err);
    setlocale (LC_NUMERIC, "C");
    CHECK (st == GRAPH_OK);
    const Stop *s0 = graph_stop (g, 0);
    CHECK (s0 != NULL && s0->lat > 31.77864 && s0->lat < 31.77866);
    CHECK (s0 != NULL && s0->lon > 35.197600 && s0->lon < 35.197602);
    graph_free (g);
    CHECK (g_outstanding == 0);
    printf ("locale test ran with %s\n", used);
}

static void test_api (void)
{
    Graph *g = (Graph *) 1;
    GraphError err;
    CHECK (graph_load (NULL, "x", &g, &err) == GRAPH_ERR_NULL && g == NULL);
    CHECK (err.status == GRAPH_ERR_NULL);
    CHECK (graph_load ("x", NULL, &g, NULL) == GRAPH_ERR_NULL);
    CHECK (graph_load ("x", "y", NULL, &err) == GRAPH_ERR_NULL);
    CHECK (graph_load_streams (NULL, "a", stdin, "b", &g, &err) == GRAPH_ERR_NULL);

    char missing[1100];
    snprintf (missing, sizeof missing, "%s.missing", g_stops_path);
    g = (Graph *) 1;
    CHECK (graph_load (missing, g_segs_path, &g, &err) == GRAPH_ERR_IO && g == NULL);
    CHECK (err.line == 0 && strncmp (err.message, missing, strlen (missing)) == 0);

    CHECK (graph_num_stops (NULL) == 0 && graph_num_edges (NULL) == 0);
    CHECK (graph_stop (NULL, 0) == NULL && graph_edge (NULL, 0) == NULL);
    int count = -1;
    CHECK (graph_out_edges (NULL, 0, &count) == NULL && count == 0);
    graph_free (NULL);

    CHECK (strcmp (graph_status_str (GRAPH_OK), "GRAPH_OK") == 0);
    CHECK (strcmp (graph_status_str (GRAPH_ERR_CHAIN), "GRAPH_ERR_CHAIN") == 0);
    CHECK (strcmp (graph_status_str (GRAPH_ERR_TOO_MANY_ROWS), "GRAPH_ERR_TOO_MANY_ROWS") == 0);
    CHECK (g_outstanding == 0);
}

int main (int argc, char **argv)
{
    if (argc != 4)
    {
        fprintf (stderr, "usage: %s <stops.csv> <segments.csv> <case dir>\n", argv[0]);
        return 2;
    }
    int n1 = snprintf (g_stops_path, sizeof g_stops_path, "%s/stops.csv", argv[3]);
    int n2 = snprintf (g_segs_path, sizeof g_segs_path, "%s/segments.csv", argv[3]);
    if (n1 < 0 || (size_t) n1 >= sizeof g_stops_path
        || n2 < 0 || (size_t) n2 >= sizeof g_segs_path)
    {
        fprintf (stderr, "case dir path too long: %s\n", argv[3]);
        return 2;
    }

    test_real_data (argv[1], argv[2]);
    test_alloc_failures (argv[1], argv[2]);
    test_line_reader ();
    test_header_and_fields ();
    test_integers ();
    test_decimals ();
    test_stops_rules ();
    test_segments_rules ();
    test_size_limits ();
    test_locale (argv[1], argv[2]);
    test_api ();

    printf ("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
