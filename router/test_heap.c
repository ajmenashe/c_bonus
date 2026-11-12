/*
 * Standalone test for router/heap.c. Build and run: make router-test
 * Exits 0 only if every check passes.
 */

#include "heap.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>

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

/* Fixed-seed LCG so every machine sees the same numbers. */
static uint32_t g_seed = 12345u;

static uint32_t next_random (void)
{
    g_seed = g_seed * 1664525u + 1013904223u;
    return g_seed >> 8;
}

/* Same order as the heap: cost, then state. */
static int ref_less (HeapItem a, HeapItem b)
{
    if (a.cost != b.cost)
    {
        return a.cost < b.cost;
    }
    return a.state < b.state;
}

static void test_empty (void)
{
    MinHeap *h = NULL;
    CHECK (heap_create (0, &h) == HEAP_OK);
    CHECK (h != NULL);
    CHECK (heap_is_empty (h) == 1);
    CHECK (heap_size (h) == 0);
    HeapItem item = {77, 88};
    CHECK (heap_pop_min (h, &item) == HEAP_ERR_EMPTY);
    CHECK (item.cost == 77 && item.state == 88);   /* out untouched */
    heap_free (h);
}

static void test_basic_order (void)
{
    MinHeap *h = NULL;
    CHECK (heap_create (4, &h) == HEAP_OK);
    const int costs[] = {50, 10, 40, 20, 30};
    for (int i = 0; i < 5; i++)
    {
        CHECK (heap_push (h, costs[i], i) == HEAP_OK);
    }
    CHECK (heap_size (h) == 5);
    CHECK (heap_is_empty (h) == 0);
    for (int expected = 10; expected <= 50; expected += 10)
    {
        HeapItem item;
        CHECK (heap_pop_min (h, &item) == HEAP_OK);
        CHECK (item.cost == expected);
    }
    CHECK (heap_is_empty (h) == 1);
    heap_free (h);
}

static void test_growth (void)
{
    const size_t n = 10000;
    MinHeap *h = NULL;
    CHECK (heap_create (1, &h) == HEAP_OK);
    for (size_t i = 0; i < n; i++)
    {
        CHECK (heap_push (h, (int) (next_random () % 100000), (int) i) == HEAP_OK);
    }
    CHECK (heap_size (h) == n);
    size_t popped = 0;
    int last = INT_MIN;
    int ordered = 1;
    HeapItem item;
    while (heap_pop_min (h, &item) == HEAP_OK)
    {
        if (item.cost < last)
        {
            ordered = 0;
        }
        last = item.cost;
        popped++;
    }
    CHECK (ordered);
    CHECK (popped == n);
    heap_free (h);
}

/* Mini Dijkstra loop: the stale (5, s1) must be popped last and skipped. */
static void test_lazy_deletion (void)
{
    enum { S1 = 1, S2 = 2 };
    int dist[3] = {INT_MAX, 3, 4};   /* best costs after the improvements */
    MinHeap *h = NULL;
    CHECK (heap_create (0, &h) == HEAP_OK);
    CHECK (heap_push (h, 5, S1) == HEAP_OK);
    CHECK (heap_push (h, 3, S1) == HEAP_OK);   /* improvement, pushed again */
    CHECK (heap_push (h, 4, S2) == HEAP_OK);

    HeapItem order[3];
    int settled[3] = {0, 0, 0};
    int count = 0;
    int skipped = 0;
    HeapItem item;
    while (heap_pop_min (h, &item) == HEAP_OK)
    {
        if (count < 3)
        {
            order[count] = item;
        }
        count++;
        if (item.cost > dist[item.state])
        {
            skipped++;
            continue;
        }
        settled[item.state]++;
    }
    CHECK (count == 3);
    CHECK (order[0].cost == 3 && order[0].state == S1);
    CHECK (order[1].cost == 4 && order[1].state == S2);
    CHECK (order[2].cost == 5 && order[2].state == S1);
    CHECK (skipped == 1);
    CHECK (settled[S1] == 1 && settled[S2] == 1);
    heap_free (h);
}

static void test_ties (void)
{
    MinHeap *h = NULL;
    CHECK (heap_create (0, &h) == HEAP_OK);
    CHECK (heap_push (h, 7, 3) == HEAP_OK);
    CHECK (heap_push (h, 7, 1) == HEAP_OK);
    CHECK (heap_push (h, 7, 2) == HEAP_OK);
    for (int expected = 1; expected <= 3; expected++)
    {
        HeapItem item;
        CHECK (heap_pop_min (h, &item) == HEAP_OK);
        CHECK (item.cost == 7 && item.state == expected);
    }
    heap_free (h);
}

static void test_extremes (void)
{
    MinHeap *h = NULL;
    CHECK (heap_create (0, &h) == HEAP_OK);
    CHECK (heap_push (h, INT_MAX, 0) == HEAP_OK);
    CHECK (heap_push (h, 0, 1) == HEAP_OK);
    CHECK (heap_push (h, INT_MIN, 2) == HEAP_OK);
    CHECK (heap_push (h, -1, 3) == HEAP_OK);
    const int expected[] = {INT_MIN, -1, 0, INT_MAX};
    for (int i = 0; i < 4; i++)
    {
        HeapItem item;
        CHECK (heap_pop_min (h, &item) == HEAP_OK);
        CHECK (item.cost == expected[i]);
    }
    heap_free (h);
}

/* Random push/pop compared with a naive array (linear-scan minimum). */
#define RANDOM_OPS 20000

static void test_random_against_reference (void)
{
    static HeapItem ref[RANDOM_OPS];
    size_t ref_size = 0;
    int mismatches = 0;
    MinHeap *h = NULL;
    CHECK (heap_create (2, &h) == HEAP_OK);

    for (int op = 0; op < RANDOM_OPS; op++)
    {
        if (ref_size == 0 || next_random () % 3 != 0)   /* push 2/3 of the time */
        {
            HeapItem item = {(int) (next_random () % 1000) - 500,
                             (int) (next_random () % 100)};
            if (heap_push (h, item.cost, item.state) != HEAP_OK)
            {
                mismatches++;
            }
            ref[ref_size++] = item;
        }
        else
        {
            size_t min_i = 0;
            for (size_t i = 1; i < ref_size; i++)
            {
                if (ref_less (ref[i], ref[min_i]))
                {
                    min_i = i;
                }
            }
            HeapItem want = ref[min_i];
            ref[min_i] = ref[--ref_size];
            HeapItem got;
            if (heap_pop_min (h, &got) != HEAP_OK
                || got.cost != want.cost || got.state != want.state)
            {
                mismatches++;
            }
        }
        if (heap_size (h) != ref_size)
        {
            mismatches++;
        }
    }
    CHECK (mismatches == 0);
    heap_free (h);
}

/* A capacity whose byte size can't fit in size_t is refused, and *out is
 * cleared even though it held a valid heap before the call. */
static void test_overflow (void)
{
    MinHeap *h = NULL;
    CHECK (heap_create (0, &h) == HEAP_OK);
    MinHeap *h2 = h;   /* non-NULL, so the check below means something */
    CHECK (heap_create (SIZE_MAX, &h2) == HEAP_ERR_OVERFLOW);
    CHECK (h2 == NULL);
    CHECK (heap_size (h) == 0);   /* the original heap is untouched */
    heap_free (h);
}

static void test_null_handling (void)
{
    HeapItem item = {1, 2};
    MinHeap *h = NULL;
    CHECK (heap_create (0, NULL) == HEAP_ERR_NULL);
    CHECK (heap_push (NULL, 1, 1) == HEAP_ERR_NULL);
    CHECK (heap_pop_min (NULL, &item) == HEAP_ERR_NULL);
    CHECK (item.cost == 1 && item.state == 2);   /* out untouched */
    CHECK (heap_pop_min (NULL, NULL) == HEAP_ERR_NULL);
    CHECK (heap_create (0, &h) == HEAP_OK);
    CHECK (heap_push (h, 1, 1) == HEAP_OK);
    CHECK (heap_pop_min (h, NULL) == HEAP_ERR_NULL);
    CHECK (heap_size (h) == 1);   /* failed pop changed nothing */
    heap_free (h);
    heap_free (NULL);
    CHECK (heap_size (NULL) == 0);
    CHECK (heap_is_empty (NULL) == 1);
}

int main (void)
{
    test_empty ();
    test_basic_order ();
    test_growth ();
    test_lazy_deletion ();
    test_ties ();
    test_extremes ();
    test_random_against_reference ();
    test_overflow ();
    test_null_handling ();

    printf ("test_heap: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
