/*
 * Standalone test for router/dijkstra.c. Build and run: make router-dijkstra-test
 *   test_dijkstra <stops.csv> <segments.csv> <case dir>
 * The case dir must exist; small graphs are written there at run time.
 * Built with -DDIJKSTRA_TEST_HOOKS: allocations in dijkstra.c are counted and
 * can be made to fail, and the cost limit can be lowered. Exits 0 only if
 * every check passes. Plan and hand calculations: docs/plans/dijkstra.md
 */

#include "dijkstra.h"

#include <limits.h>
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

#define P_DEFAULT DIJKSTRA_DEFAULT_TRANSFER_PENALTY

/* ---------- hooks used by dijkstra.c ---------- */

static long g_alloc_calls = 0;     /* malloc calls so far */
static long g_fail_at = 0;         /* fail this call (1-based); 0 = never */
static long g_outstanding = 0;     /* live blocks */
static int g_cost_limit = INT_MAX;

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

void test_free (void *ptr)
{
    if (ptr != NULL)
    {
        g_outstanding--;
    }
    free (ptr);
}

int test_cost_limit (void)
{
    return g_cost_limit;
}

/* Alternatives dijkstra_routes dropped since the last drops_clear(): a copy
 * of each route (plain malloc, so g_outstanding isn't affected). */
#define MAX_DROPS DIJKSTRA_MAX_SEARCHES
typedef struct Dropped
{
    Route r;
    int reason;
} Dropped;
static Dropped g_drops[MAX_DROPS];
static int g_n_drops = 0;
static int g_drops_overflow = 0;

void test_dropped (const Route *r, int reason)
{
    if (g_n_drops == MAX_DROPS)
    {
        g_drops_overflow = 1;
        return;
    }
    Dropped *d = &g_drops[g_n_drops++];
    d->r = *r;
    d->reason = reason;
    d->r.edges = malloc ((size_t) (r->n_edges > 0 ? r->n_edges : 1) * sizeof (int));
    if (d->r.edges == NULL)
    {
        g_drops_overflow = 1;
        g_n_drops--;
        return;
    }
    memcpy (d->r.edges, r->edges, (size_t) r->n_edges * sizeof (int));
}

static void drops_clear (void)
{
    for (int i = 0; i < g_n_drops; i++)
    {
        free (g_drops[i].r.edges);
    }
    g_n_drops = 0;
    g_drops_overflow = 0;
}

/* ---------- small graphs ---------- */

static const char *g_case_dir;

static const char SEG_HEADER[] =
    "line,direction,from_stop_id,to_stop_id,distance_m,duration_s,"
    "frequency_min\n";

static int write_text (const char *path, const char *text)
{
    FILE *f = fopen (path, "wb");
    if (f == NULL)
    {
        return 0;
    }
    size_t len = strlen (text);
    int ok = fwrite (text, 1, len, f) == len;
    return fclose (f) == 0 && ok;
}

/* Writes <case>_stops.csv (n stops) and <case>_segments.csv, then loads
 * them. NULL on any failure (reported). */
static Graph *load_case (const char *name, int n_stops, const char *rows)
{
    char stops_path[1024], segs_path[1024];
    char stops[4096] = "stop_id,name,lat,lon\n";
    char segs[4096];
    if (snprintf (stops_path, sizeof stops_path, "%s/%s_stops.csv",
                  g_case_dir, name) >= (int) sizeof stops_path
        || snprintf (segs_path, sizeof segs_path, "%s/%s_segments.csv",
                     g_case_dir, name) >= (int) sizeof segs_path
        || snprintf (segs, sizeof segs, "%s%s", SEG_HEADER, rows)
           >= (int) sizeof segs)
    {
        fprintf (stderr, "%s: path or text too long\n", name);
        return NULL;
    }
    for (int i = 0; i < n_stops; i++)
    {
        size_t used = strlen (stops);
        snprintf (stops + used, sizeof stops - used, "%d,S%d,31.0,35.0\n",
                  i, i);
    }
    if (!write_text (stops_path, stops) || !write_text (segs_path, segs))
    {
        fprintf (stderr, "%s: can't write case files\n", name);
        return NULL;
    }
    Graph *g = NULL;
    GraphError err;
    if (graph_load (stops_path, segs_path, &g, &err) != GRAPH_OK)
    {
        fprintf (stderr, "%s: %s\n", name, err.message);
        return NULL;
    }
    return g;
}

/* Route has exactly these totals and edges; prints what differs. */
static int route_is (const Route *r, int cost, int travel, int ride, int wait,
                     int transfers, int n, const int *edges)
{
    int ok = r->cost_s == cost && r->travel_s == travel && r->ride_s == ride
             && r->wait_s == wait && r->transfers == transfers
             && r->n_edges == n;
    for (int i = 0; ok && i < n; i++)
    {
        ok = r->edges[i] == edges[i];
    }
    if (!ok)
    {
        fprintf (stderr, "  got cost %d travel %d ride %d wait %d transfers "
                 "%d, %d edges:", r->cost_s, r->travel_s, r->ride_s,
                 r->wait_s, r->transfers, r->n_edges);
        for (int i = 0; i < r->n_edges; i++)
        {
            fprintf (stderr, " %d", r->edges[i]);
        }
        fprintf (stderr, "\n");
    }
    return ok;
}

static int route_zeroed (const Route *r)
{
    return r->cost_s == 0 && r->travel_s == 0 && r->ride_s == 0
           && r->wait_s == 0 && r->transfers == 0 && r->n_edges == 0
           && r->edges == NULL;
}

static int same_edges (const Route *a, const Route *b)
{
    if (a->n_edges != b->n_edges)
    {
        return 0;
    }
    for (int i = 0; i < a->n_edges; i++)
    {
        if (a->edges[i] != b->edges[i])
        {
            return 0;
        }
    }
    return 1;
}

/* Staying on the vehicle, written from the spec without dijkstra.c's group
 * ids: `next` is the edge right after `prev` in the file and has the same
 * line name and direction. */
static int rides_on (const Graph *g, int prev, int next)
{
    const Edge *p = graph_edge (g, prev);
    const Edge *n = graph_edge (g, next);
    return next == prev + 1 && p->direction == n->direction
           && strcmp (p->line.name, n->line.name) == 0;
}

/* Independent check: the edges chain from -> to and the totals match a
 * recomputation with rides_on. */
static int route_valid (const Graph *g, const Route *r, int from, int to,
                        int penalty)
{
    if (r->n_edges < 1 || r->edges == NULL)
    {
        return 0;
    }
    long long ride = 0, wait = 0, transfers = 0;
    int at = from;
    for (int i = 0; i < r->n_edges; i++)
    {
        const Edge *e = graph_edge (g, r->edges[i]);
        if (e == NULL || e->from != at)
        {
            return 0;
        }
        ride += e->line.duration;
        if (i == 0 || !rides_on (g, r->edges[i - 1], r->edges[i]))
        {
            wait += e->line.frequency * 30;
            transfers += i > 0;
        }
        at = e->to;
    }
    return at == to && r->ride_s == ride && r->wait_s == wait
           && r->transfers == transfers && r->travel_s == ride + wait
           && r->cost_s == ride + wait + penalty * transfers;
}

/* Independent of dijkstra.c's revisits(): 1 if the stops from, edge[0].to,
 * edge[1].to, ... contain one twice. O(n^2), fine for tests. */
static int route_revisits (const Graph *g, const Route *r, int from)
{
    for (int i = -1; i < r->n_edges; i++)
    {
        int a = i < 0 ? from : graph_edge (g, r->edges[i])->to;
        for (int j = i + 1; j < r->n_edges; j++)
        {
            if (graph_edge (g, r->edges[j])->to == a)
            {
                return 1;
            }
        }
    }
    return 0;
}

/* ---------- hand-calculated graphs ---------- */

/* Graph A, edges: 0 slow 0->3, 1 a 0->1, 2 b 1->3, 3 c 1->3, 4 d 0->3. */
static const char GRAPH_A[] =
    "slow,0,0,3,1000,1500,10\n"
    "a,0,0,1,1000,600,4\n"
    "b,0,1,3,1000,700,6\n"
    "c,0,1,3,1000,1000,2\n"
    "d,0,0,3,1000,1600,2\n";

static void test_graph_a (void)
{
    Graph *g = load_case ("a", 4, GRAPH_A);
    CHECK (g != NULL);
    if (g == NULL)
    {
        return;
    }
    Route r;
    RouteList l;

    /* P = 0: a+b = 120 + 600 + 180 + 700 */
    CHECK (dijkstra_route (g, 0, 3, 0, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 1600, 1600, 1300, 300, 1, 2, (const int[]) { 1, 2 }));
    route_free (&r);
    CHECK (route_zeroed (&r));

    /* Collected [a+b 1600, slow 1800, d 1660]; forced a repeats a+b. */
    CHECK (dijkstra_routes (g, 0, 3, 0, &l) == DIJKSTRA_OK);
    CHECK (l.count == 3);
    if (l.count == 3)
    {
        CHECK (route_is (&l.routes[0], 1600, 1600, 1300, 300, 1, 2,
                         (const int[]) { 1, 2 }));
        CHECK (route_is (&l.routes[1], 1660, 1660, 1600, 60, 0, 1,
                         (const int[]) { 4 }));
        CHECK (route_is (&l.routes[2], 1800, 1800, 1500, 300, 0, 1,
                         (const int[]) { 0 }));
    }
    route_list_free (&l);
    CHECK (l.count == 0 && l.routes == NULL);

    /* P = 300: d 1660 beats slow 1800 and a+b 1900. */
    CHECK (dijkstra_route (g, 0, 3, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 1660, 1660, 1600, 60, 0, 1, (const int[]) { 4 }));
    route_free (&r);

    /* Forced slow 1800, forced a: a+b 1900 (a+c would be 2080), forced d
     * repeats the best. */
    CHECK (dijkstra_routes (g, 0, 3, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 3);
    if (l.count == 3)
    {
        CHECK (route_is (&l.routes[0], 1660, 1660, 1600, 60, 0, 1,
                         (const int[]) { 4 }));
        CHECK (route_is (&l.routes[1], 1800, 1800, 1500, 300, 0, 1,
                         (const int[]) { 0 }));
        CHECK (route_is (&l.routes[2], 1900, 1600, 1300, 300, 1, 2,
                         (const int[]) { 1, 2 }));
    }
    route_list_free (&l);

    /* 0 -> 1: only a; forced slow and d end at 3 (no out-edges). */
    CHECK (dijkstra_route (g, 0, 1, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 720, 720, 600, 120, 0, 1, (const int[]) { 1 }));
    route_free (&r);
    CHECK (dijkstra_routes (g, 0, 1, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 1);
    route_list_free (&l);

    /* Arguments. */
    CHECK (dijkstra_route (g, 2, 2, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_zeroed (&r));
    CHECK (dijkstra_routes (g, 2, 2, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 1 && l.routes != NULL && route_zeroed (&l.routes[0]));
    route_list_free (&l);
    CHECK (dijkstra_route (g, -1, 3, 0, &r) == DIJKSTRA_ERR_BAD_STOP);
    CHECK (route_zeroed (&r));
    CHECK (dijkstra_route (g, 0, 4, 0, &r) == DIJKSTRA_ERR_BAD_STOP);
    CHECK (dijkstra_routes (g, 4, 0, 0, &l) == DIJKSTRA_ERR_BAD_STOP);
    CHECK (l.count == 0 && l.routes == NULL);
    CHECK (dijkstra_route (g, 0, 3, -1, &r) == DIJKSTRA_ERR_BAD_PENALTY);
    CHECK (dijkstra_route (g, 0, 3, DIJKSTRA_MAX_TRANSFER_PENALTY + 1, &r)
           == DIJKSTRA_ERR_BAD_PENALTY);
    CHECK (dijkstra_routes (g, 0, 3, -1, &l) == DIJKSTRA_ERR_BAD_PENALTY);
    CHECK (dijkstra_route (g, 0, 3, DIJKSTRA_MAX_TRANSFER_PENALTY, &r)
           == DIJKSTRA_OK);
    route_free (&r);
    CHECK (dijkstra_route (NULL, 0, 3, 0, &r) == DIJKSTRA_ERR_NULL);
    CHECK (route_zeroed (&r));
    CHECK (dijkstra_route (g, 0, 3, 0, NULL) == DIJKSTRA_ERR_NULL);
    CHECK (dijkstra_routes (NULL, 0, 3, 0, &l) == DIJKSTRA_ERR_NULL);
    CHECK (dijkstra_routes (g, 0, 3, 0, NULL) == DIJKSTRA_ERR_NULL);
    CHECK (strcmp (dijkstra_status_str (DIJKSTRA_NO_PATH),
                   "DIJKSTRA_NO_PATH") == 0);

    /* Cost limit: an edge that would pass it is skipped, not fatal. With
     * limit 1000, 0 -> 1 still finds a (720) although slow (1800) and d
     * (1660) leaving 0 pass it; forced slow and forced d find nothing. */
    g_cost_limit = 1000;
    CHECK (dijkstra_route (g, 0, 1, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 720, 720, 600, 120, 0, 1, (const int[]) { 1 }));
    route_free (&r);
    CHECK (dijkstra_routes (g, 0, 1, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 1);
    if (l.count == 1)
    {
        CHECK (route_is (&l.routes[0], 720, 720, 600, 120, 0, 1,
                         (const int[]) { 1 }));
    }
    route_list_free (&l);
    /* 0 -> 3 at P = 300: d (1660) is the cheapest; exactly at the limit is
     * allowed, one below it nothing is reachable. */
    g_cost_limit = 1660;
    CHECK (dijkstra_route (g, 0, 3, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 1660, 1660, 1600, 60, 0, 1, (const int[]) { 4 }));
    route_free (&r);
    CHECK (dijkstra_routes (g, 0, 3, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 1);
    route_list_free (&l);
    g_cost_limit = 1659;
    CHECK (dijkstra_route (g, 0, 3, P_DEFAULT, &r) == DIJKSTRA_NO_PATH);
    CHECK (route_zeroed (&r));
    CHECK (dijkstra_routes (g, 0, 3, P_DEFAULT, &l) == DIJKSTRA_NO_PATH);
    CHECK (l.count == 0 && l.routes == NULL);
    g_cost_limit = INT_MAX;
    CHECK (g_outstanding == 0);

    /* Allocation failures: fail call k = 1, 2, ... until one succeeds. */
    long k;
    for (k = 1; k < 1000; k++)
    {
        g_alloc_calls = 0;
        g_fail_at = k;
        DijkstraStatus st = dijkstra_routes (g, 0, 3, 0, &l);
        if (st == DIJKSTRA_OK)
        {
            break;
        }
        CHECK (st == DIJKSTRA_ERR_NOMEM);
        CHECK (l.count == 0 && l.routes == NULL);
        CHECK (g_outstanding == 0);
    }
    g_fail_at = 0;
    CHECK (k > 1 && k < 1000);
    CHECK (l.count == 3);
    route_list_free (&l);
    CHECK (g_outstanding == 0);
    for (k = 1; k < 1000; k++)
    {
        g_alloc_calls = 0;
        g_fail_at = k;
        DijkstraStatus st = dijkstra_route (g, 0, 3, 0, &r);
        if (st == DIJKSTRA_OK)
        {
            break;
        }
        CHECK (st == DIJKSTRA_ERR_NOMEM);
        CHECK (route_zeroed (&r));
        CHECK (g_outstanding == 0);
    }
    g_fail_at = 0;
    CHECK (k > 1 && k < 1000);
    route_free (&r);
    CHECK (g_outstanding == 0);

    graph_free (g);
}

/* Graph B, edges: 0-2 m dir 0 (0->1->2->3), 3 m dir 1 (2->4); stop 5 isolated. */
static const char GRAPH_B[] =
    "m,0,0,1,100,100,10\n"
    "m,0,1,2,100,200,10\n"
    "m,0,2,3,100,300,10\n"
    "m,1,2,4,100,50,4\n";

static void test_graph_b (void)
{
    Graph *g = load_case ("b", 6, GRAPH_B);
    CHECK (g != NULL);
    if (g == NULL)
    {
        return;
    }
    Route r;
    RouteList l;

    /* Staying on one line: one wait, no transfer. */
    CHECK (dijkstra_route (g, 0, 3, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 900, 900, 600, 300, 0, 3,
                     (const int[]) { 0, 1, 2 }));
    route_free (&r);

    /* Same line, other direction: 300 + 300 + 120 + 300 (P) + 50. */
    CHECK (dijkstra_route (g, 0, 4, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 1070, 770, 350, 420, 1, 3,
                     (const int[]) { 0, 1, 3 }));
    route_free (&r);
    CHECK (dijkstra_routes (g, 0, 4, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 1);
    route_list_free (&l);

    CHECK (dijkstra_route (g, 0, 5, P_DEFAULT, &r) == DIJKSTRA_NO_PATH);
    CHECK (route_zeroed (&r));
    CHECK (dijkstra_route (g, 3, 0, P_DEFAULT, &r) == DIJKSTRA_NO_PATH);
    CHECK (dijkstra_routes (g, 0, 5, P_DEFAULT, &l) == DIJKSTRA_NO_PATH);
    CHECK (l.count == 0 && l.routes == NULL);
    CHECK (g_outstanding == 0);
    graph_free (g);
}

/* Graph C: x and y both 0->1 at cost 160. bus_quick_sort alone would put
 * y (index 1, the pivot) first; the best (x, lower state) must stay first. */
static void test_graph_c (void)
{
    Graph *g = load_case ("c", 2, "x,0,0,1,100,100,2\ny,0,0,1,100,100,2\n");
    CHECK (g != NULL);
    if (g == NULL)
    {
        return;
    }
    RouteList l;
    CHECK (dijkstra_routes (g, 0, 1, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 2);
    if (l.count == 2)
    {
        CHECK (route_is (&l.routes[0], 160, 160, 100, 60, 0, 1,
                         (const int[]) { 0 }));
        CHECK (route_is (&l.routes[1], 160, 160, 100, 60, 0, 1,
                         (const int[]) { 1 }));
    }
    route_list_free (&l);
    graph_free (g);
}

/* Graph D: line q visits stop 1 twice: 0->1->2->3->1->4, edges 0-4, each
 * 100 s, freq 10 (wait 300). Staying on is only the next segment, so the
 * first pass can't jump to edge 4 and the second pass can't ride edge 1
 * again without a new boarding. */
static const char GRAPH_D[] =
    "q,0,0,1,100,100,10\n"
    "q,0,1,2,100,100,10\n"
    "q,0,2,3,100,100,10\n"
    "q,0,3,1,100,100,10\n"
    "q,0,1,4,100,100,10\n";

static void test_graph_d (void)
{
    Graph *g = load_case ("d", 5, GRAPH_D);
    CHECK (g != NULL);
    if (g == NULL)
    {
        return;
    }
    Route r;
    RouteList l;

    /* Whole run 300 + 500 = 800 beats 0, then re-board 4: 400 + 300 + P + 100
     * = 1100 (the old shortcut {0, 4} for 500 is gone). */
    CHECK (dijkstra_route (g, 0, 4, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 800, 800, 500, 300, 0, 5,
                     (const int[]) { 0, 1, 2, 3, 4 }));
    CHECK (route_valid (g, &r, 0, 4, P_DEFAULT));
    route_free (&r);
    CHECK (dijkstra_routes (g, 0, 4, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 1);
    route_list_free (&l);

    /* 3 -> 2: edge 3, then edge 1 is a new boarding (not the next segment):
     * ride 200, wait 600, 1 transfer. */
    CHECK (dijkstra_route (g, 3, 2, P_DEFAULT, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 1100, 800, 200, 600, 1, 2, (const int[]) { 3, 1 }));
    CHECK (route_valid (g, &r, 3, 2, P_DEFAULT));
    route_free (&r);
    CHECK (dijkstra_route (g, 3, 2, 0, &r) == DIJKSTRA_OK);
    CHECK (route_is (&r, 800, 800, 200, 600, 1, 2, (const int[]) { 3, 1 }));
    route_free (&r);
    CHECK (g_outstanding == 0);
    graph_free (g);
}

/* Appends printf-style text to buf (size cap); 0 if it didn't fit. */
static int append (char *buf, size_t cap, const char *fmt, int a, int b)
{
    size_t used = strlen (buf);
    int n = snprintf (buf + used, cap - used, fmt, a, b);
    return n >= 0 && (size_t) n < cap - used;
}

/* Graph E: lines l0..l9, all 0 -> 1, freq 1 (wait 30), duration 1000 - 100k,
 * so l_k is edge k and costs 1030 - 100k. Best l9 (130); forced l0..l6 fill
 * the 8 routes; the sort must reverse them. */
static void test_graph_e (void)
{
    char rows[1024] = "";
    for (int k = 0; k < 10; k++)
    {
        CHECK (append (rows, sizeof rows, "l%d,0,0,1,100,%d,1\n", k,
                       1000 - 100 * k));
    }
    Graph *g = load_case ("e", 2, rows);
    CHECK (g != NULL);
    if (g == NULL)
    {
        return;
    }
    RouteList l;
    CHECK (dijkstra_routes (g, 0, 1, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == DIJKSTRA_MAX_ROUTES);
    if (l.count == DIJKSTRA_MAX_ROUTES)
    {
        const int order[DIJKSTRA_MAX_ROUTES] = { 9, 6, 5, 4, 3, 2, 1, 0 };
        for (int i = 0; i < DIJKSTRA_MAX_ROUTES; i++)
        {
            int k = order[i];
            CHECK (route_is (&l.routes[i], 1030 - 100 * k, 1030 - 100 * k,
                             1000 - 100 * k, 30, 0, 1, (const int[]) { k }));
        }
    }
    route_list_free (&l);
    CHECK (g_outstanding == 0);
    graph_free (g);
}

/* Graph F: n dead-end lines d0.. (0 -> 2), then x (0 -> 1, 100 s) and
 * y (0 -> 1, 200 s), freq 1. Searches: best (x), one per dead end, forced x
 * (a duplicate), forced y. y is searched only if that is <= 32 searches. */
static void test_graph_f (int n_dead, int expect_count)
{
    char rows[2048] = "";
    for (int k = 0; k < n_dead; k++)
    {
        CHECK (append (rows, sizeof rows, "d%d,0,0,2,100,100,%d\n", k, 1));
    }
    CHECK (append (rows, sizeof rows, "x,0,0,1,100,%d,%d\n", 100, 1));
    CHECK (append (rows, sizeof rows, "y,0,0,1,100,%d,%d\n", 200, 1));
    char name[16];
    snprintf (name, sizeof name, "f%d", n_dead);
    Graph *g = load_case (name, 3, rows);
    CHECK (g != NULL);
    if (g == NULL)
    {
        return;
    }
    RouteList l;
    CHECK (dijkstra_routes (g, 0, 1, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == expect_count);
    if (l.count >= 1)
    {
        CHECK (route_is (&l.routes[0], 130, 130, 100, 30, 0, 1,
                         (const int[]) { n_dead }));
    }
    if (l.count >= 2)
    {
        CHECK (route_is (&l.routes[1], 230, 230, 200, 30, 0, 1,
                         (const int[]) { n_dead + 1 }));
    }
    route_list_free (&l);
    CHECK (g_outstanding == 0);
    graph_free (g);
}

/* Graph G (revisit rule), freq 1 (wait 30), P = 300. Edges: 0 a 0->3 100 s;
 * 1 b dir 0 0->1, 2 b dir 1 1->0, 100 s each; 3 c 0->2, 4 c 2->3, 100 s each.
 * Best a 130. Forced b: out to 1 and back to 0, then a: 130 + 430 + 430 =
 * 990 (within best + 1800, but stop 0 twice): dropped. Forced c 230. */
static const char GRAPH_G[] =
    "a,0,0,3,100,100,1\n"
    "b,0,0,1,100,100,1\n"
    "b,1,1,0,100,100,1\n"
    "c,0,0,2,100,100,1\n"
    "c,0,2,3,100,100,1\n";

static void test_graph_g (void)
{
    Graph *g = load_case ("g", 4, GRAPH_G);
    CHECK (g != NULL);
    if (g == NULL)
    {
        return;
    }
    RouteList l;
    drops_clear ();
    CHECK (dijkstra_routes (g, 0, 3, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 2);
    if (l.count == 2)
    {
        CHECK (route_is (&l.routes[0], 130, 130, 100, 30, 0, 1,
                         (const int[]) { 0 }));
        CHECK (route_is (&l.routes[1], 230, 230, 200, 30, 0, 2,
                         (const int[]) { 3, 4 }));
    }
    CHECK (g_n_drops == 1);
    if (g_n_drops == 1)
    {
        CHECK (g_drops[0].reason == DIJKSTRA_DROP_REVISIT);
        CHECK (route_is (&g_drops[0].r, 990, 390, 300, 90, 2, 3,
                         (const int[]) { 1, 2, 0 }));
    }
    drops_clear ();
    route_list_free (&l);
    CHECK (g_outstanding == 0);
    graph_free (g);
}

/* Graph H (cost rule), freq 1: x 0->1 100 s (130, best), y 1900 s (1930 =
 * best + 1800, kept), z 1901 s (1931, dropped). */
static const char GRAPH_H[] =
    "x,0,0,1,100,100,1\n"
    "y,0,0,1,100,1900,1\n"
    "z,0,0,1,100,1901,1\n";

static void test_graph_h (void)
{
    Graph *g = load_case ("h", 2, GRAPH_H);
    CHECK (g != NULL);
    if (g == NULL)
    {
        return;
    }
    RouteList l;
    drops_clear ();
    CHECK (dijkstra_routes (g, 0, 1, P_DEFAULT, &l) == DIJKSTRA_OK);
    CHECK (l.count == 2);
    if (l.count == 2)
    {
        CHECK (route_is (&l.routes[0], 130, 130, 100, 30, 0, 1,
                         (const int[]) { 0 }));
        CHECK (route_is (&l.routes[1], 1930, 1930, 1900, 30, 0, 1,
                         (const int[]) { 1 }));
    }
    CHECK (g_n_drops == 1);
    if (g_n_drops == 1)
    {
        CHECK (g_drops[0].reason == DIJKSTRA_DROP_COST);
        CHECK (route_is (&g_drops[0].r, 1931, 1931, 1901, 30, 0, 1,
                         (const int[]) { 2 }));
    }
    drops_clear ();
    route_list_free (&l);
    CHECK (g_outstanding == 0);
    graph_free (g);
}

/* ---------- real data vs Bellman-Ford ---------- */

/* Bellman-Ford over the same state model, written without dijkstra.c's
 * helpers: dist[s] for states 0 (at from) and e + 1 (arrived by edge e);
 * -1 = unreachable. first_line NULL = unrestricted. */
static void bellman_ford (const Graph *g, int from, const char *first_line,
                          int penalty, long long *dist)
{
    int ne = graph_num_edges (g);
    for (int s = 0; s <= ne; s++)
    {
        dist[s] = -1;
    }
    dist[0] = 0;
    for (int round = 0; round <= ne + 1; round++)
    {
        int changed = 0;
        for (int s = 0; s <= ne; s++)
        {
            if (dist[s] < 0)
            {
                continue;
            }
            const Edge *in = s == 0 ? NULL : graph_edge (g, s - 1);
            int v = s == 0 ? from : in->to;
            for (int e = 0; e < ne; e++)
            {
                const Edge *ed = graph_edge (g, e);
                if (ed->from != v)
                {
                    continue;
                }
                if (s == 0 && first_line != NULL
                    && strcmp (ed->line.name, first_line) != 0)
                {
                    continue;
                }
                long long step = ed->line.duration;
                if (s == 0)
                {
                    step += ed->line.frequency * 30;
                }
                else if (!rides_on (g, s - 1, e))
                {
                    step += ed->line.frequency * 30 + penalty;
                }
                if (dist[e + 1] < 0 || dist[s] + step < dist[e + 1])
                {
                    dist[e + 1] = dist[s] + step;
                    changed = 1;
                }
            }
        }
        if (!changed)
        {
            break;
        }
    }
}

static long long best_at (const Graph *g, const long long *dist, int to)
{
    long long best = -1;
    for (int e = 0; e < graph_num_edges (g); e++)
    {
        if (graph_edge (g, e)->to == to && dist[e + 1] >= 0
            && (best < 0 || dist[e + 1] < best))
        {
            best = dist[e + 1];
        }
    }
    return best;
}

/* Plain stop reachability from `from` (BFS over edges, costs ignored):
 * reach[s] = 1 if s can be reached. queue has room for n stops. */
static void reachable (const Graph *g, int from, char *reach, int *queue)
{
    int n = graph_num_stops (g), ne = graph_num_edges (g);
    memset (reach, 0, (size_t) n);
    int head = 0, tail = 0;
    reach[from] = 1;
    queue[tail++] = from;
    while (head < tail)
    {
        int v = queue[head++];
        for (int e = 0; e < ne; e++)
        {
            const Edge *ed = graph_edge (g, e);
            if (ed->from == v && !reach[ed->to])
            {
                reach[ed->to] = 1;
                queue[tail++] = ed->to;
            }
        }
    }
}

static void test_real_data (const char *stops_path, const char *segs_path)
{
    Graph *g = NULL;
    GraphError err;
    CHECK (graph_load (stops_path, segs_path, &g, &err) == GRAPH_OK);
    if (g == NULL)
    {
        fprintf (stderr, "%s\n", err.message);
        return;
    }
    int n = graph_num_stops (g);
    int ne = graph_num_edges (g);
    /* Distinct lines leaving a stop <= its out-degree <= max_deg. */
    int max_deg = 1;
    for (int s = 0; s < n; s++)
    {
        int count = 0;
        graph_out_edges (g, s, &count);
        max_deg = count > max_deg ? count : max_deg;
    }
    long long *best = malloc ((size_t) (ne + 1) * sizeof (long long));
    long long *by_line = malloc ((size_t) max_deg * (size_t) (ne + 1)
                                 * sizeof (long long));
    const char **lines = malloc ((size_t) max_deg * sizeof (*lines));
    char *reach = malloc ((size_t) n);
    int *queue = malloc ((size_t) n * sizeof (int));
    if (best == NULL || by_line == NULL || lines == NULL || reach == NULL
        || queue == NULL)
    {
        fprintf (stderr, "out of memory\n");
        g_failures++;
        free (best);
        free (by_line);
        free (lines);
        free (reach);
        free (queue);
        graph_free (g);
        return;
    }
    const int P = P_DEFAULT;
    int no_path = 0, found = 0;

    for (int from = 0; from < n; from++)
    {
        bellman_ford (g, from, NULL, P, best);
        reachable (g, from, reach, queue);
        /* Distinct line names leaving from, file order. */
        int n_lines = 0;
        for (int e = 0; e < ne; e++)
        {
            const Edge *ed = graph_edge (g, e);
            if (ed->from != from)
            {
                continue;
            }
            int seen = 0;
            for (int j = 0; j < n_lines && !seen; j++)
            {
                seen = strcmp (lines[j], ed->line.name) == 0;
            }
            if (!seen)
            {
                lines[n_lines] = ed->line.name;
                bellman_ford (g, from, lines[n_lines], P,
                              by_line + (size_t) n_lines * (ne + 1));
                n_lines++;
            }
        }

        for (int to = 0; to < n; to++)
        {
            if (to == from)
            {
                continue;
            }
            long long bf = best_at (g, best, to);
            CHECK ((bf >= 0) == (reach[to] != 0));

            Route r;
            RouteList l;
            DijkstraStatus st = dijkstra_route (g, from, to, P, &r);
            drops_clear ();
            DijkstraStatus sl = dijkstra_routes (g, from, to, P, &l);
            CHECK (!g_drops_overflow);
            if (bf < 0)
            {
                no_path++;
                CHECK (st == DIJKSTRA_NO_PATH && route_zeroed (&r));
                CHECK (sl == DIJKSTRA_NO_PATH && l.count == 0);
                continue;
            }
            found++;
            CHECK (st == DIJKSTRA_OK);
            CHECK (sl == DIJKSTRA_OK);
            if (st != DIJKSTRA_OK || sl != DIJKSTRA_OK)
            {
                fprintf (stderr, "  pair %d -> %d: %s / %s\n", from, to,
                         dijkstra_status_str (st), dijkstra_status_str (sl));
                route_free (&r);
                route_list_free (&l);
                continue;
            }
            CHECK (r.cost_s == bf);
            CHECK (route_valid (g, &r, from, to, P));

            CHECK (l.count >= 1 && l.count <= 1 + n_lines
                   && l.count <= DIJKSTRA_MAX_ROUTES);
            CHECK (same_edges (&l.routes[0], &r));
            for (int i = 0; i < l.count; i++)
            {
                const Route *ri = &l.routes[i];
                CHECK (route_valid (g, ri, from, to, P));
                if (i > 0)
                {
                    CHECK (l.routes[i - 1].cost_s <= ri->cost_s);
                    /* Kept alternatives: no stop twice, within best + 30 min. */
                    CHECK (!route_revisits (g, ri, from));
                    CHECK ((long long) ri->cost_s
                           <= (long long) l.routes[0].cost_s
                              + DIJKSTRA_MAX_EXTRA_COST);
                }
                for (int j = 0; j < i; j++)
                {
                    CHECK (!same_edges (&l.routes[j], ri));
                }
                /* Its cost is the optimum for its own first line. */
                const char *first = ri->n_edges > 0
                    ? graph_edge (g, ri->edges[0])->line.name : "";
                int li = -1;
                for (int j = 0; j < n_lines; j++)
                {
                    if (strcmp (lines[j], first) == 0)
                    {
                        li = j;
                    }
                }
                CHECK (li >= 0);
                if (li >= 0)
                {
                    CHECK (ri->cost_s
                           == best_at (g, by_line + (size_t) li * (ne + 1),
                                       to));
                }
            }
            /* Each dropped alternative is valid, optimal for its first line,
             * and really breaks the rule it was dropped for (revisit is
             * checked first, so a COST drop doesn't revisit). */
            for (int d = 0; d < g_n_drops; d++)
            {
                const Route *dr = &g_drops[d].r;
                CHECK (route_valid (g, dr, from, to, P));
                if (!route_valid (g, dr, from, to, P))
                {
                    continue;
                }
                int li = -1;
                for (int j = 0; j < n_lines; j++)
                {
                    if (strcmp (lines[j],
                                graph_edge (g, dr->edges[0])->line.name) == 0)
                    {
                        li = j;
                    }
                }
                CHECK (li >= 0);
                if (li >= 0)
                {
                    CHECK (dr->cost_s
                           == best_at (g, by_line + (size_t) li * (ne + 1), to));
                }
                if (g_drops[d].reason == DIJKSTRA_DROP_REVISIT)
                {
                    CHECK (route_revisits (g, dr, from));
                }
                else
                {
                    CHECK (g_drops[d].reason == DIJKSTRA_DROP_COST);
                    CHECK (!route_revisits (g, dr, from));
                    CHECK ((long long) dr->cost_s
                           > (long long) l.routes[0].cost_s
                             + DIJKSTRA_MAX_EXTRA_COST);
                }
            }
            /* Every searched line that can reach to starts a kept route or a
             * dropped one: the first DIJKSTRA_MAX_SEARCHES - 1 lines, unless
             * the routes ran out first. */
            for (int j = 0; j < n_lines && j < DIJKSTRA_MAX_SEARCHES - 1
                            && l.count < DIJKSTRA_MAX_ROUTES; j++)
            {
                if (best_at (g, by_line + (size_t) j * (ne + 1), to) < 0)
                {
                    continue;
                }
                int has = 0;
                for (int i = 0; i < l.count && !has; i++)
                {
                    has = strcmp (graph_edge (g, l.routes[i].edges[0])
                                      ->line.name, lines[j]) == 0;
                }
                for (int d = 0; d < g_n_drops && !has; d++)
                {
                    has = strcmp (graph_edge (g, g_drops[d].r.edges[0])
                                      ->line.name, lines[j]) == 0;
                }
                if (has)
                {
                    continue;
                }
                CHECK (has);
                fprintf (stderr, "  pair %d -> %d: line %s missing\n", from,
                         to, lines[j]);
            }
            route_free (&r);
            route_list_free (&l);
        }
    }
    drops_clear ();
    /* Per pair, NO_PATH matched the BFS above; here every pair is counted. */
    CHECK (found + no_path == n * (n - 1));
    CHECK (g_outstanding == 0);
    printf ("real data: %d stops, %d pairs with a route, %d NO_PATH\n", n,
            found, no_path);

    free (best);
    free (by_line);
    free (lines);
    free (reach);
    free (queue);
    graph_free (g);
}

int main (int argc, char **argv)
{
    if (argc != 4)
    {
        fprintf (stderr, "usage: %s <stops.csv> <segments.csv> <case dir>\n",
                 argv[0]);
        return 2;
    }
    g_case_dir = argv[3];
    test_graph_a ();
    test_graph_b ();
    test_graph_c ();
    test_graph_d ();
    test_graph_e ();
    test_graph_f (29, 2);   /* 32nd search is forced y */
    test_graph_f (30, 1);   /* y would be the 33rd */
    test_graph_g ();
    test_graph_h ();
    test_real_data (argv[1], argv[2]);
    drops_clear ();
    printf ("test_dijkstra: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
