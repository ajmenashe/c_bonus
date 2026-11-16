/*
 * Dijkstra over an expanded state graph, so that waits and transfers can be
 * charged. Plan: docs/plans/dijkstra.md
 *
 * States: 0 = "at from, not on a vehicle"; e + 1 = "just arrived by edge e"
 * (at stop edge[e].to, on edge e's (line, direction) group). Moving from
 * state e + 1 onto edge e + 1 of the same group is staying on: ride only.
 * Any other move is a boarding: ride + wait, plus the penalty unless it
 * starts from state 0. An edge whose cost would pass COST_LIMIT is skipped.
 */

#include "dijkstra.h"
#include "heap.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef DIJKSTRA_TEST_HOOKS
/* Defined by test_dijkstra.c: counting allocators and a lower cost limit. */
void *test_malloc (size_t size);
void test_free (void *ptr);
int test_cost_limit (void);
void test_dropped (const Route *r, int reason);
#define malloc test_malloc
#define free   test_free
#define COST_LIMIT (test_cost_limit ())
#define DROPPED(r, reason) test_dropped ((r), (reason))
#else
#define COST_LIMIT INT_MAX
#define DROPPED(r, reason) ((void) 0)
#define DIJKSTRA_DROP_REVISIT 1
#define DIJKSTRA_DROP_COST    2
#endif

#define WAIT_PER_FREQ_MIN 30   /* expected wait = half the headway, in seconds */

typedef struct Search
{
    const Graph *g;
    int n_edges;
    int *group;              /* per edge: (line, direction) group id */
    const char *first_line;  /* NULL, or the only line the first boarding may use */
    int *dist;              /* per state; -1 = not reached */
    int *prev;               /* per state; -1 = none */
    char *seen;              /* per stop; all 0 between revisits() calls */
} Search;

const char *dijkstra_status_str (DijkstraStatus s)
{
    switch (s)
    {
        case DIJKSTRA_OK:              return "DIJKSTRA_OK";
        case DIJKSTRA_ERR_NULL:        return "DIJKSTRA_ERR_NULL";
        case DIJKSTRA_ERR_BAD_STOP:    return "DIJKSTRA_ERR_BAD_STOP";
        case DIJKSTRA_ERR_BAD_PENALTY: return "DIJKSTRA_ERR_BAD_PENALTY";
        case DIJKSTRA_ERR_NOMEM:       return "DIJKSTRA_ERR_NOMEM";
        case DIJKSTRA_NO_PATH:         return "DIJKSTRA_NO_PATH";
    }
    return "DIJKSTRA_UNKNOWN";
}

void route_free (Route *r)
{
    if (r == NULL)
    {
        return;
    }
    free (r->edges);
    memset (r, 0, sizeof (*r));
}

void route_list_free (RouteList *l)
{
    if (l == NULL)
    {
        return;
    }
    for (int i = 0; i < l->count; i++)
    {
        route_free (&l->routes[i]);
    }
    free (l->routes);
    l->routes = NULL;
    l->count = 0;
}

static int wait_of (const Edge *e)
{
    return e->line.frequency * WAIT_PER_FREQ_MIN;   /* <= 1440 * 30 */
}

/* 1 if riding edge `next` right after edge `prev` stays on the vehicle:
 * the next segment of the same (line, direction) run. */
static int stays_on (const int *group, int prev, int next)
{
    return next == prev + 1 && group[next] == group[prev];
}

static DijkstraStatus check_args (const Graph *g, int from, int to,
                                  int penalty_s)
{
    if (g == NULL)
    {
        return DIJKSTRA_ERR_NULL;
    }
    int n = graph_num_stops (g);
    if (from < 0 || from >= n || to < 0 || to >= n)
    {
        return DIJKSTRA_ERR_BAD_STOP;
    }
    if (penalty_s < 0 || penalty_s > DIJKSTRA_MAX_TRANSFER_PENALTY)
    {
        return DIJKSTRA_ERR_BAD_PENALTY;
    }
    return DIJKSTRA_OK;
}

/* Zeroed block through malloc, so the test build counts it too. */
static void *calloc_zero (size_t n)
{
    void *p = malloc (n > 0 ? n : 1);
    if (p != NULL)
    {
        memset (p, 0, n > 0 ? n : 1);
    }
    return p;
}

static void search_free (Search *s)
{
    free (s->group);
    free (s->dist);
    free (s->prev);
    free (s->seen);
    memset (s, 0, sizeof (*s));
}

static DijkstraStatus search_init (Search *s, const Graph *g)
{
    memset (s, 0, sizeof (*s));
    s->g = g;
    s->n_edges = graph_num_edges (g);
    size_t n = (size_t) s->n_edges;
    s->group = malloc ((n > 0 ? n : 1) * sizeof (int));
    s->dist = malloc ((n + 1) * sizeof (int));
    s->prev = malloc ((n + 1) * sizeof (int));
    s->seen = calloc_zero ((size_t) graph_num_stops (g));
    if (s->group == NULL || s->dist == NULL || s->prev == NULL
        || s->seen == NULL)
    {
        search_free (s);
        return DIJKSTRA_ERR_NOMEM;
    }
    /* The loader guarantees each (line, direction) group is contiguous. */
    for (int i = 0; i < s->n_edges; i++)
    {
        const Edge *e = graph_edge (g, i);
        const Edge *p = i > 0 ? graph_edge (g, i - 1) : NULL;
        if (p != NULL && p->direction == e->direction
            && strcmp (p->line.name, e->line.name) == 0)
        {
            s->group[i] = s->group[i - 1];
        }
        else
        {
            s->group[i] = i > 0 ? s->group[i - 1] + 1 : 0;
        }
    }
    return DIJKSTRA_OK;
}

/* Recompute the totals of a route from its edges. */
static void route_totals (const Search *s, Route *r, int penalty_s)
{
    r->ride_s = r->wait_s = r->transfers = 0;
    for (int i = 0; i < r->n_edges; i++)
    {
        const Edge *e = graph_edge (s->g, r->edges[i]);
        r->ride_s += e->line.duration;
        if (i == 0 || !stays_on (s->group, r->edges[i - 1], r->edges[i]))
        {
            r->wait_s += wait_of (e);
            if (i > 0)
            {
                r->transfers++;
            }
        }
    }
    r->travel_s = r->ride_s + r->wait_s;
    r->cost_s = r->travel_s + penalty_s * r->transfers;
}

/* One Dijkstra run; if s->first_line isn't NULL, the first boarding must
 * be on that line (either direction). Arguments already checked. */
static DijkstraStatus search_run (Search *s, int from, int to, int penalty_s,
                                  Route *out)
{
    memset (out, 0, sizeof (*out));
    if (from == to)
    {
        return DIJKSTRA_OK;
    }
    for (int i = 0; i <= s->n_edges; i++)
    {
        s->dist[i] = -1;
        s->prev[i] = -1;
    }

    MinHeap *h = NULL;
    if (heap_create (0, &h) != HEAP_OK)
    {
        return DIJKSTRA_ERR_NOMEM;
    }
    DijkstraStatus status = DIJKSTRA_NO_PATH;
    int found = -1;
    s->dist[0] = 0;
    if (heap_push (h, 0, 0) != HEAP_OK)
    {
        status = DIJKSTRA_ERR_NOMEM;
        goto cleanup;
    }

    HeapItem item;
    while (heap_pop_min (h, &item) == HEAP_OK)
    {
        int st = item.state;
        if (item.cost > s->dist[st])
        {
            continue;   /* stale */
        }
        int v = st == 0 ? from : graph_edge (s->g, st - 1)->to;
        if (st != 0 && v == to)
        {
            found = st;
            break;
        }
        int count;
        const int *out_edges = graph_out_edges (s->g, v, &count);
        for (int k = 0; k < count; k++)
        {
            int ei = out_edges[k];
            const Edge *e = graph_edge (s->g, ei);
            if (st == 0 && s->first_line != NULL
                && strcmp (e->line.name, s->first_line) != 0)
            {
                continue;
            }
            /* step <= 7200 + 43200 + 3600: no overflow */
            int step = e->line.duration;
            if (st == 0)
            {
                step += wait_of (e);
            }
            else if (!stays_on (s->group, st - 1, ei))
            {
                step += wait_of (e) + penalty_s;
            }
            if (step > COST_LIMIT - item.cost)
            {
                continue;   /* would pass the limit: treat as unreachable */
            }
            int cost = item.cost + step;
            int ns = ei + 1;
            if (s->dist[ns] < 0 || cost < s->dist[ns])
            {
                if (heap_push (h, cost, ns) != HEAP_OK)
                {
                    status = DIJKSTRA_ERR_NOMEM;
                    goto cleanup;
                }
                s->dist[ns] = cost;
                s->prev[ns] = st;
            }
        }
    }

    if (found < 0)
    {
        goto cleanup;   /* status is DIJKSTRA_NO_PATH */
    }
    int n = 0;
    for (int st = found; st != 0; st = s->prev[st])
    {
        n++;
    }
    out->edges = malloc ((size_t) n * sizeof (int));
    if (out->edges == NULL)
    {
        status = DIJKSTRA_ERR_NOMEM;
        goto cleanup;
    }
    out->n_edges = n;
    for (int st = found, i = n - 1; st != 0; st = s->prev[st], i--)
    {
        out->edges[i] = st - 1;
    }
    route_totals (s, out, penalty_s);
    status = DIJKSTRA_OK;

cleanup:
    heap_free (h);
    return status;
}

DijkstraStatus dijkstra_route (const Graph *g, int from, int to,
                               int penalty_s, Route *out)
{
    if (out == NULL)
    {
        return DIJKSTRA_ERR_NULL;
    }
    memset (out, 0, sizeof (*out));
    DijkstraStatus status = check_args (g, from, to, penalty_s);
    if (status != DIJKSTRA_OK)
    {
        return status;
    }
    Search s;
    status = search_init (&s, g);
    if (status != DIJKSTRA_OK)
    {
        return status;
    }
    status = search_run (&s, from, to, penalty_s, out);
    search_free (&s);
    return status;
}

static int same_edges (const Route *a, const Route *b)
{
    return a->n_edges == b->n_edges
           && (a->n_edges == 0
               || memcmp (a->edges, b->edges,
                          (size_t) a->n_edges * sizeof (int)) == 0);
}

/* 1 if the route's stops (from, then each edge's to) include one twice.
 * O(n_edges): marks stops in s->seen and clears exactly those marks after. */
static int revisits (Search *s, int from, const Route *r)
{
    int twice = 0;
    int k = 0;
    s->seen[from] = 1;
    while (k < r->n_edges && !twice)
    {
        int v = graph_edge (s->g, r->edges[k])->to;
        twice = s->seen[v];
        s->seen[v] = 1;
        k++;
    }
    s->seen[from] = 0;
    for (int i = 0; i < k; i++)
    {
        s->seen[graph_edge (s->g, r->edges[i])->to] = 0;
    }
    return twice;
}

/* Rank routes[0..count) by cost_s with Ex2's quicksort, keeping routes[0]
 * (the best) first. count >= 2. */
static void rank_routes (Route *routes, int count)
{
    BusLine keys[DIJKSTRA_MAX_ROUTES];
    Route copy[DIJKSTRA_MAX_ROUTES];
    for (int i = 0; i < count; i++)
    {
        memset (&keys[i], 0, sizeof (keys[i]));
        snprintf (keys[i].name, NAME_LEN, "r%d", i);
        keys[i].distance = i;                    /* index into routes */
        keys[i].duration = routes[i].cost_s;     /* the sort key */
        keys[i].frequency = 0;
        copy[i] = routes[i];
    }
    /* Ex2's end points at the last element, not one past it. */
    bus_quick_sort (keys, keys + count - 1, DURATION);
    /* bus_quick_sort isn't stable, so the best may sit behind routes of the
     * same cost. Move it to the front; the routes it passes all have the
     * minimum cost, so the order stays non-decreasing. With Ex2's Lomuto
     * partition and the best starting at index 0, pos is only ever 0 or 1
     * (nothing is cheaper than the best, so it only moves when an equal
     * pivot swaps it to the end, and it is then the next pivot); the loop
     * stays general in case the sort changes. */
    int pos = 0;
    while (keys[pos].distance != 0)
    {
        pos++;
    }
    for (int i = pos; i > 0; i--)
    {
        keys[i] = keys[i - 1];
    }
    keys[0].distance = 0;
    for (int i = 0; i < count; i++)
    {
        routes[i] = copy[keys[i].distance];
    }
}

DijkstraStatus dijkstra_routes (const Graph *g, int from, int to,
                                int penalty_s, RouteList *out)
{
    if (out == NULL)
    {
        return DIJKSTRA_ERR_NULL;
    }
    out->count = 0;
    out->routes = NULL;
    DijkstraStatus status = check_args (g, from, to, penalty_s);
    if (status != DIJKSTRA_OK)
    {
        return status;
    }
    Search s;
    status = search_init (&s, g);
    if (status != DIJKSTRA_OK)
    {
        return status;
    }
    RouteList list = { 0, NULL };
    list.routes = malloc (DIJKSTRA_MAX_ROUTES * sizeof (Route));
    if (list.routes == NULL)
    {
        status = DIJKSTRA_ERR_NOMEM;
        goto fail;
    }

    status = search_run (&s, from, to, penalty_s, &list.routes[0]);
    if (status != DIJKSTRA_OK)
    {
        goto fail;
    }
    list.count = 1;

    /* One search per distinct line leaving from (out-edge order), with the
     * first boarding forced onto it, until DIJKSTRA_MAX_ROUTES routes or
     * DIJKSTRA_MAX_SEARCHES searches (dropped routes count as searches,
     * not as routes). Names are checked only against the
     * lines already searched (< DIJKSTRA_MAX_SEARCHES), so a stop with many
     * out-edges of few lines stays linear. from == to: the best is the
     * empty route and there are no alternatives. */
    const char *searched[DIJKSTRA_MAX_SEARCHES];
    int n_searches = 1;
    int n_out = 0;
    const int *out_edges = graph_out_edges (g, from, &n_out);
    if (from == to)
    {
        n_out = 0;
    }
    for (int i = 0; i < n_out && list.count < DIJKSTRA_MAX_ROUTES
                    && n_searches < DIJKSTRA_MAX_SEARCHES; i++)
    {
        const char *name = graph_edge (g, out_edges[i])->line.name;
        int seen = 0;
        for (int j = 0; j < n_searches - 1 && !seen; j++)
        {
            seen = strcmp (searched[j], name) == 0;
        }
        if (seen)
        {
            continue;
        }
        searched[n_searches - 1] = name;
        n_searches++;
        Route alt;
        s.first_line = name;
        status = search_run (&s, from, to, penalty_s, &alt);
        s.first_line = NULL;
        if (status == DIJKSTRA_NO_PATH)
        {
            continue;
        }
        if (status != DIJKSTRA_OK)
        {
            goto fail;
        }
        int dup = 0;
        for (int j = 0; j < list.count && !dup; j++)
        {
            dup = same_edges (&alt, &list.routes[j]);
        }
        /* Drop backtracking and much slower alternatives. routes[0] is still
         * the best here (ranking comes after the loop). */
        int reason = 0;
        if (!dup && revisits (&s, from, &alt))
        {
            reason = DIJKSTRA_DROP_REVISIT;
        }
        else if (!dup && (long long) alt.cost_s
                         > (long long) list.routes[0].cost_s
                           + DIJKSTRA_MAX_EXTRA_COST)
        {
            reason = DIJKSTRA_DROP_COST;
        }
        if (reason != 0)
        {
            DROPPED (&alt, reason);
        }
        if (dup || reason != 0)
        {
            route_free (&alt);
        }
        else
        {
            list.routes[list.count++] = alt;
        }
    }

    if (list.count >= 2)
    {
        rank_routes (list.routes, list.count);
    }
    search_free (&s);
    *out = list;
    return DIJKSTRA_OK;

fail:
    route_list_free (&list);
    search_free (&s);
    return status;
}
