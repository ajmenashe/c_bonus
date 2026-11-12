#include "heap.h"

#include <stdint.h>
#include <stdlib.h>

#define HEAP_DEFAULT_CAPACITY 16

struct MinHeap
{
    HeapItem *items;
    size_t size;
    size_t capacity;
};

/* Largest capacity whose byte size still fits in size_t. */
#define HEAP_MAX_CAPACITY (SIZE_MAX / sizeof (HeapItem))

/* a comes before b: lower cost, then lower state. Comparisons only, so no
 * overflow for any int values. */
static int item_less (const HeapItem *a, const HeapItem *b)
{
    if (a->cost != b->cost)
    {
        return a->cost < b->cost;
    }
    return a->state < b->state;
}

static void swap_items (HeapItem *a, HeapItem *b)
{
    HeapItem temp = *a;
    *a = *b;
    *b = temp;
}

static void sift_up (HeapItem *items, size_t i)
{
    while (i > 0)
    {
        size_t parent = (i - 1) / 2;
        if (!item_less (&items[i], &items[parent]))
        {
            return;
        }
        swap_items (&items[i], &items[parent]);
        i = parent;
    }
}

static void sift_down (HeapItem *items, size_t size, size_t i)
{
    for (;;)
    {
        /* i < size <= HEAP_MAX_CAPACITY, so 2 * i + 2 can't overflow. */
        size_t left = 2 * i + 1;
        size_t right = left + 1;
        size_t smallest = i;
        if (left < size && item_less (&items[left], &items[smallest]))
        {
            smallest = left;
        }
        if (right < size && item_less (&items[right], &items[smallest]))
        {
            smallest = right;
        }
        if (smallest == i)
        {
            return;
        }
        swap_items (&items[i], &items[smallest]);
        i = smallest;
    }
}

HeapStatus heap_create (size_t initial_capacity, MinHeap **out)
{
    if (out == NULL)
    {
        return HEAP_ERR_NULL;
    }
    *out = NULL;
    if (initial_capacity == 0)
    {
        initial_capacity = HEAP_DEFAULT_CAPACITY;
    }
    if (initial_capacity > HEAP_MAX_CAPACITY)
    {
        return HEAP_ERR_OVERFLOW;
    }
    MinHeap *heap = malloc (sizeof (*heap));
    if (heap == NULL)
    {
        return HEAP_ERR_NOMEM;
    }
    heap->items = malloc (initial_capacity * sizeof (HeapItem));
    if (heap->items == NULL)
    {
        free (heap);
        return HEAP_ERR_NOMEM;
    }
    heap->size = 0;
    heap->capacity = initial_capacity;
    *out = heap;
    return HEAP_OK;
}

void heap_free (MinHeap *heap)
{
    if (heap == NULL)
    {
        return;
    }
    free (heap->items);
    free (heap);
}

/* Doubles the capacity (or sets it to the default if it is 0). On failure the
 * heap is unchanged. */
static HeapStatus grow (MinHeap *heap)
{
    size_t new_capacity;
    if (heap->capacity == 0)
    {
        new_capacity = HEAP_DEFAULT_CAPACITY;
    }
    else
    {
        if (heap->capacity > HEAP_MAX_CAPACITY / 2)
        {
            return HEAP_ERR_OVERFLOW;
        }
        new_capacity = heap->capacity * 2;
    }
    HeapItem *bigger = realloc (heap->items, new_capacity * sizeof (HeapItem));
    if (bigger == NULL)
    {
        return HEAP_ERR_NOMEM;   /* heap->items is still valid */
    }
    heap->items = bigger;
    heap->capacity = new_capacity;
    return HEAP_OK;
}

HeapStatus heap_push (MinHeap *heap, int cost, int state)
{
    if (heap == NULL)
    {
        return HEAP_ERR_NULL;
    }
    if (heap->size == heap->capacity)
    {
        HeapStatus status = grow (heap);
        if (status != HEAP_OK)
        {
            return status;
        }
    }
    heap->items[heap->size].cost = cost;
    heap->items[heap->size].state = state;
    sift_up (heap->items, heap->size);
    heap->size++;
    return HEAP_OK;
}

HeapStatus heap_pop_min (MinHeap *heap, HeapItem *out)
{
    if (heap == NULL || out == NULL)
    {
        return HEAP_ERR_NULL;
    }
    if (heap->size == 0)
    {
        return HEAP_ERR_EMPTY;
    }
    *out = heap->items[0];
    heap->size--;
    if (heap->size > 0)
    {
        heap->items[0] = heap->items[heap->size];
        sift_down (heap->items, heap->size, 0);
    }
    return HEAP_OK;
}

int heap_is_empty (const MinHeap *heap)
{
    return heap == NULL || heap->size == 0;
}

size_t heap_size (const MinHeap *heap)
{
    return heap == NULL ? 0 : heap->size;
}
