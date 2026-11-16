#ifndef ROUTER_DIJKSTRA_H
#define ROUTER_DIJKSTRA_H

/*
 * Cheapest route between two stops of a loaded Graph (graph.h), plus one
 * alternative per line leaving the start stop. Plan: docs/plans/dijkstra.md
 *
 * Cost model, in seconds:
 *   ride      sum of duration_s of the edges ridden
 *   wait      every boarding, including the first, costs frequency_min * 30
 *   transfer  every boarding after the first
 *   Staying on the vehicle means riding the next segment of the same run:
 *   after edge e, only edge e + 1, and only if it has the same (line,
 *   direction). Any other edge is a boarding: the same line's other
 *   direction, and the same (line, direction) taken anywhere but the next
 *   segment (e.g. the second pass of a line that visits a stop twice).
 *   travel_s = ride_s + wait_s
 *   cost_s   = travel_s + penalty_s * transfers      (what is minimised)
 *
 * Routes costing more than INT_MAX are treated as unreachable: an edge whose
 * cost would pass INT_MAX is skipped, so such a query gives DIJKSTRA_NO_PATH.
 *
 *     RouteList list;
 *     if (dijkstra_routes (g, from, to, DIJKSTRA_DEFAULT_TRANSFER_PENALTY,
 *                          &list) == DIJKSTRA_OK)
 *     {
 *         for (int i = 0; i < list.count; i++)
 *             ...list.routes[i].cost_s, list.routes[i].edges...
 *         route_list_free (&list);
 *     }
 */

#include "graph.h"

#define DIJKSTRA_DEFAULT_TRANSFER_PENALTY 300    /* seconds */
#define DIJKSTRA_MAX_TRANSFER_PENALTY     3600
#define DIJKSTRA_MAX_ROUTES               8      /* best + alternatives */
#define DIJKSTRA_MAX_SEARCHES             32     /* per dijkstra_routes call */
#define DIJKSTRA_MAX_EXTRA_COST           1800   /* alternatives: best cost_s + 30 min */

#ifdef DIJKSTRA_TEST_HOOKS
/* Why dijkstra_routes dropped an alternative, passed to test_dropped(). */
#define DIJKSTRA_DROP_REVISIT 1   /* visits some stop twice */
#define DIJKSTRA_DROP_COST    2   /* cost_s > best cost_s + DIJKSTRA_MAX_EXTRA_COST */
#endif

typedef enum DijkstraStatus
{
    DIJKSTRA_OK = 0,
    DIJKSTRA_ERR_NULL,          /* g or out is NULL */
    DIJKSTRA_ERR_BAD_STOP,      /* from/to not in [0, graph_num_stops) */
    DIJKSTRA_ERR_BAD_PENALTY,   /* penalty outside [0, DIJKSTRA_MAX_TRANSFER_PENALTY] */
    DIJKSTRA_ERR_NOMEM,         /* malloc/realloc failed */
    DIJKSTRA_NO_PATH            /* no route from from to to costing <= INT_MAX */
} DijkstraStatus;

typedef struct Route
{
    int cost_s;       /* travel_s + penalty * transfers */
    int travel_s;     /* ride_s + wait_s */
    int ride_s;
    int wait_s;
    int transfers;
    int n_edges;
    int *edges;       /* graph_edge indices in ride order; NULL if n_edges == 0 */
} Route;

typedef struct RouteList
{
    int count;
    Route *routes;    /* ranked by cost_s; routes[0] is the cheapest */
} RouteList;

/* Cheapest route. On any status other than DIJKSTRA_OK, *out is zeroed and
 * nothing is allocated. from == to gives DIJKSTRA_OK with an empty route. */
DijkstraStatus dijkstra_route (const Graph *g, int from, int to,
                               int penalty_s, Route *out);

/* The cheapest route (exactly dijkstra_route's), then one search per
 * distinct line leaving from (out-edge order) with the first boarding forced
 * onto that line, either direction; later boardings are free. An alternative
 * is dropped if it duplicates a kept route, visits any stop twice (it
 * backtracks), or costs more than the best's cost_s + DIJKSTRA_MAX_EXTRA_COST;
 * the best route itself is never dropped. The rest are kept, at most
 * DIJKSTRA_MAX_ROUTES in all (dropped ones don't count), and it stops after
 * DIJKSTRA_MAX_SEARCHES searches (the first one included), so later lines
 * may not be tried even if they are cheaper. 2+ routes are ranked
 * by cost_s with Ex2's bus_quick_sort; the best route is always routes[0],
 * other equal-cost routes may come in any order. On any status other than
 * DIJKSTRA_OK, *out is zeroed and nothing is leaked. */
DijkstraStatus dijkstra_routes (const Graph *g, int from, int to,
                                int penalty_s, RouteList *out);

/* Free the edges and zero the struct. NULL is a no-op. */
void route_free (Route *r);
void route_list_free (RouteList *l);

/* The enum constant's name, e.g. "DIJKSTRA_NO_PATH". */
const char *dijkstra_status_str (DijkstraStatus s);

#endif /* ROUTER_DIJKSTRA_H */
