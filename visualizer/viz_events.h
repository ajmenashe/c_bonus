#ifndef VIZ_EVENTS_H
#define VIZ_EVENTS_H

/*
 * Events sent by the mirrored sorts in viz_sorts.c.
 *
 * The sorts don't print anything themselves. At each step they fill in a
 * VizEvent and pass it to a "sink" callback. The text renderer
 * (viz_render.c) is one sink; the tests use a collecting sink; a JSON writer
 * can be added later without touching the sorts.
 *
 * All pointers in an event point into the array being sorted, or at most one
 * past its last cell (quick sort's `p + 1` can be). They are const: a sink
 * must only look, never change the array, and must not dereference a
 * pointer that is outside the array.
 */

#include "sort_bus_lines.h" /* BusLine from ex2/, read only */

#define VIZ_MAX_PTRS 8

typedef enum VizAlgo
{
    VIZ_ALGO_BUBBLE = 0,
    VIZ_ALGO_QUICK
} VizAlgo;

typedef enum VizEventType
{
    VIZ_SORT_BEGIN, /* before the first step. label = algorithm name */
    VIZ_PASS_BEGIN, /* bubble: outer check `last > start` was true */
    VIZ_COMPARE,    /* bubble: names of a and b compared, cmp = strcmp.
                       quick: cur (a) and pivot (b), key_a < key_b in cmp */
    VIZ_SWAP,       /* the contents of a and b were just exchanged */
    VIZ_PASS_END,   /* bubble: inner check `cur < last` was false */
    VIZ_SORT_END,   /* the sort returned */

    /* Quick sort only. */
    VIZ_CALL_BEGIN,      /* bus_quick_sort(start, end) was entered */
    VIZ_CALL_BASE,       /* `start >= end` was true: the call returns */
    VIZ_PARTITION_BEGIN, /* pivot = end, boundary = start */
    VIZ_PARTITION_END,   /* partition returned p (== boundary) */
    VIZ_RECURSE,         /* about to call bus_quick_sort; label "left"/"right" */
    VIZ_SKIP_LEFT        /* `p > start` was false: no left call */
} VizEventType;

typedef enum VizSwapKind
{
    VIZ_SWAP_LOOP = 0, /* bubble's swap, or quick's swap_lines(boundary, cur) */
    VIZ_SWAP_PIVOT     /* quick's final swap_lines(boundary, pivot) */
} VizSwapKind;

/* One named pointer, for example {"cur", 0x1024}. */
typedef struct VizPtr
{
    const char *name;
    const BusLine *at;
} VizPtr;

typedef struct VizEvent
{
    VizEventType type;
    VizAlgo algo;
    const char *label;       /* SORT_BEGIN: algorithm name; RECURSE: "left"/"right" */
    int pass;                /* bubble: 1-based outer pass, 0 when not in a pass */
    int depth;               /* quick: 1 for the first call, +1 per recursion */
    VizPtr ptrs[VIZ_MAX_PTRS];
    int n_ptrs;
    const BusLine *a;        /* COMPARE / SWAP: left cell (quick COMPARE: cur) */
    const BusLine *b;        /* COMPARE / SWAP: right cell (quick COMPARE: pivot) */
    int cmp;                 /* bubble COMPARE: raw strcmp result.
                                quick COMPARE: 1 if key_a < key_b, else 0 */
    int key_a;               /* quick COMPARE: get_value(cur) */
    int key_b;               /* quick COMPARE: get_value(pivot) */
    const char *key_name;    /* quick: "distance", "duration" or "frequency" */
    VizSwapKind swap_kind;   /* SWAP */
} VizEvent;

typedef void (*VizSink) (const VizEvent *event, void *ctx);

#endif /* VIZ_EVENTS_H */
