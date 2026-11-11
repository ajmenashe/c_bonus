#ifndef VIZ_SORTS_H
#define VIZ_SORTS_H

#include "viz_events.h"

/*
 * Mirror of ex2's bus_bubble_sort, with the same loops and pointer names
 * (last, cur, cur + 1), that reports every step to `sink`.
 *
 * As in Ex2, `end` points AT the last element, not one past it.
 * `sink` may be NULL (then it just sorts).
 */
void viz_bubble_sort (BusLine *start, BusLine *end, VizSink sink, void *ctx);

#endif /* VIZ_SORTS_H */
