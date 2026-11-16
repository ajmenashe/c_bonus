/*
 * B.8: the visualizer's mirrors (visualizer/viz_sorts.c) against the REAL
 * Ex2 sorts (ex2/sort_bus_lines.c, unchanged, compiled with the hooks in
 * ex2_trace_hooks.h).
 *
 *  1. Final arrays: viz_bubble_sort / viz_quick_sort give exactly the same
 *     array as bus_bubble_sort / bus_quick_sort, and Ex2's own checkers
 *     (is_sorted_by_*, is_equal) accept it.
 *  2. Every partition: at each PARTITION_BEGIN of the mirror, the real
 *     partition() runs on a copy of the same slice; its p and resulting
 *     slice must equal the mirror's PARTITION_END.
 *  3. Every step: the real code's comparisons, seen through the hooks, must
 *     be the mirror's COMPARE events in the same order: the same cells, the
 *     same keys, and the same whole array at that moment.
 *
 * Usage: test_viz_mirror   (exit code 0 = all checks passed)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ex2_trace_hooks.h"
#include "test_bus_lines.h"
#include "viz_check.h"
#include "viz_sorts.h"

#define MAX_N 200
#define PART3_MAX_N 50

static const int SIZES[] = {1, 2, 3, 4, 5, 8, 13, 20, 50, 200};
#define N_SIZES ((int) (sizeof (SIZES) / sizeof (SIZES[0])))
#define SEEDS 4

static const SortType KEYS[] = {DISTANCE, DURATION, FREQUENCY};

/* ------------------------------------------------------------------------ */
/* One recorded step: which cells, which keys, and the array's fingerprint.  */
/* ------------------------------------------------------------------------ */

typedef struct Step
{
    long a;          /* bubble: cur; quick: cur */
    long b;          /* bubble: cur + 1; quick: pivot */
    int key_a;       /* quick only */
    int key_b;       /* quick only */
    uint64_t state;  /* viz_hash_lines of the whole array at that moment */
} Step;

typedef struct Trace
{
    Step *steps;
    long len;
    long cap;
    int overflow;
} Trace;

static void trace_init (Trace *t, long cap)
{
    t->steps = malloc ((size_t) cap * sizeof (Step));
    t->len = 0;
    t->cap = t->steps != NULL ? cap : 0;
    t->overflow = 0;
}

static void trace_push (Trace *t, Step s)
{
    if (t->len < t->cap)
    {
        t->steps[t->len++] = s;
    }
    else
    {
        t->overflow = 1;
    }
}

/* ------------------------------------------------------------------------ */
/* The hooks called by the real Ex2 code.                                    */
/* ------------------------------------------------------------------------ */

static const BusLine *g_base;  /* array being traced; NULL = not recording */
static int g_n;
static Trace g_real;

/* Quick sort reads two keys per comparison: hold the first until the second. */
static int g_have_pending;
static Step g_pending;

int viz_trace_strcmp (const char *a, const char *b)
{
    int result = strcmp (a, b); /* the real strcmp: this file has no macro */
    if (g_base != NULL)
    {
        /* name is BusLine's first member: its address is the cell's address. */
        Step s = {(const BusLine *) (const void *) a - g_base,
                  (const BusLine *) (const void *) b - g_base, 0, 0,
                  viz_hash_lines (g_base, g_n)};
        trace_push (&g_real, s);
    }
    return result;
}

SortType viz_trace_key (const BusLine *line, SortType sort_type)
{
    if (g_base != NULL)
    {
        long index = line - g_base;
        int key = viz_key (line, sort_type);
        uint64_t state = viz_hash_lines (g_base, g_n);
        if (!g_have_pending)
        {
            g_pending.a = index;
            g_pending.key_a = key;
            g_pending.state = state;
            g_have_pending = 1;
        }
        else
        {
            /* C doesn't fix which side of `<` is read first, but cur < pivot
             * always, so the pivot is the higher index. */
            Step s = g_pending;
            CHECK (s.state == state, "array changed between the two key reads of one comparison");
            if (index > s.a)
            {
                s.b = index;
                s.key_b = key;
            }
            else
            {
                s.b = s.a;
                s.key_b = s.key_a;
                s.a = index;
                s.key_a = key;
            }
            trace_push (&g_real, s);
            g_have_pending = 0;
        }
    }
    return sort_type;
}

/* ------------------------------------------------------------------------ */
/* Sinks for the mirror.                                                     */
/* ------------------------------------------------------------------------ */

typedef struct MirrorCtx
{
    const BusLine *base;
    int n;
    SortType key;
    Trace trace;               /* the mirror's COMPARE events */
    BusLine slice_copy[MAX_N]; /* part 2: real partition() runs on this */
    long real_p;               /* offset of the real p in the slice; -1 = none */
    long partitions;
} MirrorCtx;

static void record_compares (const VizEvent *event, void *ctx_v)
{
    MirrorCtx *ctx = ctx_v;
    if (event->type == VIZ_COMPARE)
    {
        Step s = {event->a - ctx->base, event->b - ctx->base,
                  event->algo == VIZ_ALGO_QUICK ? event->key_a : 0,
                  event->algo == VIZ_ALGO_QUICK ? event->key_b : 0,
                  viz_hash_lines (ctx->base, ctx->n)};
        trace_push (&ctx->trace, s);
    }
}

static const BusLine *find_ptr (const VizEvent *event, const char *name)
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

/* Part 2: compare every mirror partition with the real partition(). */
static void check_partitions (const VizEvent *event, void *ctx_v)
{
    MirrorCtx *ctx = ctx_v;
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");

    if (event->type == VIZ_PARTITION_BEGIN)
    {
        long len = end - start + 1;
        memcpy (ctx->slice_copy, start, (size_t) len * sizeof (BusLine));
        BusLine *real_p = partition (ctx->slice_copy, ctx->slice_copy + len - 1, ctx->key);
        ctx->real_p = real_p - ctx->slice_copy;
    }
    else if (event->type == VIZ_PARTITION_END)
    {
        const BusLine *p = find_ptr (event, "p");
        long len = end - start + 1;
        ctx->partitions++;
        CHECK (ctx->real_p == p - start,
               "partition of [%ld..%ld]: real p at +%ld, mirror p at +%ld",
               (long) (start - ctx->base), (long) (end - ctx->base), ctx->real_p,
               (long) (p - start));
        CHECK (viz_same_lines (ctx->slice_copy, start, (int) len),
               "partition of [%ld..%ld]: real and mirror slices differ afterwards",
               (long) (start - ctx->base), (long) (end - ctx->base));
        ctx->real_p = -1;
    }
}

/* ------------------------------------------------------------------------ */
/* The three parts.                                                          */
/* ------------------------------------------------------------------------ */

static int (*const IS_SORTED[]) (const BusLine *, const BusLine *) = {
    is_sorted_by_distance, is_sorted_by_duration, is_sorted_by_frequency};

/* 1. Final arrays, bubble and quick (every key). */
static void part1_final_arrays (const BusLine *input, int n, const char *label)
{
    BusLine real[MAX_N];
    BusLine mirror[MAX_N];

    memcpy (real, input, (size_t) n * sizeof (BusLine));
    memcpy (mirror, input, (size_t) n * sizeof (BusLine));
    bus_bubble_sort (real, real + n - 1);
    viz_bubble_sort (mirror, mirror + n - 1, NULL, NULL);
    CHECK (viz_same_lines (real, mirror, n), "%s: bubble final arrays differ", label);
    CHECK (is_sorted_by_name (mirror, mirror + n - 1), "%s: bubble mirror not sorted by name", label);
    CHECK (is_equal (mirror, mirror + n - 1, input, input + n - 1),
           "%s: bubble mirror lost or changed lines", label);

    for (int k = 0; k < 3; k++)
    {
        memcpy (real, input, (size_t) n * sizeof (BusLine));
        memcpy (mirror, input, (size_t) n * sizeof (BusLine));
        bus_quick_sort (real, real + n - 1, KEYS[k]);
        viz_quick_sort (mirror, mirror + n - 1, KEYS[k], NULL, NULL);
        CHECK (viz_same_lines (real, mirror, n), "%s: quick (%s) final arrays differ", label,
               viz_key_name (KEYS[k]));
        CHECK (IS_SORTED[k] (mirror, mirror + n - 1), "%s: quick (%s) mirror not sorted", label,
               viz_key_name (KEYS[k]));
        CHECK (is_equal (mirror, mirror + n - 1, input, input + n - 1),
               "%s: quick (%s) mirror lost or changed lines", label, viz_key_name (KEYS[k]));
    }
}

/* 2. Every partition against the real partition(). Returns the count. */
static long part2_partitions (const BusLine *input, int n, const char *label)
{
    long total = 0;
    for (int k = 0; k < 3; k++)
    {
        BusLine mirror[MAX_N];
        MirrorCtx ctx;
        memset (&ctx, 0, sizeof (ctx));
        memcpy (mirror, input, (size_t) n * sizeof (BusLine));
        ctx.base = mirror;
        ctx.n = n;
        ctx.key = KEYS[k];
        ctx.real_p = -1;
        viz_quick_sort (mirror, mirror + n - 1, KEYS[k], check_partitions, &ctx);
        CHECK (ctx.real_p == -1, "%s: a PARTITION_BEGIN had no PARTITION_END", label);
        total += ctx.partitions;
    }
    return total;
}

/* Compares two traces step by step. Returns the number of steps compared. */
static long compare_traces (const Trace *real, const Trace *mirror, int quick,
                            const char *label)
{
    CHECK (!real->overflow && !mirror->overflow, "%s: trace buffer too small", label);
    CHECK (real->len == mirror->len, "%s: real code made %ld comparisons, mirror %ld",
           label, real->len, mirror->len);
    long len = real->len < mirror->len ? real->len : mirror->len;
    for (long i = 0; i < len; i++)
    {
        const Step *r = &real->steps[i];
        const Step *m = &mirror->steps[i];
        CHECK (r->a == m->a && r->b == m->b,
               "%s step %ld: real compares [%ld] with [%ld], mirror [%ld] with [%ld]",
               label, i + 1, r->a, r->b, m->a, m->b);
        if (quick)
        {
            CHECK (r->key_a == m->key_a && r->key_b == m->key_b,
                   "%s step %ld: real keys %d < %d, mirror keys %d < %d", label, i + 1,
                   r->key_a, r->key_b, m->key_a, m->key_b);
        }
        CHECK (r->state == m->state, "%s step %ld: the array differs at this comparison",
               label, i + 1);
    }
    return len;
}

/* 3. Every step, through the hooks. Returns the number of steps compared. */
static long part3_steps (const BusLine *input, int n, const char *label)
{
    long cap = (long) n * n + 1;
    long steps = 0;
    BusLine real[MAX_N];
    BusLine mirror[MAX_N];
    MirrorCtx ctx;
    char sub[96];

    for (int algo = 0; algo < 4; algo++) /* 0 = bubble, 1-3 = quick by key */
    {
        int quick = algo > 0;
        SortType key = quick ? KEYS[algo - 1] : DISTANCE;

        memcpy (real, input, (size_t) n * sizeof (BusLine));
        memcpy (mirror, input, (size_t) n * sizeof (BusLine));
        trace_init (&g_real, cap);
        memset (&ctx, 0, sizeof (ctx));
        ctx.base = mirror;
        ctx.n = n;
        trace_init (&ctx.trace, cap);
        CHECK (g_real.steps != NULL && ctx.trace.steps != NULL, "out of memory");
        if (g_real.steps == NULL || ctx.trace.steps == NULL)
        {
            free (g_real.steps);
            free (ctx.trace.steps);
            return steps;
        }

        g_base = real;
        g_n = n;
        g_have_pending = 0;
        if (quick)
        {
            bus_quick_sort (real, real + n - 1, key);
        }
        else
        {
            bus_bubble_sort (real, real + n - 1);
        }
        g_base = NULL;
        CHECK (!g_have_pending, "%s: odd number of key reads in the real quick sort", label);

        if (quick)
        {
            viz_quick_sort (mirror, mirror + n - 1, key, record_compares, &ctx);
        }
        else
        {
            viz_bubble_sort (mirror, mirror + n - 1, record_compares, &ctx);
        }

        snprintf (sub, sizeof (sub), "%s %s", label, quick ? viz_key_name (key) : "bubble");
        steps += compare_traces (&g_real, &ctx.trace, quick, sub);
        free (g_real.steps);
        free (ctx.trace.steps);
    }
    return steps;
}

/* The example arrays from B.4 and B.6, hand-checked in docs/part-b/. */
static void known_examples (void)
{
    BusLine b6[] = {{"Dan", 30, 25, 10}, {"Alice", 10, 15, 5}, {"Charlie", 40, 35, 20},
                    {"Eve", 50, 45, 15}, {"Bob", 20, 20, 8}};
    MirrorCtx ctx;

    /* B.6: partitions return p = [1], [2], [3], in that order. */
    memset (&ctx, 0, sizeof (ctx));
    ctx.base = b6;
    ctx.n = 5;
    ctx.key = DISTANCE;
    ctx.real_p = -1;
    viz_quick_sort (b6, b6 + 4, DISTANCE, check_partitions, &ctx);
    CHECK (ctx.partitions == 3, "B.6 example: expected 3 partitions, got %ld", ctx.partitions);
    const char *want[] = {"Alice", "Bob", "Dan", "Charlie", "Eve"};
    for (int i = 0; i < 5; i++)
    {
        CHECK (strcmp (b6[i].name, want[i]) == 0, "B.6 example: [%d] is %s, expected %s",
               i, b6[i].name, want[i]);
    }

    /* B.4: Dan, Alice, Charlie by name. */
    BusLine b4[] = {{"Dan", 12, 15, 5}, {"Alice", 7, 12, 3}, {"Charlie", 20, 23, 8}};
    viz_bubble_sort (b4, b4 + 2, NULL, NULL);
    CHECK (strcmp (b4[0].name, "Alice") == 0 && strcmp (b4[1].name, "Charlie") == 0
           && strcmp (b4[2].name, "Dan") == 0, "B.4 example: wrong final order");
}

int main (void)
{
    BusLine input[MAX_N];
    char label[64];
    long arrays = 0;
    long partitions = 0;
    long steps = 0;

    known_examples ();

    for (int s = 0; s < VIZ_SHAPE_COUNT; s++)
    {
        for (int z = 0; z < N_SIZES; z++)
        {
            /* Fixed shapes are the same for every seed: run them once. */
            int seeds = (s == VIZ_SHAPE_RANDOM || s == VIZ_SHAPE_WIDE) ? SEEDS : 1;
            for (int seed = 1; seed <= seeds; seed++)
            {
                int n = SIZES[z];
                viz_seed ((uint32_t) (seed * 7919 + n * 104729 + s));
                viz_make_lines (input, n, (VizShape) s);
                snprintf (label, sizeof (label), "%s n=%d seed=%d",
                          viz_shape_name ((VizShape) s), n, seed);
                part1_final_arrays (input, n, label);
                partitions += part2_partitions (input, n, label);
                /* Step by step costs O(n) per comparison; n <= 50 keeps the
                 * whole test fast enough for CI and ASan. */
                if (n <= PART3_MAX_N)
                {
                    steps += part3_steps (input, n, label);
                }
                arrays++;
            }
        }
    }

    printf ("test_viz_mirror: %ld input arrays x (bubble + quick by 3 keys)\n", arrays);
    printf ("  part 2: %ld mirror partitions matched the real partition()\n", partitions);
    printf ("  part 3: %ld comparisons matched the real code step by step\n", steps);
    return viz_report ("test_viz_mirror");
}
