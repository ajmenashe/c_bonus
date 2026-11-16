/*
 * B.8: every pointer the visualizer reports must be a true statement about
 * memory. A sink checks each event as it arrives, while the array is live:
 *
 *  - every pointer is inside the array, or exactly one past it only where
 *    Ex2's code makes such a pointer (quick sort's p + 1 and an empty
 *    slice's start); never before the array;
 *  - consecutive cells are sizeof(BusLine) bytes apart (cur + 1, swaps);
 *  - bubble: start and end never move, start <= cur < last <= end, a swap
 *    happens exactly when strcmp > 0, and there are n(n-1)/2 comparisons;
 *  - quick: pivot == end, start <= boundary <= cur < pivot, the keys in
 *    [start, boundary) are < pivot and in [boundary, cur) are >= pivot, the
 *    reported keys are the cells' real keys, every swap is (boundary, cur)
 *    or (boundary, pivot), and after each partition p splits its slice.
 *
 * Usage: test_viz_addresses   (exit code 0 = all checks passed)
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "viz_check.h"
#include "viz_sorts.h"

#define MAX_N 200

static const int SIZES[] = {1, 2, 3, 4, 5, 8, 13, 20, 50, 200};
#define N_SIZES ((int) (sizeof (SIZES) / sizeof (SIZES[0])))
#define SEEDS 4

typedef struct AddrCtx
{
    const BusLine *base;
    int n;
    SortType key;
    const char *label;
    long events;
    long compares;
    long swaps;
    int pending_swap;     /* bubble: the last COMPARE said "swap" */
    long pointers;        /* pointer values checked */
} AddrCtx;

/* Index of p as an integer, computed without pointer comparisons (so even a
 * wildly wrong pointer is reported, not undefined behaviour). */
static long index_of (const AddrCtx *ctx, const BusLine *p)
{
    intptr_t diff = (intptr_t) (uintptr_t) p - (intptr_t) (uintptr_t) ctx->base;
    if (diff % (intptr_t) sizeof (BusLine) != 0)
    {
        return -1000000; /* not on a cell boundary */
    }
    return (long) (diff / (intptr_t) sizeof (BusLine));
}

static const BusLine *ptr (const VizEvent *event, const char *name)
{
    for (int k = 0; k < event->n_ptrs; k++)
    {
        if (strcmp (event->ptrs[k].name, name) == 0)
        {
            return event->ptrs[k].at;
        }
    }
    return NULL;
}

/* Every pointer: on a cell boundary, inside the array, or one past where allowed. */
static void check_all_pointers (AddrCtx *ctx, const VizEvent *event)
{
    for (int k = 0; k < event->n_ptrs; k++)
    {
        const char *name = event->ptrs[k].name;
        long i = index_of (ctx, event->ptrs[k].at);
        int one_past_ok = event->algo == VIZ_ALGO_QUICK
                          && (strcmp (name, "p + 1") == 0
                              || ((event->type == VIZ_CALL_BEGIN || event->type == VIZ_CALL_BASE)
                                  && strcmp (name, "start") == 0));
        ctx->pointers++;
        CHECK (i >= 0 && (i < ctx->n || (i == ctx->n && one_past_ok)),
               "%s: pointer %s at index %ld (array has %d cells, one past allowed: %d)",
               ctx->label, name, i, ctx->n, one_past_ok);
    }
}

static void check_bubble (AddrCtx *ctx, const VizEvent *event)
{
    long start = index_of (ctx, ptr (event, "start"));
    long end = index_of (ctx, ptr (event, "end"));
    CHECK (start == 0 && end == ctx->n - 1, "%s: start/end moved to [%ld]/[%ld]",
           ctx->label, start, end);

    if (event->type == VIZ_COMPARE || event->type == VIZ_SWAP)
    {
        long last = index_of (ctx, ptr (event, "last"));
        long cur = index_of (ctx, ptr (event, "cur"));
        long next = index_of (ctx, ptr (event, "cur + 1"));
        CHECK (0 <= cur && cur < last && last <= ctx->n - 1,
               "%s: not start <= cur < last <= end (cur [%ld], last [%ld])", ctx->label, cur, last);
        CHECK (next == cur + 1 && event->a == ptr (event, "cur") && event->b == ptr (event, "cur + 1"),
               "%s: cur + 1 / a / b don't match", ctx->label);
        CHECK ((const char *) event->b - (const char *) event->a == (ptrdiff_t) sizeof (BusLine),
               "%s: cur + 1 is not sizeof(BusLine) bytes after cur", ctx->label);
    }
    if (event->type == VIZ_COMPARE)
    {
        int real = strcmp (event->a->name, event->b->name);
        ctx->compares++;
        CHECK ((real > 0) == (event->cmp > 0) && (real < 0) == (event->cmp < 0),
               "%s: reported strcmp %d, real %d", ctx->label, event->cmp, real);
        CHECK (!ctx->pending_swap, "%s: a swap was announced but never happened", ctx->label);
        ctx->pending_swap = event->cmp > 0;
    }
    else if (event->type == VIZ_SWAP)
    {
        ctx->swaps++;
        CHECK (ctx->pending_swap, "%s: swap without a compare saying > 0", ctx->label);
        CHECK (strcmp (event->a->name, event->b->name) <= 0,
               "%s: after the swap the pair is still out of order", ctx->label);
        ctx->pending_swap = 0;
    }
    else if (event->type == VIZ_PASS_END || event->type == VIZ_SORT_END)
    {
        CHECK (!ctx->pending_swap, "%s: a swap was announced but never happened", ctx->label);
    }
}

static void check_quick (AddrCtx *ctx, const VizEvent *event)
{
    const BusLine *start_p = ptr (event, "start");
    const BusLine *end_p = ptr (event, "end");
    long start = index_of (ctx, start_p);
    long end = index_of (ctx, end_p);

    if (event->type == VIZ_COMPARE)
    {
        long pivot = index_of (ctx, ptr (event, "pivot"));
        long boundary = index_of (ctx, ptr (event, "boundary"));
        long cur = index_of (ctx, ptr (event, "cur"));
        int pivot_key = viz_key (&ctx->base[pivot], ctx->key);
        ctx->compares++;
        CHECK (pivot == end, "%s: pivot [%ld] is not end [%ld]", ctx->label, pivot, end);
        CHECK (start <= boundary && boundary <= cur && cur < pivot,
               "%s: not start <= boundary <= cur < pivot ([%ld] [%ld] [%ld] [%ld])",
               ctx->label, start, boundary, cur, pivot);
        CHECK (event->a == ptr (event, "cur") && event->b == ptr (event, "pivot"),
               "%s: compare cells are not cur and pivot", ctx->label);
        CHECK (event->key_a == viz_key (&ctx->base[cur], ctx->key) && event->key_b == pivot_key,
               "%s: reported keys %d, %d are not the cells' keys", ctx->label,
               event->key_a, event->key_b);
        CHECK (event->cmp == (event->key_a < event->key_b), "%s: cmp is not key_a < key_b",
               ctx->label);
        for (long i = start; i < cur; i++)
        {
            int key = viz_key (&ctx->base[i], ctx->key);
            if (i < boundary)
            {
                CHECK (key < pivot_key, "%s: [%ld] key %d in the < pivot region (pivot %d)",
                       ctx->label, i, key, pivot_key);
            }
            else
            {
                CHECK (key >= pivot_key, "%s: [%ld] key %d in the >= pivot region (pivot %d)",
                       ctx->label, i, key, pivot_key);
            }
        }
    }
    else if (event->type == VIZ_SWAP)
    {
        long a = index_of (ctx, event->a);
        long b = index_of (ctx, event->b);
        long boundary = index_of (ctx, ptr (event, "boundary"));
        ctx->swaps++;
        CHECK (a == boundary, "%s: swap's first cell [%ld] is not boundary [%ld]", ctx->label,
               a, boundary);
        if (event->swap_kind == VIZ_SWAP_PIVOT)
        {
            CHECK (b == end && b == index_of (ctx, ptr (event, "pivot")),
                   "%s: final swap's second cell [%ld] is not the pivot", ctx->label, b);
        }
        else
        {
            CHECK (b == index_of (ctx, ptr (event, "cur")) && a <= b,
                   "%s: loop swap is not (boundary, cur)", ctx->label);
        }
    }
    else if (event->type == VIZ_PARTITION_END)
    {
        long p = index_of (ctx, ptr (event, "p"));
        CHECK (start <= p && p <= end, "%s: p [%ld] outside [%ld..%ld]", ctx->label, p, start, end);
        if (start <= p && p <= end)
        {
            int p_key = viz_key (&ctx->base[p], ctx->key);
            for (long i = start; i <= end; i++)
            {
                int key = viz_key (&ctx->base[i], ctx->key);
                CHECK (i < p ? key < p_key : (i == p || key >= p_key),
                       "%s: after partition [%ld] key %d on the wrong side of p [%ld] key %d",
                       ctx->label, i, key, p, p_key);
            }
        }
    }
    else if (event->type == VIZ_RECURSE)
    {
        const BusLine *p = ptr (event, "p");
        const BusLine *side = ptr (event, strcmp (event->label, "left") == 0 ? "p - 1" : "p + 1");
        long step = strcmp (event->label, "left") == 0 ? -1 : 1;
        CHECK (index_of (ctx, side) - index_of (ctx, p) == step,
               "%s: %s is not one element from p", ctx->label, event->label);
    }
    else if (event->type == VIZ_CALL_BASE)
    {
        CHECK (start >= end, "%s: base case with start [%ld] < end [%ld]", ctx->label, start, end);
    }
}

static void address_sink (const VizEvent *event, void *ctx_v)
{
    AddrCtx *ctx = ctx_v;
    ctx->events++;
    check_all_pointers (ctx, event);
    if (event->algo == VIZ_ALGO_BUBBLE)
    {
        check_bubble (ctx, event);
    }
    else
    {
        check_quick (ctx, event);
    }
}

int main (void)
{
    static const SortType KEYS[] = {DISTANCE, DURATION, FREQUENCY};
    BusLine lines[MAX_N];
    char label[96];
    long runs = 0;
    long events = 0;
    long pointers = 0;

    CHECK (sizeof (BusLine) == NAME_LEN + 3 + 3 * sizeof (int),
           "sizeof(BusLine) is %zu, expected name + 3 padding bytes + 3 ints",
           sizeof (BusLine));

    for (int s = 0; s < VIZ_SHAPE_COUNT; s++)
    {
        for (int z = 0; z < N_SIZES; z++)
        {
            int seeds = (s == VIZ_SHAPE_RANDOM || s == VIZ_SHAPE_WIDE) ? SEEDS : 1;
            for (int seed = 1; seed <= seeds; seed++)
            {
                int n = SIZES[z];
                for (int algo = 0; algo < 4; algo++)
                {
                    AddrCtx ctx;
                    memset (&ctx, 0, sizeof (ctx));
                    viz_seed ((uint32_t) (seed * 7919 + n * 104729 + s));
                    viz_make_lines (lines, n, (VizShape) s);
                    ctx.base = lines;
                    ctx.n = n;
                    ctx.label = label;
                    if (algo == 0)
                    {
                        snprintf (label, sizeof (label), "bubble %s n=%d seed=%d",
                                  viz_shape_name ((VizShape) s), n, seed);
                        viz_bubble_sort (lines, lines + n - 1, address_sink, &ctx);
                        CHECK (ctx.compares == (long) n * (n - 1) / 2,
                               "%s: %ld comparisons, expected n(n-1)/2 = %ld", label,
                               ctx.compares, (long) n * (n - 1) / 2);
                    }
                    else
                    {
                        ctx.key = KEYS[algo - 1];
                        snprintf (label, sizeof (label), "quick %s %s n=%d seed=%d",
                                  viz_key_name (ctx.key), viz_shape_name ((VizShape) s), n, seed);
                        viz_quick_sort (lines, lines + n - 1, ctx.key, address_sink, &ctx);
                    }
                    runs++;
                    events += ctx.events;
                    pointers += ctx.pointers;
                }
            }
        }
    }

    printf ("test_viz_addresses: %ld runs, %ld events, %ld pointer values checked\n",
            runs, events, pointers);
    return viz_report ("test_viz_addresses");
}
