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

/*
 * Mirror of ex2's bus_quick_sort (Lomuto partition, pivot = end, recursion
 * on [start, p - 1] and [p + 1, end]), reporting every step to `sink`.
 * `end` is inclusive. `sink` may be NULL.
 */
void viz_quick_sort (BusLine *start, BusLine *end, SortType sort_type,
                     VizSink sink, void *ctx);

/*
 * Mirror of ex2's partition. Returns p, the pivot's final position.
 * `depth` is only used to label the events.
 */
BusLine *viz_partition (BusLine *start, BusLine *end, SortType sort_type,
                        VizSink sink, void *ctx, int depth);

/* "distance", "duration" or "frequency". */
const char *viz_key_name (SortType sort_type);

#endif /* VIZ_SORTS_H */
