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
 * All pointers in an event point into the array being sorted. They are
 * const: a sink must only look, never change the array.
 */

#include "sort_bus_lines.h" /* BusLine from ex2/, read only */

#define VIZ_MAX_PTRS 8

typedef enum VizEventType
{
    VIZ_SORT_BEGIN, /* before the first loop check. label = algorithm name */
    VIZ_PASS_BEGIN, /* bubble: outer check `last > start` was true */
    VIZ_COMPARE,    /* cells a and b were compared; cmp = the result */
    VIZ_SWAP,       /* the contents of a and b were just exchanged */
    VIZ_PASS_END,   /* bubble: inner check `cur < last` was false */
    VIZ_SORT_END    /* the sort returned */
} VizEventType;

/* One named pointer, for example {"cur", 0x1024}. */
typedef struct VizPtr
{
    const char *name;
    const BusLine *at;
} VizPtr;

typedef struct VizEvent
{
    VizEventType type;
    const char *label;       /* VIZ_SORT_BEGIN only, else NULL */
    int pass;                /* 1-based outer pass, 0 when not in a pass */
    VizPtr ptrs[VIZ_MAX_PTRS];
    int n_ptrs;
    const BusLine *a;        /* VIZ_COMPARE / VIZ_SWAP: left cell */
    const BusLine *b;        /* VIZ_COMPARE / VIZ_SWAP: right cell */
    int cmp;                 /* VIZ_COMPARE: raw strcmp result */
} VizEvent;

typedef void (*VizSink) (const VizEvent *event, void *ctx);

#endif /* VIZ_EVENTS_H */
