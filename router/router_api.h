#ifndef ROUTER_ROUTER_API_H
#define ROUTER_ROUTER_API_H

/*
 * C API for the router, built as build/router/librouter.so (make router-lib)
 * and called from Python through ctypes (planner/router.py).
 * Plan: docs/plans/router-api.md
 *
 *     RouterHandle *h;
 *     char msg[ROUTER_ERR_MSG_LEN];
 *     if (router_open ("data/stops.csv", "data/segments.csv", &h, msg) != ROUTER_OK)
 *         ...msg is e.g. "segments.csv:12: ..."...
 *     RouterRoute routes[5];
 *     int count;
 *     int st = router_query (h, from, to, 5, routes, &count);
 *     // ROUTER_OK: routes[0..count) best first; ROUTER_NO_ROUTE: count == 0
 *     router_close (h);
 *
 * The result structs hold no pointers: the caller owns the array and nothing
 * needs freeing. Keep planner/router.py's ctypes classes in the same field
 * order and its constants equal to these; router_layout and router_constant
 * let it check both at load time.
 *
 * Every function returning int returns a RouterStatus value (plain int, so
 * ctypes never depends on the size of an enum).
 */

#include <stddef.h>

#include "dijkstra.h"

#define ROUTER_MAX_ROUTES  DIJKSTRA_MAX_ROUTES   /* 8: best + alternatives */
#define ROUTER_MAX_LEGS    16
#define ROUTER_MAX_LEG_STOPS 64                  /* stops per leg, board and alight
                                                    included: at most 63 segments */
#define ROUTER_LINE_LEN    NAME_LEN              /* 21, including the '\0' */
#define ROUTER_ERR_MSG_LEN 256

typedef enum RouterStatus
{
    ROUTER_OK = 0,
    ROUTER_NO_ROUTE = 1,           /* normal result: the stops aren't connected */
    ROUTER_ERR_NULL = 2,           /* a required pointer was NULL */
    ROUTER_ERR_BAD_STOP = 3,       /* from_id/to_id not in [0, number of stops) */
    ROUTER_ERR_BAD_ARG = 4,        /* max_routes not in [1, ROUTER_MAX_ROUTES] */
    ROUTER_ERR_NOMEM = 5,
    ROUTER_ERR_LOAD = 6,           /* a data file is missing or breaks the contract */
    ROUTER_ERR_TOO_MANY_LEGS = 7,  /* the best route has more than ROUTER_MAX_LEGS legs */
    ROUTER_ERR_TOO_MANY_STOPS = 8  /* the best route has a leg with more than
                                      ROUTER_MAX_LEG_STOPS stops */
} RouterStatus;

/* One continuous ride: consecutive segments of one line and direction. */
typedef struct RouterLeg
{
    int direction;                 /* 0 or 1 */
    int board_stop;                /* stop_id */
    int alight_stop;               /* stop_id */
    int wait_s;                    /* frequency_min * 30 */
    int ride_s;                    /* sum of duration_s of the segments ridden */
    char line[ROUTER_LINE_LEN];    /* NUL-terminated */
    int num_stops;                 /* 2..ROUTER_MAX_LEG_STOPS */
    int stops[ROUTER_MAX_LEG_STOPS];   /* stops[0..num_stops) valid: every stop_id
                                          passed, in ride order; stops[0] ==
                                          board_stop, stops[num_stops - 1] ==
                                          alight_stop. Never truncated. */
} RouterLeg;

typedef struct RouterRoute
{
    int travel_s;                  /* sum of wait_s + ride_s over the legs */
    int cost_s;                    /* travel_s + 300 * transfers: the ranking key */
    int transfers;                 /* num_legs - 1, or 0 for an empty route */
    int num_legs;                  /* 0..ROUTER_MAX_LEGS */
    RouterLeg legs[ROUTER_MAX_LEGS];   /* legs[0..num_legs) valid, in ride order */
} RouterRoute;

typedef struct RouterHandle RouterHandle;   /* opaque */

/* Loads and validates both files. err_msg may be NULL; otherwise it holds
 * ROUTER_ERR_MSG_LEN bytes and gets the reason on any error, e.g. the
 * loader's "segments.csv:12: ..." on ROUTER_ERR_LOAD ("" on success). On any
 * error *out is NULL (unless out itself is NULL). */
int router_open (const char *stops_path, const char *segments_path,
                 RouterHandle **out, char *err_msg);

/* Best route then ranked alternatives (cost_s never decreases). results holds
 * max_routes entries; results[0..*count) are filled. On any status other than
 * ROUTER_OK, *count is 0 (unless count itself is NULL). from_id == to_id
 * gives one route with no legs. An alternative with more than
 * ROUTER_MAX_LEGS legs, or with a leg of more than ROUTER_MAX_LEG_STOPS
 * stops, is left out, so *count may be less than the number of routes found;
 * only a best route like that gives ROUTER_ERR_TOO_MANY_LEGS or
 * ROUTER_ERR_TOO_MANY_STOPS. A leg's stops are never truncated. */
int router_query (const RouterHandle *h, int from_id, int to_id, int max_routes,
                  RouterRoute *results, int *count);

/* Frees the handle. NULL is a no-op. Call it once per handle: a second call
 * on the same (already freed) handle is a double free. */
void router_close (RouterHandle *h);

/* Number of stops loaded. */
int router_num_stops (const RouterHandle *h, int *out);

/* sizeof a struct ("RouterLeg", "RouterRoute") or offsetof a field
 * ("RouterLeg.ride_s", "RouterLeg.stops", "RouterRoute.legs", ...);
 * (size_t)-1 if unknown. */
size_t router_layout (const char *name);

/* Value of a public constant by name: "ROUTER_MAX_ROUTES", "ROUTER_MAX_LEGS",
 * "ROUTER_MAX_LEG_STOPS", "ROUTER_LINE_LEN", "ROUTER_ERR_MSG_LEN", or a status
 * ("ROUTER_OK" ... "ROUTER_ERR_TOO_MANY_STOPS"). ROUTER_ERR_NULL if name or out is NULL,
 * ROUTER_ERR_BAD_ARG if the name is unknown (*out unchanged on any error). */
int router_constant (const char *name, int *out);

/* The constant's name, e.g. "ROUTER_NO_ROUTE"; "ROUTER_UNKNOWN" otherwise. */
const char *router_status_str (int status);

#endif /* ROUTER_ROUTER_API_H */
