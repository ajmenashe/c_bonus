#ifndef VIZ_RENDER_H
#define VIZ_RENDER_H

/*
 * Text renderer: a VizSink that prints each event as a memory diagram.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "viz_events.h"

/* Deepest quick-sort call whose number is remembered for "back in call N". */
#define VIZ_MAX_DEPTH 64

typedef struct VizView
{
    FILE *out;
    const BusLine *base;      /* first cell of the whole array */
    size_t n;                 /* number of cells */
    int color;                /* 1 = ANSI colours */
    int fake;                 /* 1 = show fake addresses */
    uintptr_t fake_base;      /* fake address of base[0] */
    unsigned char *final;     /* final[i] = 1 once cell i is in place */
    int name_width;           /* widest name, for alignment */
    int step;                 /* comparisons shown so far */
    int swaps;                /* swaps shown so far (self-swaps included) */
    int self_swaps;           /* quick: swaps of a cell with itself */
    int calls;                /* quick: bus_quick_sort calls so far */
    int max_depth;            /* quick: deepest call so far */
    int call_at_depth[VIZ_MAX_DEPTH + 1]; /* quick: call number per depth */
} VizView;

/*
 * Prepares a view of `n` cells starting at `base`. With `fake`, cell i is
 * shown at fake_base + i * sizeof(BusLine); otherwise the real address is
 * shown. Returns 1 on success, 0 on bad arguments, out of memory, or a fake
 * base so high that the fake addresses would overflow.
 */
int viz_view_init (VizView *view, FILE *out, const BusLine *base, size_t n,
                   int color, int fake, uintptr_t fake_base);

void viz_view_free (VizView *view);

/* The VizSink. `ctx` must be a VizView *. */
void viz_render_event (const VizEvent *event, void *ctx);

#endif /* VIZ_RENDER_H */
