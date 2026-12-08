/*
 * C side of the C vs Python benchmark: times router/dijkstra.c's dijkstra_route
 * (the best route only, like bench/py_router.py) on a list of queries.
 * Plan: docs/plans/router-checks.md. Run by bench/bench.py.
 *
 *   bench_c STOPS SEGMENTS QUERIES REPS     prints one line per rep: seconds for all queries
 *   bench_c STOPS SEGMENTS QUERIES costs    prints each query's best cost_s, or -1 (no route)
 *
 * QUERIES is a text file of "src dst" lines. The graph is loaded once, before
 * any timing; one untimed warm-up rep runs first.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../router/dijkstra.h"
#include "../router/graph.h"

static double now (void)
{
    struct timespec ts;
    clock_gettime (CLOCK_MONOTONIC, &ts);
    return (double) ts.tv_sec + (double) ts.tv_nsec / 1e9;
}

static int read_queries (const char *path, int **src, int **dst)
{
    FILE *f = fopen (path, "r");
    if (f == NULL)
    {
        return -1;
    }
    int cap = 1024, n = 0;
    *src = malloc (sizeof **src * (size_t) cap);
    *dst = malloc (sizeof **dst * (size_t) cap);
    int a, b;
    while (*src != NULL && *dst != NULL && fscanf (f, "%d %d", &a, &b) == 2)
    {
        if (n == cap)
        {
            cap *= 2;
            int *s2 = realloc (*src, sizeof **src * (size_t) cap);
            int *d2 = realloc (*dst, sizeof **dst * (size_t) cap);
            if (s2 == NULL || d2 == NULL)
            {
                free (s2 != NULL ? s2 : *src);
                free (d2 != NULL ? d2 : *dst);
                fclose (f);
                return -1;
            }
            *src = s2;
            *dst = d2;
        }
        (*src)[n] = a;
        (*dst)[n] = b;
        n++;
    }
    fclose (f);
    return (*src == NULL || *dst == NULL) ? -1 : n;
}

/* Runs every query once; returns a checksum of the costs (so the work can't be
 * optimised away), or -1 on an unexpected status. */
static long long run_all (const Graph *g, const int *src, const int *dst, int n, FILE *costs)
{
    long long sum = 0;
    for (int i = 0; i < n; i++)
    {
        Route r;
        DijkstraStatus st = dijkstra_route (g, src[i], dst[i],
                                            DIJKSTRA_DEFAULT_TRANSFER_PENALTY, &r);
        if (st == DIJKSTRA_OK)
        {
            sum += r.cost_s;
            if (costs != NULL)
            {
                fprintf (costs, "%d\n", r.cost_s);
            }
            route_free (&r);
        }
        else if (st == DIJKSTRA_NO_PATH)
        {
            if (costs != NULL)
            {
                fprintf (costs, "-1\n");
            }
        }
        else
        {
            fprintf (stderr, "bench_c: query %d: %s\n", i, dijkstra_status_str (st));
            return -1;
        }
    }
    return sum;
}

int main (int argc, char **argv)
{
    if (argc != 5)
    {
        fprintf (stderr, "usage: bench_c STOPS SEGMENTS QUERIES REPS|costs\n");
        return 2;
    }
    Graph *g = NULL;
    GraphError err;
    if (graph_load (argv[1], argv[2], &g, &err) != GRAPH_OK)
    {
        fprintf (stderr, "bench_c: %s\n", err.message);
        return 1;
    }
    int *src = NULL, *dst = NULL;
    int n = read_queries (argv[3], &src, &dst);
    if (n < 0)
    {
        fprintf (stderr, "bench_c: cannot read %s\n", argv[3]);
        graph_free (g);
        return 1;
    }

    int status = 0;
    if (strcmp (argv[4], "costs") == 0)
    {
        status = run_all (g, src, dst, n, stdout) < 0;
    }
    else
    {
        int reps = atoi (argv[4]);
        long long check = run_all (g, src, dst, n, NULL);      /* warm-up, untimed */
        for (int r = 0; r < reps && check >= 0; r++)
        {
            double t0 = now ();
            long long again = run_all (g, src, dst, n, NULL);
            double t1 = now ();
            if (again != check)
            {
                fprintf (stderr, "bench_c: checksum changed between reps\n");
                status = 1;
                break;
            }
            printf ("%.9f\n", t1 - t0);
        }
        status = status || check < 0;
    }
    free (src);
    free (dst);
    graph_free (g);
    return status;
}
