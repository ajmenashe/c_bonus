/*
 * Graph loader for stops.csv and segments.csv. See graph.h and
 * docs/plans/graph.md.
 *
 * Memory: every buffer is heap-allocated and every write into one is
 * bounds-checked. Row counts and line length are capped while reading, so
 * memory stays bounded for any input. Each loader has one cleanup path.
 */

#include "graph.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#ifdef GRAPH_TEST_ALLOC
/* Test build: allocations go through counting wrappers in test_graph.c. */
void *test_malloc (size_t size);
void *test_realloc (void *ptr, size_t size);
void test_free (void *ptr);
#define malloc  test_malloc
#define realloc test_realloc
#define free    test_free
#endif

#define STOPS_HEADER    "stop_id,name,lat,lon"
#define SEGMENTS_HEADER \
    "line,direction,from_stop_id,to_stop_id,distance_m,duration_s,frequency_min"
#define STOPS_FIELDS    4
#define SEGMENTS_FIELDS 7
#define MAX_FIELDS      SEGMENTS_FIELDS
#define LINE_NAME_MAX   (NAME_LEN - 1)   /* 20, from Ex2's BusLine */

#define DISTANCE_MAX    100000L
#define DURATION_MIN    1L
#define DURATION_MAX    7200L
#define FREQUENCY_MIN   1L
#define FREQUENCY_MAX   1440L

struct Graph
{
    int n_stops;
    Stop *stops;
    int n_edges;
    Edge *edges;      /* file order */
    int *adj_start;   /* n_stops + 1 offsets into adj_edges */
    int *adj_edges;   /* edge indices, grouped by from stop */
};

/* One (line, direction) group in segments.csv, for the contiguity check. */
typedef struct Group
{
    char name[NAME_LEN];
    int direction;
    long line;        /* line number of the group's first row */
} Group;

typedef struct Reader
{
    FILE *fp;
    const char *name;  /* for messages */
    char *buf;         /* GRAPH_MAX_LINE + 1 bytes, shared by both files */
    size_t len;
    long line_no;      /* number of the last line read; 0 before the first */
} Reader;

/* ---------- errors ---------- */

static GraphStatus set_error (GraphError *err, GraphStatus status,
                              const char *file, long line,
                              const char *fmt, ...)
{
    if (err == NULL)
    {
        return status;
    }
    err->status = status;
    err->line = line;
    err->message[0] = '\0';

    int n;
    if (file == NULL)
    {
        n = 0;
    }
    else if (line > 0)
    {
        n = snprintf (err->message, sizeof err->message, "%s:%ld: ", file, line);
    }
    else
    {
        n = snprintf (err->message, sizeof err->message, "%s: ", file);
    }
    if (n >= 0 && (size_t) n < sizeof err->message)
    {
        va_list ap;
        va_start (ap, fmt);
        vsnprintf (err->message + n, sizeof err->message - (size_t) n, fmt, ap);
        va_end (ap);
    }
    return status;
}

const char *graph_status_str (GraphStatus s)
{
    switch (s)
    {
        case GRAPH_OK: return "GRAPH_OK";
        case GRAPH_ERR_NULL: return "GRAPH_ERR_NULL";
        case GRAPH_ERR_NOMEM: return "GRAPH_ERR_NOMEM";
        case GRAPH_ERR_IO: return "GRAPH_ERR_IO";
        case GRAPH_ERR_LINE_TOO_LONG: return "GRAPH_ERR_LINE_TOO_LONG";
        case GRAPH_ERR_BAD_BYTE: return "GRAPH_ERR_BAD_BYTE";
        case GRAPH_ERR_BLANK_LINE: return "GRAPH_ERR_BLANK_LINE";
        case GRAPH_ERR_HEADER: return "GRAPH_ERR_HEADER";
        case GRAPH_ERR_FIELD_COUNT: return "GRAPH_ERR_FIELD_COUNT";
        case GRAPH_ERR_NOT_INTEGER: return "GRAPH_ERR_NOT_INTEGER";
        case GRAPH_ERR_NOT_DECIMAL: return "GRAPH_ERR_NOT_DECIMAL";
        case GRAPH_ERR_RANGE: return "GRAPH_ERR_RANGE";
        case GRAPH_ERR_STOP_ID_ORDER: return "GRAPH_ERR_STOP_ID_ORDER";
        case GRAPH_ERR_STOP_NAME: return "GRAPH_ERR_STOP_NAME";
        case GRAPH_ERR_LINE_NAME: return "GRAPH_ERR_LINE_NAME";
        case GRAPH_ERR_UNKNOWN_STOP: return "GRAPH_ERR_UNKNOWN_STOP";
        case GRAPH_ERR_SAME_STOP: return "GRAPH_ERR_SAME_STOP";
        case GRAPH_ERR_CHAIN: return "GRAPH_ERR_CHAIN";
        case GRAPH_ERR_FREQUENCY: return "GRAPH_ERR_FREQUENCY";
        case GRAPH_ERR_NOT_CONTIGUOUS: return "GRAPH_ERR_NOT_CONTIGUOUS";
        case GRAPH_ERR_TOO_FEW_ROWS: return "GRAPH_ERR_TOO_FEW_ROWS";
        case GRAPH_ERR_TOO_MANY_ROWS: return "GRAPH_ERR_TOO_MANY_ROWS";
    }
    return "GRAPH_ERR_UNKNOWN";
}

/* ---------- line reader ---------- */

/* Reads the next line into r->buf (NUL-terminated, line end removed).
 * *got is 1 if a line was read, 0 at end of file. */
static GraphStatus read_line (Reader *r, int *got, GraphError *err)
{
    *got = 0;
    r->len = 0;
    int c = getc (r->fp);
    if (c == EOF)
    {
        if (ferror (r->fp))
        {
            return set_error (err, GRAPH_ERR_IO, r->name, r->line_no + 1, "read error");
        }
        return GRAPH_OK;
    }
    r->line_no++;

    for (;;)
    {
        if (c == EOF)
        {
            if (ferror (r->fp))
            {
                return set_error (err, GRAPH_ERR_IO, r->name, r->line_no, "read error");
            }
            break;                      /* last line, no line end */
        }
        if (c == '\n')
        {
            break;
        }
        if (c == '\r')
        {
            int next = getc (r->fp);
            if (next == '\n')
            {
                break;
            }
            if (next == EOF && ferror (r->fp))
            {
                return set_error (err, GRAPH_ERR_IO, r->name, r->line_no, "read error");
            }
            return set_error (err, GRAPH_ERR_BAD_BYTE, r->name, r->line_no,
                              "'\\r' not followed by '\\n'");
        }
        if (c == '\0')
        {
            return set_error (err, GRAPH_ERR_BAD_BYTE, r->name, r->line_no, "NUL byte");
        }
        if (r->len >= GRAPH_MAX_LINE)
        {
            return set_error (err, GRAPH_ERR_LINE_TOO_LONG, r->name, r->line_no,
                              "line longer than %d bytes", GRAPH_MAX_LINE);
        }
        r->buf[r->len++] = (char) c;
        c = getc (r->fp);
    }
    r->buf[r->len] = '\0';
    if (r->len == 0)
    {
        return set_error (err, GRAPH_ERR_BLANK_LINE, r->name, r->line_no, "blank line");
    }
    *got = 1;
    return GRAPH_OK;
}

static GraphStatus read_header (Reader *r, const char *header, GraphError *err)
{
    int got;
    GraphStatus st = read_line (r, &got, err);
    if (st != GRAPH_OK)
    {
        return st;
    }
    if (!got)
    {
        return set_error (err, GRAPH_ERR_HEADER, r->name, 1, "empty file, no header");
    }
    if (strcmp (r->buf, header) != 0)
    {
        return set_error (err, GRAPH_ERR_HEADER, r->name, r->line_no,
                          "header must be exactly \"%s\"", header);
    }
    return GRAPH_OK;
}

/* Splits r->buf in place on ','. Exactly `expected` fields, else an error. */
static GraphStatus split_fields (Reader *r, int expected, char *fields[MAX_FIELDS],
                                 GraphError *err)
{
    int count = 1;
    for (size_t i = 0; i < r->len; i++)
    {
        if (r->buf[i] == ',')
        {
            count++;
        }
    }
    if (count != expected)
    {
        return set_error (err, GRAPH_ERR_FIELD_COUNT, r->name, r->line_no,
                          "%d fields, expected %d", count, expected);
    }
    int k = 0;
    fields[k++] = r->buf;
    for (size_t i = 0; i < r->len; i++)
    {
        if (r->buf[i] == ',')
        {
            r->buf[i] = '\0';
            fields[k++] = r->buf + i + 1;
        }
    }
    return GRAPH_OK;
}

/* ---------- field parsers ---------- */

static int is_digit (char c)
{
    return c >= '0' && c <= '9';
}

typedef enum IntResult { INT_OK, INT_NOT_DIGITS, INT_TOO_BIG } IntResult;

/* Digits only, at least one. Values above max give INT_TOO_BIG without
 * overflowing: accumulation stops once the value passes max. */
static IntResult parse_uint (const char *s, long max, long *out)
{
    if (*s == '\0')
    {
        return INT_NOT_DIGITS;
    }
    long value = 0;
    int too_big = 0;
    for (; *s != '\0'; s++)
    {
        if (!is_digit (*s))
        {
            return INT_NOT_DIGITS;
        }
        if (!too_big)
        {
            value = value * 10 + (*s - '0');
            if (value > max)
            {
                too_big = 1;
            }
        }
    }
    if (too_big)
    {
        return INT_TOO_BIG;
    }
    *out = value;
    return INT_OK;
}

/* Integer column with range [min, max]. */
static GraphStatus int_field (const Reader *r, const char *field, const char *column,
                              long min, long max, long *out, GraphError *err)
{
    long value = 0;
    IntResult res = parse_uint (field, max, &value);
    if (res == INT_NOT_DIGITS)
    {
        return set_error (err, GRAPH_ERR_NOT_INTEGER, r->name, r->line_no,
                          "%s must be digits only", column);
    }
    if (res == INT_TOO_BIG || value < min)
    {
        return set_error (err, GRAPH_ERR_RANGE, r->name, r->line_no,
                          "%s out of range (%ld..%ld)", column, min, max);
    }
    *out = value;
    return GRAPH_OK;
}

/* -?[0-9]+(\.[0-9]+)? */
static int is_decimal (const char *s)
{
    if (*s == '-')
    {
        s++;
    }
    if (!is_digit (*s))
    {
        return 0;
    }
    while (is_digit (*s))
    {
        s++;
    }
    if (*s == '.')
    {
        s++;
        if (!is_digit (*s))
        {
            return 0;
        }
        while (is_digit (*s))
        {
            s++;
        }
    }
    return *s == '\0';
}

/* Value of a string that passed is_decimal. Doesn't use strtod, whose
 * decimal point depends on the locale (LC_NUMERIC). The whole part is read
 * left to right (a huge one becomes inf, which the range check rejects); the
 * fraction right to left, so it stays below 1 for any number of digits.
 * Within about one ulp of strtod's correctly rounded result. */
static double decimal_value (const char *s)
{
    int negative = 0;
    if (*s == '-')
    {
        negative = 1;
        s++;
    }
    double whole = 0.0;
    while (is_digit (*s))
    {
        whole = whole * 10.0 + (*s - '0');
        s++;
    }
    double fraction = 0.0;
    if (*s == '.')
    {
        const char *first = s + 1;
        const char *p = first;
        while (is_digit (*p))
        {
            p++;
        }
        while (p > first)
        {
            p--;
            fraction = (fraction + (*p - '0')) / 10.0;
        }
    }
    double value = whole + fraction;
    return negative ? -value : value;
}

static GraphStatus decimal_field (const Reader *r, const char *field, const char *column,
                                  double limit, double *out, GraphError *err)
{
    if (!is_decimal (field))
    {
        return set_error (err, GRAPH_ERR_NOT_DECIMAL, r->name, r->line_no,
                          "%s must match -?[0-9]+(.[0-9]+)?", column);
    }
    double value = decimal_value (field);
    if (!(value >= -limit && value <= limit))
    {
        return set_error (err, GRAPH_ERR_RANGE, r->name, r->line_no,
                          "%s out of range (%g..%g)", column, -limit, limit);
    }
    *out = value;
    return GRAPH_OK;
}

/* 1..GRAPH_STOP_NAME_MAX bytes of printable ASCII, no '"' or '\''.
 * (',' can't occur: it splits fields.) */
static int is_stop_name (const char *s)
{
    size_t len = strlen (s);
    if (len < 1 || len > GRAPH_STOP_NAME_MAX)
    {
        return 0;
    }
    for (size_t i = 0; i < len; i++)
    {
        unsigned char c = (unsigned char) s[i];
        if (c < 0x20 || c > 0x7E || c == '"' || c == '\'' || c == ',')
        {
            return 0;
        }
    }
    return 1;
}

/* Ex2's name rule: 1..20 bytes of a-z0-9. */
static int is_line_name (const char *s)
{
    size_t len = strlen (s);
    if (len < 1 || len > LINE_NAME_MAX)
    {
        return 0;
    }
    for (size_t i = 0; i < len; i++)
    {
        if (!is_digit (s[i]) && !(s[i] >= 'a' && s[i] <= 'z'))
        {
            return 0;
        }
    }
    return 1;
}

/* ---------- growable arrays ---------- */

/* Doubles *cap (starting at 16) and reallocs *arr. 0 on failure, with *arr
 * and *cap unchanged. Callers cap the element count far below overflow. */
static int grow (void **arr, size_t *cap, size_t elem_size)
{
    size_t new_cap = (*cap == 0) ? 16 : *cap * 2;
    void *p = realloc (*arr, new_cap * elem_size);
    if (p == NULL)
    {
        return 0;
    }
    *arr = p;
    *cap = new_cap;
    return 1;
}

/* ---------- stops.csv ---------- */

static GraphStatus parse_stop_row (Reader *r, int index, Stop *stop, GraphError *err)
{
    char *f[MAX_FIELDS];
    GraphStatus st = split_fields (r, STOPS_FIELDS, f, err);
    if (st != GRAPH_OK)
    {
        return st;
    }

    long id = 0;
    IntResult res = parse_uint (f[0], GRAPH_MAX_STOPS, &id);
    if (res == INT_NOT_DIGITS)
    {
        return set_error (err, GRAPH_ERR_NOT_INTEGER, r->name, r->line_no,
                          "stop_id must be digits only");
    }
    if (res == INT_TOO_BIG || id != index)
    {
        return set_error (err, GRAPH_ERR_STOP_ID_ORDER, r->name, r->line_no,
                          "stop_id must be %d (ids are 0..N-1 in file order)", index);
    }

    if (!is_stop_name (f[1]))
    {
        return set_error (err, GRAPH_ERR_STOP_NAME, r->name, r->line_no,
                          "name must be 1..%d bytes of printable ASCII without '\"' or '''",
                          GRAPH_STOP_NAME_MAX);
    }
    st = decimal_field (r, f[2], "lat", 90.0, &stop->lat, err);
    if (st != GRAPH_OK)
    {
        return st;
    }
    st = decimal_field (r, f[3], "lon", 180.0, &stop->lon, err);
    if (st != GRAPH_OK)
    {
        return st;
    }
    size_t len = strlen (f[1]);
    memcpy (stop->name, f[1], len);
    stop->name[len] = '\0';
    return GRAPH_OK;
}

static GraphStatus load_stops (Reader *r, Graph *g, GraphError *err)
{
    GraphStatus st = read_header (r, STOPS_HEADER, err);
    if (st != GRAPH_OK)
    {
        return st;
    }
    size_t cap = 0;
    for (;;)
    {
        int got;
        st = read_line (r, &got, err);
        if (st != GRAPH_OK)
        {
            return st;
        }
        if (!got)
        {
            break;
        }
        if (g->n_stops >= GRAPH_MAX_STOPS)
        {
            return set_error (err, GRAPH_ERR_TOO_MANY_ROWS, r->name, r->line_no,
                              "more than %d stops", GRAPH_MAX_STOPS);
        }
        if ((size_t) g->n_stops == cap && !grow ((void **) &g->stops, &cap, sizeof (Stop)))
        {
            return set_error (err, GRAPH_ERR_NOMEM, r->name, r->line_no, "out of memory");
        }
        st = parse_stop_row (r, g->n_stops, &g->stops[g->n_stops], err);
        if (st != GRAPH_OK)
        {
            return st;
        }
        g->n_stops++;
    }
    if (g->n_stops < GRAPH_MIN_STOPS)
    {
        return set_error (err, GRAPH_ERR_TOO_FEW_ROWS, r->name, r->line_no,
                          "%d stops, need at least %d", g->n_stops, GRAPH_MIN_STOPS);
    }
    return GRAPH_OK;
}

/* ---------- segments.csv ---------- */

static GraphStatus stop_id_field (const Reader *r, const char *field, const char *column,
                                  int n_stops, int *out, GraphError *err)
{
    long id = 0;
    IntResult res = parse_uint (field, n_stops - 1, &id);
    if (res == INT_NOT_DIGITS)
    {
        return set_error (err, GRAPH_ERR_NOT_INTEGER, r->name, r->line_no,
                          "%s must be digits only", column);
    }
    if (res == INT_TOO_BIG)
    {
        return set_error (err, GRAPH_ERR_UNKNOWN_STOP, r->name, r->line_no,
                          "%s is not a stop (0..%d)", column, n_stops - 1);
    }
    *out = (int) id;
    return GRAPH_OK;
}

static GraphStatus parse_segment_row (Reader *r, int n_stops, Edge *e, GraphError *err)
{
    char *f[MAX_FIELDS];
    GraphStatus st = split_fields (r, SEGMENTS_FIELDS, f, err);
    if (st != GRAPH_OK)
    {
        return st;
    }
    if (!is_line_name (f[0]))
    {
        return set_error (err, GRAPH_ERR_LINE_NAME, r->name, r->line_no,
                          "line must be 1..%d characters of a-z0-9", LINE_NAME_MAX);
    }
    long direction, distance, duration, frequency;
    if ((st = int_field (r, f[1], "direction", 0, 1, &direction, err)) != GRAPH_OK
        || (st = stop_id_field (r, f[2], "from_stop_id", n_stops, &e->from, err)) != GRAPH_OK
        || (st = stop_id_field (r, f[3], "to_stop_id", n_stops, &e->to, err)) != GRAPH_OK)
    {
        return st;
    }
    if (e->from == e->to)
    {
        return set_error (err, GRAPH_ERR_SAME_STOP, r->name, r->line_no,
                          "from_stop_id and to_stop_id are both %d", e->from);
    }
    if ((st = int_field (r, f[4], "distance_m", 0, DISTANCE_MAX, &distance, err)) != GRAPH_OK
        || (st = int_field (r, f[5], "duration_s", DURATION_MIN, DURATION_MAX,
                            &duration, err)) != GRAPH_OK
        || (st = int_field (r, f[6], "frequency_min", FREQUENCY_MIN, FREQUENCY_MAX,
                            &frequency, err)) != GRAPH_OK)
    {
        return st;
    }
    size_t len = strlen (f[0]);
    memcpy (e->line.name, f[0], len);
    e->line.name[len] = '\0';
    e->line.distance = (int) distance;
    e->line.duration = (int) duration;
    e->line.frequency = (int) frequency;
    e->direction = (int) direction;
    return GRAPH_OK;
}

static int same_group (const Edge *a, const Edge *b)
{
    return a->direction == b->direction && strcmp (a->line.name, b->line.name) == 0;
}

static int compare_groups (const void *pa, const void *pb)
{
    const Group *a = pa;
    const Group *b = pb;
    int c = strcmp (a->name, b->name);
    if (c != 0)
    {
        return c;
    }
    if (a->direction != b->direction)
    {
        return a->direction < b->direction ? -1 : 1;
    }
    return (a->line > b->line) - (a->line < b->line);
}

/* Sorts groups; a key that appears twice means a non-contiguous group.
 * Reports the lowest line at which any group reappears. */
static GraphStatus check_contiguous (const Reader *r, Group *groups, size_t n,
                                     GraphError *err)
{
    qsort (groups, n, sizeof (Group), compare_groups);
    long worst = 0;
    size_t worst_i = 0;
    for (size_t i = 1; i < n; i++)
    {
        if (groups[i].direction == groups[i - 1].direction
            && strcmp (groups[i].name, groups[i - 1].name) == 0
            && (worst == 0 || groups[i].line < worst))
        {
            worst = groups[i].line;
            worst_i = i;
        }
    }
    if (worst == 0)
    {
        return GRAPH_OK;
    }
    return set_error (err, GRAPH_ERR_NOT_CONTIGUOUS, r->name, worst,
                      "rows of line %s direction %d are not contiguous (also at line %ld)",
                      groups[worst_i].name, groups[worst_i].direction,
                      groups[worst_i - 1].line);
}

static GraphStatus load_segments (Reader *r, Graph *g, GraphError *err)
{
    Group *groups = NULL;
    size_t n_groups = 0, groups_cap = 0, edges_cap = 0;

    GraphStatus st = read_header (r, SEGMENTS_HEADER, err);
    while (st == GRAPH_OK)
    {
        int got;
        st = read_line (r, &got, err);
        if (st != GRAPH_OK || !got)
        {
            break;
        }
        if (g->n_edges >= GRAPH_MAX_SEGMENTS)
        {
            st = set_error (err, GRAPH_ERR_TOO_MANY_ROWS, r->name, r->line_no,
                            "more than %d segments", GRAPH_MAX_SEGMENTS);
            break;
        }
        if ((size_t) g->n_edges == edges_cap
            && !grow ((void **) &g->edges, &edges_cap, sizeof (Edge)))
        {
            st = set_error (err, GRAPH_ERR_NOMEM, r->name, r->line_no, "out of memory");
            break;
        }
        Edge *e = &g->edges[g->n_edges];
        st = parse_segment_row (r, g->n_stops, e, err);
        if (st != GRAPH_OK)
        {
            break;
        }
        const Edge *prev = (g->n_edges > 0) ? e - 1 : NULL;
        if (prev != NULL && same_group (prev, e))
        {
            if (e->from != prev->to)
            {
                st = set_error (err, GRAPH_ERR_CHAIN, r->name, r->line_no,
                                "from_stop_id %d doesn't continue from the previous "
                                "row's to_stop_id %d", e->from, prev->to);
                break;
            }
            if (e->line.frequency != prev->line.frequency)
            {
                st = set_error (err, GRAPH_ERR_FREQUENCY, r->name, r->line_no,
                                "frequency_min %d differs from %d earlier in line %s "
                                "direction %d", e->line.frequency, prev->line.frequency,
                                e->line.name, e->direction);
                break;
            }
        }
        else
        {
            if (n_groups == groups_cap && !grow ((void **) &groups, &groups_cap, sizeof (Group)))
            {
                st = set_error (err, GRAPH_ERR_NOMEM, r->name, r->line_no, "out of memory");
                break;
            }
            memcpy (groups[n_groups].name, e->line.name, sizeof groups[n_groups].name);
            groups[n_groups].direction = e->direction;
            groups[n_groups].line = r->line_no;
            n_groups++;
        }
        g->n_edges++;
    }

    if (st == GRAPH_OK && g->n_edges < GRAPH_MIN_SEGMENTS)
    {
        st = set_error (err, GRAPH_ERR_TOO_FEW_ROWS, r->name, r->line_no,
                        "%d segments, need at least %d", g->n_edges, GRAPH_MIN_SEGMENTS);
    }
    if (st == GRAPH_OK)
    {
        st = check_contiguous (r, groups, n_groups, err);
    }
    free (groups);
    return st;
}

/* ---------- adjacency (CSR) ---------- */

static GraphStatus build_adjacency (Graph *g, GraphError *err)
{
    size_t n = (size_t) g->n_stops;
    g->adj_start = malloc ((n + 1) * sizeof (int));
    g->adj_edges = malloc ((size_t) g->n_edges * sizeof (int));
    if (g->adj_start == NULL || g->adj_edges == NULL)
    {
        return set_error (err, GRAPH_ERR_NOMEM, NULL, 0, "out of memory");
    }
    memset (g->adj_start, 0, (n + 1) * sizeof (int));
    for (int i = 0; i < g->n_edges; i++)
    {
        g->adj_start[g->edges[i].from + 1]++;
    }
    for (size_t v = 0; v < n; v++)
    {
        g->adj_start[v + 1] += g->adj_start[v];
    }
    /* Use adj_start[v] as stop v's fill cursor, then shift back by one. */
    for (int i = 0; i < g->n_edges; i++)
    {
        g->adj_edges[g->adj_start[g->edges[i].from]++] = i;
    }
    for (size_t v = n; v > 0; v--)
    {
        g->adj_start[v] = g->adj_start[v - 1];
    }
    g->adj_start[0] = 0;
    return GRAPH_OK;
}

/* ---------- public API ---------- */

void graph_free (Graph *g)
{
    if (g == NULL)
    {
        return;
    }
    free (g->stops);
    free (g->edges);
    free (g->adj_start);
    free (g->adj_edges);
    free (g);
}

GraphStatus graph_load_streams (FILE *stops, const char *stops_name,
                                FILE *segs, const char *segs_name,
                                Graph **out, GraphError *err)
{
    if (out != NULL)
    {
        *out = NULL;
    }
    if (stops == NULL || stops_name == NULL || segs == NULL || segs_name == NULL
        || out == NULL)
    {
        return set_error (err, GRAPH_ERR_NULL, NULL, 0, "NULL argument");
    }

    char *buf = NULL;
    Graph *g = malloc (sizeof (Graph));
    GraphStatus st = GRAPH_OK;
    if (g == NULL)
    {
        st = set_error (err, GRAPH_ERR_NOMEM, NULL, 0, "out of memory");
        goto cleanup;
    }
    memset (g, 0, sizeof (Graph));
    buf = malloc (GRAPH_MAX_LINE + 1);
    if (buf == NULL)
    {
        st = set_error (err, GRAPH_ERR_NOMEM, NULL, 0, "out of memory");
        goto cleanup;
    }

    Reader r = { stops, stops_name, buf, 0, 0 };
    st = load_stops (&r, g, err);
    if (st != GRAPH_OK)
    {
        goto cleanup;
    }
    Reader s = { segs, segs_name, buf, 0, 0 };
    st = load_segments (&s, g, err);
    if (st != GRAPH_OK)
    {
        goto cleanup;
    }
    st = build_adjacency (g, err);

cleanup:
    free (buf);
    if (st != GRAPH_OK)
    {
        graph_free (g);
        return st;
    }
    *out = g;
    if (err != NULL)
    {
        err->status = GRAPH_OK;
        err->line = 0;
        err->message[0] = '\0';
    }
    return GRAPH_OK;
}

GraphStatus graph_load (const char *stops_path, const char *segments_path,
                        Graph **out, GraphError *err)
{
    if (out != NULL)
    {
        *out = NULL;
    }
    if (stops_path == NULL || segments_path == NULL || out == NULL)
    {
        return set_error (err, GRAPH_ERR_NULL, NULL, 0, "NULL argument");
    }
    FILE *stops = fopen (stops_path, "rb");
    if (stops == NULL)
    {
        return set_error (err, GRAPH_ERR_IO, stops_path, 0, "can't open file");
    }
    FILE *segs = fopen (segments_path, "rb");
    if (segs == NULL)
    {
        fclose (stops);
        return set_error (err, GRAPH_ERR_IO, segments_path, 0, "can't open file");
    }
    GraphStatus st = graph_load_streams (stops, stops_path, segs, segments_path, out, err);
    fclose (stops);
    fclose (segs);
    return st;
}

int graph_num_stops (const Graph *g)
{
    return g == NULL ? 0 : g->n_stops;
}

const Stop *graph_stop (const Graph *g, int id)
{
    if (g == NULL || id < 0 || id >= g->n_stops)
    {
        return NULL;
    }
    return &g->stops[id];
}

int graph_num_edges (const Graph *g)
{
    return g == NULL ? 0 : g->n_edges;
}

const Edge *graph_edge (const Graph *g, int i)
{
    if (g == NULL || i < 0 || i >= g->n_edges)
    {
        return NULL;
    }
    return &g->edges[i];
}

const int *graph_out_edges (const Graph *g, int stop, int *count)
{
    if (g == NULL || stop < 0 || stop >= g->n_stops)
    {
        if (count != NULL)
        {
            *count = 0;
        }
        return NULL;
    }
    if (count != NULL)
    {
        *count = g->adj_start[stop + 1] - g->adj_start[stop];
    }
    return g->adj_edges + g->adj_start[stop];
}
