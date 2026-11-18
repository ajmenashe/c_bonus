/*
 * C API over graph_load + dijkstra_routes. Plan: docs/plans/router-api.md
 */

#include "router_api.h"

#include <stdlib.h>
#include <string.h>

struct RouterHandle
{
    Graph *g;
};

static void set_msg (char *err_msg, const char *text)
{
    if (err_msg == NULL)
    {
        return;
    }
    size_t n = strlen (text);
    if (n >= ROUTER_ERR_MSG_LEN)
    {
        n = ROUTER_ERR_MSG_LEN - 1;
    }
    memcpy (err_msg, text, n);
    err_msg[n] = '\0';
}

int router_open (const char *stops_path, const char *segments_path,
                 RouterHandle **out, char *err_msg)
{
    set_msg (err_msg, "");
    if (out == NULL)
    {
        set_msg (err_msg, "out is NULL");
        return ROUTER_ERR_NULL;
    }
    *out = NULL;
    if (stops_path == NULL || segments_path == NULL)
    {
        set_msg (err_msg, "a path is NULL");
        return ROUTER_ERR_NULL;
    }
    RouterHandle *h = malloc (sizeof *h);
    if (h == NULL)
    {
        set_msg (err_msg, "out of memory");
        return ROUTER_ERR_NOMEM;
    }
    GraphError err;
    GraphStatus gs = graph_load (stops_path, segments_path, &h->g, &err);
    if (gs != GRAPH_OK)
    {
        free (h);
        set_msg (err_msg, err.message);
        return gs == GRAPH_ERR_NOMEM ? ROUTER_ERR_NOMEM : ROUTER_ERR_LOAD;
    }
    *out = h;
    return ROUTER_OK;
}

void router_close (RouterHandle *h)
{
    if (h == NULL)
    {
        return;
    }
    graph_free (h->g);
    free (h);
}

int router_num_stops (const RouterHandle *h, int *out)
{
    if (h == NULL || out == NULL)
    {
        return ROUTER_ERR_NULL;
    }
    *out = graph_num_stops (h->g);
    return ROUTER_OK;
}

/* Edge b continues the ride of edge a: the next segment of the same run, the
 * same rule as dijkstra.c's stays_on (the loader keeps each (line, direction)
 * contiguous, so b == a + 1 with the same name and direction is the same run). */
static int continues (const Graph *g, int a, int b)
{
    if (b != a + 1)
    {
        return 0;
    }
    const Edge *ea = graph_edge (g, a);
    const Edge *eb = graph_edge (g, b);
    return ea->direction == eb->direction
           && strcmp (ea->line.name, eb->line.name) == 0;
}

/* Fills *out from r. Returns ROUTER_OK, ROUTER_ERR_TOO_MANY_LEGS if r has
 * more than ROUTER_MAX_LEGS legs, or ROUTER_ERR_TOO_MANY_STOPS if a leg has
 * more than ROUTER_MAX_LEG_STOPS stops (*out is then partly filled). Within a
 * leg the edges chain (the loader checks each run's to == next from), so a
 * leg's stops are its first edge's from, then every edge's to. */
static int to_router_route (const Graph *g, const Route *r, RouterRoute *out)
{
    memset (out, 0, sizeof *out);
    out->travel_s = r->travel_s;
    out->cost_s = r->cost_s;
    out->transfers = r->transfers;
    int n = 0;
    for (int k = 0; k < r->n_edges; k++)
    {
        const Edge *e = graph_edge (g, r->edges[k]);
        if (k == 0 || !continues (g, r->edges[k - 1], r->edges[k]))
        {
            if (n == ROUTER_MAX_LEGS)
            {
                return ROUTER_ERR_TOO_MANY_LEGS;
            }
            RouterLeg *leg = &out->legs[n++];
            leg->direction = e->direction;
            leg->board_stop = e->from;
            leg->wait_s = e->line.frequency * 30;
            memcpy (leg->line, e->line.name, ROUTER_LINE_LEN);
            leg->line[ROUTER_LINE_LEN - 1] = '\0';
            leg->stops[0] = e->from;
            leg->num_stops = 1;
        }
        RouterLeg *leg = &out->legs[n - 1];
        if (leg->num_stops == ROUTER_MAX_LEG_STOPS)
        {
            return ROUTER_ERR_TOO_MANY_STOPS;
        }
        leg->stops[leg->num_stops++] = e->to;
        leg->alight_stop = e->to;
        leg->ride_s += e->line.duration;
    }
    out->num_legs = n;
    return ROUTER_OK;
}

int router_query (const RouterHandle *h, int from_id, int to_id, int max_routes,
                  RouterRoute *results, int *count)
{
    if (count == NULL)
    {
        return ROUTER_ERR_NULL;
    }
    *count = 0;
    if (h == NULL || results == NULL)
    {
        return ROUTER_ERR_NULL;
    }
    if (max_routes < 1 || max_routes > ROUTER_MAX_ROUTES)
    {
        return ROUTER_ERR_BAD_ARG;
    }
    RouteList list;
    switch (dijkstra_routes (h->g, from_id, to_id,
                             DIJKSTRA_DEFAULT_TRANSFER_PENALTY, &list))
    {
        case DIJKSTRA_OK:
            break;
        case DIJKSTRA_NO_PATH:
            return ROUTER_NO_ROUTE;
        case DIJKSTRA_ERR_BAD_STOP:
            return ROUTER_ERR_BAD_STOP;
        case DIJKSTRA_ERR_NOMEM:
            return ROUTER_ERR_NOMEM;
        case DIJKSTRA_ERR_NULL:
            return ROUTER_ERR_NULL;
        default:
            return ROUTER_ERR_BAD_ARG;   /* DIJKSTRA_ERR_BAD_PENALTY: can't happen */
    }
    int n = 0;
    for (int i = 0; i < list.count && n < max_routes; i++)
    {
        /* A rejected alternative is left out (results[n] is reused); only a
         * rejected best route fails the query. */
        int st = to_router_route (h->g, &list.routes[i], &results[n]);
        if (st == ROUTER_OK)
        {
            n++;
        }
        else if (i == 0)
        {
            route_list_free (&list);
            return st;
        }
    }
    route_list_free (&list);
    *count = n;
    return ROUTER_OK;
}

#define LAYOUT_SIZE(type)          { #type, sizeof (type) }
#define LAYOUT_FIELD(type, field)  { #type "." #field, offsetof (type, field) }

size_t router_layout (const char *name)
{
    static const struct
    {
        const char *name;
        size_t value;
    } table[] = {
        LAYOUT_SIZE (RouterLeg),
        LAYOUT_FIELD (RouterLeg, direction),
        LAYOUT_FIELD (RouterLeg, board_stop),
        LAYOUT_FIELD (RouterLeg, alight_stop),
        LAYOUT_FIELD (RouterLeg, wait_s),
        LAYOUT_FIELD (RouterLeg, ride_s),
        LAYOUT_FIELD (RouterLeg, line),
        LAYOUT_FIELD (RouterLeg, num_stops),
        LAYOUT_FIELD (RouterLeg, stops),
        LAYOUT_SIZE (RouterRoute),
        LAYOUT_FIELD (RouterRoute, travel_s),
        LAYOUT_FIELD (RouterRoute, cost_s),
        LAYOUT_FIELD (RouterRoute, transfers),
        LAYOUT_FIELD (RouterRoute, num_legs),
        LAYOUT_FIELD (RouterRoute, legs),
    };
    if (name == NULL)
    {
        return (size_t) -1;
    }
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
    {
        if (strcmp (table[i].name, name) == 0)
        {
            return table[i].value;
        }
    }
    return (size_t) -1;
}

#define CONSTANT(name)  { #name, name }

int router_constant (const char *name, int *out)
{
    static const struct
    {
        const char *name;
        int value;
    } table[] = {
        CONSTANT (ROUTER_MAX_ROUTES),
        CONSTANT (ROUTER_MAX_LEGS),
        CONSTANT (ROUTER_MAX_LEG_STOPS),
        CONSTANT (ROUTER_LINE_LEN),
        CONSTANT (ROUTER_ERR_MSG_LEN),
        CONSTANT (ROUTER_OK),
        CONSTANT (ROUTER_NO_ROUTE),
        CONSTANT (ROUTER_ERR_NULL),
        CONSTANT (ROUTER_ERR_BAD_STOP),
        CONSTANT (ROUTER_ERR_BAD_ARG),
        CONSTANT (ROUTER_ERR_NOMEM),
        CONSTANT (ROUTER_ERR_LOAD),
        CONSTANT (ROUTER_ERR_TOO_MANY_LEGS),
        CONSTANT (ROUTER_ERR_TOO_MANY_STOPS),
    };
    if (name == NULL || out == NULL)
    {
        return ROUTER_ERR_NULL;
    }
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
    {
        if (strcmp (table[i].name, name) == 0)
        {
            *out = table[i].value;
            return ROUTER_OK;
        }
    }
    return ROUTER_ERR_BAD_ARG;
}

const char *router_status_str (int status)
{
    switch (status)
    {
        case ROUTER_OK: return "ROUTER_OK";
        case ROUTER_NO_ROUTE: return "ROUTER_NO_ROUTE";
        case ROUTER_ERR_NULL: return "ROUTER_ERR_NULL";
        case ROUTER_ERR_BAD_STOP: return "ROUTER_ERR_BAD_STOP";
        case ROUTER_ERR_BAD_ARG: return "ROUTER_ERR_BAD_ARG";
        case ROUTER_ERR_NOMEM: return "ROUTER_ERR_NOMEM";
        case ROUTER_ERR_LOAD: return "ROUTER_ERR_LOAD";
        case ROUTER_ERR_TOO_MANY_LEGS: return "ROUTER_ERR_TOO_MANY_LEGS";
        case ROUTER_ERR_TOO_MANY_STOPS: return "ROUTER_ERR_TOO_MANY_STOPS";
        default: return "ROUTER_UNKNOWN";
    }
}
