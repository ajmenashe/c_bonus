#ifndef ROUTER_HEAP_H
#define ROUTER_HEAP_H

/*
 * Array-based binary min-heap of (cost, state) items, for Dijkstra.
 *
 * Lazy deletion: there is no decrease-key. When a state's cost improves,
 * push it again. The heap may then hold the same state several times, and
 * the caller skips stale items when it pops them. The heap doesn't check
 * states: every pushed state must be in [0, n), where n is the length of dist.
 *
 *     HeapItem item;
 *     while (heap_pop_min (h, &item) == HEAP_OK)
 *     {
 *         if (item.cost > dist[item.state])
 *             continue;              // stale: a cheaper copy was popped already
 *         ...relax the edges of item.state...
 *     }
 *
 * Order: lowest cost first; equal costs pop in increasing state order, so the
 * pop order is fully deterministic.
 *
 * Every function that can fail returns a HeapStatus. On error nothing changes:
 * the heap and any output argument are left as they were, except that
 * heap_create sets *out to NULL.
 */

#include <stddef.h>

typedef struct HeapItem
{
    int cost;
    int state;
} HeapItem;

typedef struct MinHeap MinHeap;   /* opaque */

typedef enum HeapStatus
{
    HEAP_OK = 0,
    HEAP_ERR_NULL,      /* a required pointer argument was NULL */
    HEAP_ERR_NOMEM,     /* malloc/realloc failed; heap unchanged */
    HEAP_ERR_EMPTY,     /* pop on an empty heap */
    HEAP_ERR_OVERFLOW   /* capacity would overflow size_t */
} HeapStatus;

/* Creates an empty heap in *out. initial_capacity 0 means a default (16).
 * On error *out is set to NULL (if out isn't NULL). */
HeapStatus heap_create (size_t initial_capacity, MinHeap **out);

/* Frees the heap and its array. NULL is a no-op. */
void heap_free (MinHeap *heap);

/* Adds (cost, state). Grows the array (doubling) when full. */
HeapStatus heap_push (MinHeap *heap, int cost, int state);

/* Removes the minimum item into *out. HEAP_ERR_EMPTY if there is none. */
HeapStatus heap_pop_min (MinHeap *heap, HeapItem *out);

/* 1 if the heap has no items (or heap is NULL), else 0. */
int heap_is_empty (const MinHeap *heap);

/* Number of items (0 if heap is NULL). */
size_t heap_size (const MinHeap *heap);

#endif /* ROUTER_HEAP_H */
