/*
 * Standalone test for router/router_api.c. Build and run: make router-api-test
 *   test_router_api <stops.csv> <segments.csv>
 * Checks the documented statuses and outputs of every API function: constants,
 * NULL and bad arguments, a missing data file, and the shape of real routes.
 * Leaks are caught by the ASan build (make router-asan-test).
 * Exits 0 only if every check passes. Plan: docs/plans/router-api.md
 */

#include "router_api.h"

#include <stdio.h>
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

#define MISSING_FILE "router/no_such_dir/no_such_file.csv"

static void test_constants (void)
{
    static const struct
    {
        const char *name;
        int value;
    } expected[] = {
        { "ROUTER_MAX_ROUTES", ROUTER_MAX_ROUTES },
        { "ROUTER_MAX_LEGS", ROUTER_MAX_LEGS },
        { "ROUTER_LINE_LEN", ROUTER_LINE_LEN },
        { "ROUTER_ERR_MSG_LEN", ROUTER_ERR_MSG_LEN },
        { "ROUTER_OK", ROUTER_OK },
        { "ROUTER_NO_ROUTE", ROUTER_NO_ROUTE },
        { "ROUTER_ERR_NULL", ROUTER_ERR_NULL },
        { "ROUTER_ERR_BAD_STOP", ROUTER_ERR_BAD_STOP },
        { "ROUTER_ERR_BAD_ARG", ROUTER_ERR_BAD_ARG },
        { "ROUTER_ERR_NOMEM", ROUTER_ERR_NOMEM },
        { "ROUTER_ERR_LOAD", ROUTER_ERR_LOAD },
        { "ROUTER_ERR_TOO_MANY_LEGS", ROUTER_ERR_TOO_MANY_LEGS },
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
    {
        int v = -12345;
        CHECK (router_constant (expected[i].name, &v) == ROUTER_OK);
        CHECK (v == expected[i].value);
    }
    /* The limits Python and CONTRACT.md hard-code. */
    int v = 0;
    CHECK (router_constant ("ROUTER_MAX_ROUTES", &v) == ROUTER_OK && v == 8);
    CHECK (router_constant ("ROUTER_MAX_LEGS", &v) == ROUTER_OK && v == 16);
    CHECK (router_constant ("ROUTER_LINE_LEN", &v) == ROUTER_OK && v == 21);
    CHECK (router_constant ("ROUTER_ERR_MSG_LEN", &v) == ROUTER_OK && v == 256);

    /* Errors leave *out unchanged. */
    v = -7;
    CHECK (router_constant ("ROUTER_NOPE", &v) == ROUTER_ERR_BAD_ARG);
    CHECK (router_constant ("", &v) == ROUTER_ERR_BAD_ARG);
    CHECK (router_constant ("router_ok", &v) == ROUTER_ERR_BAD_ARG);
    CHECK (router_constant (NULL, &v) == ROUTER_ERR_NULL);
    CHECK (v == -7);
    CHECK (router_constant ("ROUTER_OK", NULL) == ROUTER_ERR_NULL);
}

static void test_status_str_and_layout (void)
{
    CHECK (strcmp (router_status_str (ROUTER_OK), "ROUTER_OK") == 0);
    CHECK (strcmp (router_status_str (ROUTER_ERR_TOO_MANY_LEGS),
                   "ROUTER_ERR_TOO_MANY_LEGS") == 0);
    CHECK (strcmp (router_status_str (-1), "ROUTER_UNKNOWN") == 0);
    CHECK (strcmp (router_status_str (8), "ROUTER_UNKNOWN") == 0);

    CHECK (router_layout ("RouterLeg") == sizeof (RouterLeg));
    CHECK (router_layout ("RouterRoute") == sizeof (RouterRoute));
    CHECK (router_layout ("RouterLeg.line") == offsetof (RouterLeg, line));
    CHECK (router_layout ("RouterRoute.legs") == offsetof (RouterRoute, legs));
    CHECK (router_layout ("RouterLeg.nope") == (size_t) -1);
    CHECK (router_layout (NULL) == (size_t) -1);
}

static void test_open_errors (const char *stops, const char *segs)
{
    char msg[ROUTER_ERR_MSG_LEN];
    RouterHandle *h = (RouterHandle *) &msg;   /* any non-NULL value */

    CHECK (router_open (stops, segs, NULL, msg) == ROUTER_ERR_NULL);
    CHECK (msg[0] != '\0');

    CHECK (router_open (NULL, segs, &h, msg) == ROUTER_ERR_NULL);
    CHECK (h == NULL);
    CHECK (msg[0] != '\0');

    h = (RouterHandle *) &msg;
    CHECK (router_open (stops, NULL, &h, NULL) == ROUTER_ERR_NULL);
    CHECK (h == NULL);

    /* A missing data file: ROUTER_ERR_LOAD with the loader's message. */
    h = (RouterHandle *) &msg;
    CHECK (router_open (MISSING_FILE, segs, &h, msg) == ROUTER_ERR_LOAD);
    CHECK (h == NULL);
    CHECK (msg[0] != '\0');
    CHECK (strlen (msg) < ROUTER_ERR_MSG_LEN);

    h = (RouterHandle *) &msg;
    CHECK (router_open (stops, MISSING_FILE, &h, msg) == ROUTER_ERR_LOAD);
    CHECK (h == NULL);
    CHECK (msg[0] != '\0');

    h = (RouterHandle *) &msg;
    CHECK (router_open (MISSING_FILE, segs, &h, NULL) == ROUTER_ERR_LOAD);
    CHECK (h == NULL);

    router_close (NULL);   /* documented no-op: must not crash */
}

/* A route that router_query returned with ROUTER_OK between from and to. */
static void check_route (const RouterRoute *r, int from, int to)
{
    CHECK (r->num_legs >= 0 && r->num_legs <= ROUTER_MAX_LEGS);
    if (from == to)
    {
        CHECK (r->num_legs == 0);
        CHECK (r->travel_s == 0 && r->cost_s == 0 && r->transfers == 0);
        return;
    }
    CHECK (r->num_legs >= 1);
    if (r->num_legs < 1 || r->num_legs > ROUTER_MAX_LEGS)
    {
        return;
    }
    CHECK (r->legs[0].board_stop == from);
    CHECK (r->legs[r->num_legs - 1].alight_stop == to);
    CHECK (r->transfers == r->num_legs - 1);
    CHECK (r->cost_s >= r->travel_s);
    long sum = 0;
    for (int i = 0; i < r->num_legs; i++)
    {
        const RouterLeg *leg = &r->legs[i];
        CHECK (leg->direction == 0 || leg->direction == 1);
        CHECK (leg->wait_s > 0 && leg->ride_s > 0);
        CHECK (memchr (leg->line, '\0', ROUTER_LINE_LEN) != NULL);
        CHECK (leg->line[0] != '\0');
        if (i > 0)
        {
            CHECK (leg->board_stop == r->legs[i - 1].alight_stop);
        }
        sum += leg->wait_s + leg->ride_s;
    }
    CHECK (sum == r->travel_s);
}

static void test_query (const char *stops, const char *segs)
{
    char msg[ROUTER_ERR_MSG_LEN];
    RouterHandle *h = NULL;
    int st = router_open (stops, segs, &h, msg);
    CHECK (st == ROUTER_OK);
    if (st != ROUTER_OK)
    {
        fprintf (stderr, "router_open: %s: %s\n", router_status_str (st), msg);
        return;
    }
    CHECK (h != NULL);
    CHECK (msg[0] == '\0');

    int n = 0;
    CHECK (router_num_stops (h, &n) == ROUTER_OK);
    CHECK (n >= 2);
    CHECK (router_num_stops (NULL, &n) == ROUTER_ERR_NULL);
    CHECK (router_num_stops (h, NULL) == ROUTER_ERR_NULL);

    RouterRoute routes[ROUTER_MAX_ROUTES];
    int count;

    /* Bad stop ids, as start and as destination; *count is 0 on any error. */
    const int bad[] = { -1, n, n + 1 };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        count = 99;
        CHECK (router_query (h, bad[i], 0, 5, routes, &count) == ROUTER_ERR_BAD_STOP);
        CHECK (count == 0);
        count = 99;
        CHECK (router_query (h, 0, bad[i], 5, routes, &count) == ROUTER_ERR_BAD_STOP);
        CHECK (count == 0);
    }

    /* max_routes outside [1, ROUTER_MAX_ROUTES]. */
    const int bad_max[] = { 0, -1, ROUTER_MAX_ROUTES + 1 };
    for (size_t i = 0; i < sizeof bad_max / sizeof bad_max[0]; i++)
    {
        count = 99;
        CHECK (router_query (h, 0, 1, bad_max[i], routes, &count) == ROUTER_ERR_BAD_ARG);
        CHECK (count == 0);
    }

    /* NULL arguments. */
    count = 99;
    CHECK (router_query (NULL, 0, 1, 5, routes, &count) == ROUTER_ERR_NULL);
    CHECK (count == 0);
    count = 99;
    CHECK (router_query (h, 0, 1, 5, NULL, &count) == ROUTER_ERR_NULL);
    CHECK (count == 0);
    CHECK (router_query (h, 0, 1, 5, routes, NULL) == ROUTER_ERR_NULL);

    /* from == to: one route with no legs. */
    count = 99;
    CHECK (router_query (h, 0, 0, 5, routes, &count) == ROUTER_OK);
    CHECK (count == 1);
    if (count == 1)
    {
        check_route (&routes[0], 0, 0);
    }

    /* Stop 0 to every stop: OK with ranked routes, or NO_ROUTE with none. */
    int n_ok = 0;
    for (int to = 0; to < n; to++)
    {
        count = 99;
        st = router_query (h, 0, to, ROUTER_MAX_ROUTES, routes, &count);
        CHECK (st == ROUTER_OK || st == ROUTER_NO_ROUTE);
        if (st == ROUTER_NO_ROUTE)
        {
            CHECK (count == 0);
            continue;
        }
        if (st != ROUTER_OK)
        {
            continue;
        }
        n_ok++;
        CHECK (count >= 1 && count <= ROUTER_MAX_ROUTES);
        for (int i = 0; i < count && i < ROUTER_MAX_ROUTES; i++)
        {
            check_route (&routes[i], 0, to);
            if (i > 0)
            {
                CHECK (routes[i].cost_s >= routes[i - 1].cost_s);
            }
        }
        /* max_routes = 1 gives exactly the best route. */
        RouterRoute best;
        int one = 99;
        CHECK (router_query (h, 0, to, 1, &best, &one) == ROUTER_OK);
        CHECK (one == 1);
        CHECK (best.cost_s == routes[0].cost_s);
    }
    CHECK (n_ok >= 2);   /* stop 0 itself and at least one other */

    router_close (h);
}

int main (int argc, char **argv)
{
    if (argc != 3)
    {
        fprintf (stderr, "usage: %s <stops.csv> <segments.csv>\n", argv[0]);
        return 2;
    }
    test_constants ();
    test_status_str_and_layout ();
    test_open_errors (argv[1], argv[2]);
    test_query (argv[1], argv[2]);

    printf ("test_router_api: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
