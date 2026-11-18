/*
 * Standalone test for router/router_api.c. Build and run: make router-api-test
 *   test_router_api <stops.csv> <segments.csv> <case dir>
 * Checks the documented statuses and outputs of every API function: constants,
 * NULL and bad arguments, a missing data file, the shape of real routes
 * (including every leg's stops), and ROUTER_MAX_LEG_STOPS on generated files
 * written to <case dir>. Leaks are caught by the ASan build
 * (make router-asan-test). Exits 0 only if every check passes.
 * Plans: docs/plans/router-api.md, docs/plans/leg-stops.md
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
        { "ROUTER_MAX_LEG_STOPS", ROUTER_MAX_LEG_STOPS },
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
        { "ROUTER_ERR_TOO_MANY_STOPS", ROUTER_ERR_TOO_MANY_STOPS },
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
    CHECK (router_constant ("ROUTER_MAX_LEG_STOPS", &v) == ROUTER_OK && v == 64);
    CHECK (router_constant ("ROUTER_ERR_TOO_MANY_STOPS", &v) == ROUTER_OK && v == 8);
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
    CHECK (strcmp (router_status_str (ROUTER_ERR_TOO_MANY_STOPS),
                   "ROUTER_ERR_TOO_MANY_STOPS") == 0);
    CHECK (strcmp (router_status_str (-1), "ROUTER_UNKNOWN") == 0);
    CHECK (strcmp (router_status_str (9), "ROUTER_UNKNOWN") == 0);

    CHECK (router_layout ("RouterLeg") == sizeof (RouterLeg));
    CHECK (router_layout ("RouterRoute") == sizeof (RouterRoute));
    CHECK (router_layout ("RouterLeg.line") == offsetof (RouterLeg, line));
    CHECK (router_layout ("RouterLeg.num_stops") == offsetof (RouterLeg, num_stops));
    CHECK (router_layout ("RouterLeg.stops") == offsetof (RouterLeg, stops));
    /* The new fields come after the old ones, which keep their offsets. */
    CHECK (offsetof (RouterLeg, num_stops) > offsetof (RouterLeg, line));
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

/* A leg's stops: 2..ROUTER_MAX_LEG_STOPS valid stop ids, board first, alight
 * last, no two neighbours equal (a segment's two stops differ). */
static void check_leg_stops (const RouterLeg *leg, int n_stops)
{
    CHECK (leg->num_stops >= 2 && leg->num_stops <= ROUTER_MAX_LEG_STOPS);
    if (leg->num_stops < 2 || leg->num_stops > ROUTER_MAX_LEG_STOPS)
    {
        return;
    }
    CHECK (leg->stops[0] == leg->board_stop);
    CHECK (leg->stops[leg->num_stops - 1] == leg->alight_stop);
    for (int k = 0; k < leg->num_stops; k++)
    {
        CHECK (leg->stops[k] >= 0 && leg->stops[k] < n_stops);
        if (k > 0)
        {
            CHECK (leg->stops[k] != leg->stops[k - 1]);
        }
    }
}

/* A route that router_query returned with ROUTER_OK between from and to, on
 * data with n_stops stops. */
static void check_route (const RouterRoute *r, int from, int to, int n_stops)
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
        check_leg_stops (leg, n_stops);
        if (i > 0)
        {
            const RouterLeg *prev = &r->legs[i - 1];
            CHECK (leg->board_stop == prev->alight_stop);
            /* The whole path joins up: this leg's first stop is the last
             * one's last stop. */
            if (prev->num_stops >= 1 && prev->num_stops <= ROUTER_MAX_LEG_STOPS)
            {
                CHECK (leg->stops[0] == prev->stops[prev->num_stops - 1]);
            }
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
        check_route (&routes[0], 0, 0, n);
    }

    /* Every stop to every stop: OK with ranked routes, or NO_ROUTE with none.
     * Every start stop, so every line's legs (and their stops) are checked. */
    int n_ok = 0;
    int n_legs = 0;
    for (int from = 0; from < n; from++)
    {
        for (int to = 0; to < n; to++)
        {
            count = 99;
            st = router_query (h, from, to, ROUTER_MAX_ROUTES, routes, &count);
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
                check_route (&routes[i], from, to, n);
                n_legs += routes[i].num_legs;
                if (i > 0)
                {
                    CHECK (routes[i].cost_s >= routes[i - 1].cost_s);
                }
            }
            /* max_routes = 1 gives exactly the best route. */
            RouterRoute best;
            int one = 99;
            CHECK (router_query (h, from, to, 1, &best, &one) == ROUTER_OK);
            CHECK (one == 1);
            CHECK (best.cost_s == routes[0].cost_s);
        }
    }
    CHECK (n_ok > n);   /* every stop to itself, and at least one other pair */
    CHECK (n_legs > 0);

    router_close (h);
}

/* --- ROUTER_MAX_LEG_STOPS on generated files ------------------------------ */

#define LONG_STOPS (ROUTER_MAX_LEG_STOPS + 1)   /* 65: one more than a leg may hold */
#define CASE_BUF   8192

/* Appends printf output to buf (size CASE_BUF); returns 0 if it didn't fit. */
static int append (char *buf, size_t *len, const char *fmt, int a, int b)
{
    int w = snprintf (buf + *len, CASE_BUF - *len, fmt, a, b);
    if (w < 0 || (size_t) w >= CASE_BUF - *len)
    {
        return 0;
    }
    *len += (size_t) w;
    return 1;
}

static int append_str (char *buf, size_t *len, const char *text)
{
    size_t n = strlen (text);
    if (n >= CASE_BUF - *len)
    {
        return 0;
    }
    memcpy (buf + *len, text, n + 1);
    *len += n;
    return 1;
}

static int write_text (const char *path, const char *text, size_t len)
{
    FILE *fp = fopen (path, "wb");
    if (fp == NULL)
    {
        fprintf (stderr, "can't write %s\n", path);
        return 0;
    }
    size_t written = fwrite (text, 1, len, fp);
    return (fclose (fp) == 0) && written == len;
}

/* Writes <dir>/stops.csv (stops 0..64), <dir>/long_only.csv (line "long",
 * 64 hops 0 -> 1 -> ... -> 64: a 65-stop line) and <dir>/shortcut.csv (the
 * same line plus line "short", one hop 0 -> 64). Every hop takes 1 s and every
 * line runs every minute (wait 30 s). */
static int write_long_line_cases (const char *stops, const char *long_only,
                                  const char *shortcut)
{
    static char buf[CASE_BUF];
    size_t len = 0;
    int ok = append_str (buf, &len, "stop_id,name,lat,lon\n");
    for (int i = 0; i < LONG_STOPS; i++)
    {
        ok = ok && append (buf, &len, "%d,S%d,31.5,35.1\n", i, i);
    }
    ok = ok && write_text (stops, buf, len);

    len = 0;
    ok = ok && append_str (buf, &len, "line,direction,from_stop_id,to_stop_id,"
                                      "distance_m,duration_s,frequency_min\n");
    for (int i = 0; i + 1 < LONG_STOPS; i++)
    {
        ok = ok && append (buf, &len, "long,0,%d,%d,100,1,1\n", i, i + 1);
    }
    ok = ok && write_text (long_only, buf, len);
    ok = ok && append (buf, &len, "short,0,%d,%d,100,1,1\n", 0, LONG_STOPS - 1);
    ok = ok && write_text (shortcut, buf, len);
    return ok;
}

static void test_leg_stop_limit (const char *case_dir)
{
    char stops[1024], long_only[1024], shortcut[1024];
    int n1 = snprintf (stops, sizeof stops, "%s/stops.csv", case_dir);
    int n2 = snprintf (long_only, sizeof long_only, "%s/long_only.csv", case_dir);
    int n3 = snprintf (shortcut, sizeof shortcut, "%s/shortcut.csv", case_dir);
    CHECK (n1 > 0 && (size_t) n1 < sizeof stops && n2 > 0
           && (size_t) n2 < sizeof long_only && n3 > 0 && (size_t) n3 < sizeof shortcut);
    int written = write_long_line_cases (stops, long_only, shortcut);
    CHECK (written);
    if (!written)
    {
        return;
    }

    char msg[ROUTER_ERR_MSG_LEN];
    RouterRoute routes[ROUTER_MAX_ROUTES];
    int count;

    /* Only the 65-stop line. */
    RouterHandle *h = NULL;
    int st = router_open (stops, long_only, &h, msg);
    CHECK (st == ROUTER_OK);
    if (st != ROUTER_OK)
    {
        fprintf (stderr, "router_open long_only: %s: %s\n", router_status_str (st), msg);
        return;
    }

    /* Boundary: 0 -> 63 is a leg of exactly ROUTER_MAX_LEG_STOPS stops. */
    count = 99;
    CHECK (router_query (h, 0, LONG_STOPS - 2, ROUTER_MAX_ROUTES, routes, &count)
           == ROUTER_OK);
    CHECK (count == 1);
    if (count == 1)
    {
        check_route (&routes[0], 0, LONG_STOPS - 2, LONG_STOPS);
        CHECK (routes[0].num_legs == 1);
        CHECK (routes[0].legs[0].num_stops == ROUTER_MAX_LEG_STOPS);
        for (int k = 0; k < ROUTER_MAX_LEG_STOPS; k++)
        {
            CHECK (routes[0].legs[0].stops[k] == k);
        }
    }

    /* Too-long best route: 0 -> 64 needs a 65-stop leg; an error, not a
     * truncated leg. */
    count = 99;
    CHECK (router_query (h, 0, LONG_STOPS - 1, ROUTER_MAX_ROUTES, routes, &count)
           == ROUTER_ERR_TOO_MANY_STOPS);
    CHECK (count == 0);
    count = 99;
    CHECK (router_query (h, 0, LONG_STOPS - 1, 1, routes, &count)
           == ROUTER_ERR_TOO_MANY_STOPS);
    CHECK (count == 0);
    router_close (h);

    /* The same line plus a one-hop shortcut 0 -> 64. */
    Graph *g = NULL;
    GraphError gerr;
    CHECK (graph_load (stops, shortcut, &g, &gerr) == GRAPH_OK);
    if (g == NULL)
    {
        return;
    }
    /* Dijkstra itself finds both: the shortcut (best) and the 65-stop
     * alternative, so the drop checked below really happens. */
    RouteList list;
    CHECK (dijkstra_routes (g, 0, LONG_STOPS - 1, DIJKSTRA_DEFAULT_TRANSFER_PENALTY,
                            &list) == DIJKSTRA_OK);
    CHECK (list.count == 2);
    if (list.count == 2)
    {
        CHECK (list.routes[0].n_edges == 1);
        CHECK (list.routes[1].n_edges == LONG_STOPS - 1);
    }
    route_list_free (&list);
    graph_free (g);

    h = NULL;
    st = router_open (stops, shortcut, &h, msg);
    CHECK (st == ROUTER_OK);
    if (st != ROUTER_OK)
    {
        fprintf (stderr, "router_open shortcut: %s: %s\n", router_status_str (st), msg);
        return;
    }
    /* Too-long alternative: left out, the query still succeeds. */
    count = 99;
    CHECK (router_query (h, 0, LONG_STOPS - 1, ROUTER_MAX_ROUTES, routes, &count)
           == ROUTER_OK);
    CHECK (count == 1);
    if (count == 1)
    {
        check_route (&routes[0], 0, LONG_STOPS - 1, LONG_STOPS);
        CHECK (routes[0].num_legs == 1);
        CHECK (strcmp (routes[0].legs[0].line, "short") == 0);
        CHECK (routes[0].legs[0].num_stops == 2);
        CHECK (routes[0].legs[0].stops[0] == 0);
        CHECK (routes[0].legs[0].stops[1] == LONG_STOPS - 1);
    }
    router_close (h);
}

int main (int argc, char **argv)
{
    if (argc != 4)
    {
        fprintf (stderr, "usage: %s <stops.csv> <segments.csv> <case dir>\n", argv[0]);
        return 2;
    }
    test_constants ();
    test_status_str_and_layout ();
    test_open_errors (argv[1], argv[2]);
    test_query (argv[1], argv[2]);
    test_leg_stop_limit (argv[3]);

    printf ("test_router_api: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
