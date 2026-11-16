#include "viz_sorts.h"

#include <string.h>

/*
 * Mirrors of the sorts in ex2/sort_bus_lines.c. ex2/ is never modified.
 *
 * Each mirror keeps the original's loop structure, pointer names and swap
 * rule, so the pictures show what the real code does. The tests in tests/c/
 * check this by running the mirror and the real ex2 functions on the same
 * input and comparing the results.
 */

/* Same as ex2's static swap_lines: exchanges the whole structs. */
static void viz_swap_lines (BusLine *a, BusLine *b)
{
    BusLine temp = *a;
    *a = *b;
    *b = temp;
}

static void emit (VizSink sink, void *ctx, const VizEvent *event)
{
    if (sink != NULL)
    {
        sink (event, ctx);
    }
}

static void add_ptr (VizEvent *event, const char *name, const BusLine *at)
{
    if (event->n_ptrs < VIZ_MAX_PTRS)
    {
        event->ptrs[event->n_ptrs].name = name;
        event->ptrs[event->n_ptrs].at = at;
        event->n_ptrs++;
    }
}

/*
 * Builds a bubble-sort event with the pointers that exist at that moment.
 * `last` and `cur` may be NULL. `with_next` adds "cur + 1"; it is only set
 * where the real code evaluates cur + 1 (inside the inner loop).
 */
static VizEvent bubble_event (VizEventType type, int pass,
                              const BusLine *start, const BusLine *end,
                              const BusLine *last, const BusLine *cur,
                              int with_next)
{
    VizEvent event;
    memset (&event, 0, sizeof (event));
    event.type = type;
    event.pass = pass;
    add_ptr (&event, "start", start);
    add_ptr (&event, "end", end);
    if (last != NULL)
    {
        add_ptr (&event, "last", last);
    }
    if (cur != NULL)
    {
        add_ptr (&event, "cur", cur);
        if (with_next)
        {
            add_ptr (&event, "cur + 1", cur + 1);
        }
    }
    return event;
}

/*
 * Original (ex2/sort_bus_lines.c):
 *
 *   for (BusLine *last = end; last > start; last--)
 *       for (BusLine *cur = start; cur < last; cur++)
 *           if (strcmp (cur->name, (cur + 1)->name) > 0)
 *               swap_lines (cur, cur + 1);
 *
 * Differences here, none of which change what happens to the array:
 *  - `cur` is declared before the inner loop so its final value (== last)
 *    can be reported when the pass ends;
 *  - strcmp's result is kept in `cmp` so it can be reported; it is called
 *    exactly once per comparison, like the original;
 *  - events are sent to the sink.
 */
void viz_bubble_sort (BusLine *start, BusLine *end, VizSink sink, void *ctx)
{
    VizEvent event;
    int pass = 0;

    event = bubble_event (VIZ_SORT_BEGIN, 0, start, end, NULL, NULL, 0);
    event.label = "bubble sort (mirror of ex2 bus_bubble_sort)";
    emit (sink, ctx, &event);

    for (BusLine *last = end; last > start; last--)
    {
        pass++;
        event = bubble_event (VIZ_PASS_BEGIN, pass, start, end, last, NULL, 0);
        emit (sink, ctx, &event);

        BusLine *cur;
        for (cur = start; cur < last; cur++)
        {
            int cmp = strcmp (cur->name, (cur + 1)->name);

            event = bubble_event (VIZ_COMPARE, pass, start, end, last, cur, 1);
            event.a = cur;
            event.b = cur + 1;
            event.cmp = cmp;
            emit (sink, ctx, &event);

            if (cmp > 0)
            {
                viz_swap_lines (cur, cur + 1);

                event = bubble_event (VIZ_SWAP, pass, start, end, last, cur, 1);
                event.a = cur;
                event.b = cur + 1;
                emit (sink, ctx, &event);
            }
        }

        /* Inner check failed: cur == last, and cur + 1 is not evaluated. */
        event = bubble_event (VIZ_PASS_END, pass, start, end, last, cur, 0);
        emit (sink, ctx, &event);
    }

    event = bubble_event (VIZ_SORT_END, pass, start, end, NULL, NULL, 0);
    emit (sink, ctx, &event);
}

/* ------------------------------------------------------------------------ */
/* Quick sort                                                                */
/* ------------------------------------------------------------------------ */

/* Same as ex2's static get_value. */
static int viz_get_value (const BusLine *line, SortType sort_type)
{
    switch (sort_type)
    {
        case DISTANCE:
            return line->distance;
        case DURATION:
            return line->duration;
        case FREQUENCY:
            return line->frequency;
        default:
            return line->distance;
    }
}

const char *viz_key_name (SortType sort_type)
{
    switch (sort_type)
    {
        case DISTANCE:
            return "distance";
        case DURATION:
            return "duration";
        case FREQUENCY:
            return "frequency";
        default:
            return "distance";
    }
}

/* A quick-sort event with `start` and `end` already added. */
static VizEvent quick_event (VizEventType type, int depth, SortType sort_type,
                             const BusLine *start, const BusLine *end)
{
    VizEvent event;
    memset (&event, 0, sizeof (event));
    event.type = type;
    event.algo = VIZ_ALGO_QUICK;
    event.depth = depth;
    event.key_name = viz_key_name (sort_type);
    add_ptr (&event, "start", start);
    add_ptr (&event, "end", end);
    return event;
}

/*
 * Original (ex2/sort_bus_lines.c):
 *
 *   BusLine *pivot = end;
 *   BusLine *boundary = start;
 *   for (BusLine *cur = start; cur < pivot; cur++)
 *       if (get_value (cur, sort_type) < get_value (pivot, sort_type))
 *       {
 *           swap_lines (boundary, cur);
 *           boundary++;
 *       }
 *   swap_lines (boundary, pivot);
 *   return boundary;
 *
 * Differences here, none of which change what happens to the array:
 *  - the two keys are kept in variables so they can be reported;
 *  - events are sent to the sink.
 */
BusLine *viz_partition (BusLine *start, BusLine *end, SortType sort_type,
                        VizSink sink, void *ctx, int depth)
{
    VizEvent event;
    BusLine *pivot = end;
    BusLine *boundary = start;

    event = quick_event (VIZ_PARTITION_BEGIN, depth, sort_type, start, end);
    add_ptr (&event, "pivot", pivot);
    add_ptr (&event, "boundary", boundary);
    emit (sink, ctx, &event);

    for (BusLine *cur = start; cur < pivot; cur++)
    {
        int key_cur = viz_get_value (cur, sort_type);
        int key_pivot = viz_get_value (pivot, sort_type);
        int less = key_cur < key_pivot;

        event = quick_event (VIZ_COMPARE, depth, sort_type, start, end);
        add_ptr (&event, "pivot", pivot);
        add_ptr (&event, "boundary", boundary);
        add_ptr (&event, "cur", cur);
        event.a = cur;
        event.b = pivot;
        event.key_a = key_cur;
        event.key_b = key_pivot;
        event.cmp = less;
        emit (sink, ctx, &event);

        if (less)
        {
            viz_swap_lines (boundary, cur);

            /* Sent before boundary++, so `boundary` is the cell just written. */
            event = quick_event (VIZ_SWAP, depth, sort_type, start, end);
            add_ptr (&event, "pivot", pivot);
            add_ptr (&event, "boundary", boundary);
            add_ptr (&event, "cur", cur);
            event.a = boundary;
            event.b = cur;
            event.swap_kind = VIZ_SWAP_LOOP;
            emit (sink, ctx, &event);

            boundary++;
        }
    }

    viz_swap_lines (boundary, pivot);

    event = quick_event (VIZ_SWAP, depth, sort_type, start, end);
    add_ptr (&event, "pivot", pivot);
    add_ptr (&event, "boundary", boundary);
    event.a = boundary;
    event.b = pivot;
    event.swap_kind = VIZ_SWAP_PIVOT;
    emit (sink, ctx, &event);

    event = quick_event (VIZ_PARTITION_END, depth, sort_type, start, end);
    add_ptr (&event, "p", boundary);
    emit (sink, ctx, &event);

    return boundary;
}

/*
 * Original (ex2/sort_bus_lines.c):
 *
 *   if (start >= end) return;
 *   BusLine *p = partition (start, end, sort_type);
 *   if (p > start) bus_quick_sort (start, p - 1, sort_type);
 *   bus_quick_sort (p + 1, end, sort_type);
 *
 * Differences: `depth` is passed down for the events, and the `p > start`
 * check has an else branch that only reports the skipped call.
 */
static void quick_sort_at (BusLine *start, BusLine *end, SortType sort_type,
                           VizSink sink, void *ctx, int depth)
{
    VizEvent event;

    event = quick_event (VIZ_CALL_BEGIN, depth, sort_type, start, end);
    emit (sink, ctx, &event);

    if (start >= end)
    {
        event = quick_event (VIZ_CALL_BASE, depth, sort_type, start, end);
        emit (sink, ctx, &event);
        return;
    }

    BusLine *p = viz_partition (start, end, sort_type, sink, ctx, depth);

    if (p > start)
    {
        event = quick_event (VIZ_RECURSE, depth, sort_type, start, end);
        event.label = "left";
        add_ptr (&event, "p", p);
        add_ptr (&event, "p - 1", p - 1);
        emit (sink, ctx, &event);

        quick_sort_at (start, p - 1, sort_type, sink, ctx, depth + 1);
    }
    else
    {
        event = quick_event (VIZ_SKIP_LEFT, depth, sort_type, start, end);
        add_ptr (&event, "p", p);
        emit (sink, ctx, &event);
    }

    event = quick_event (VIZ_RECURSE, depth, sort_type, start, end);
    event.label = "right";
    add_ptr (&event, "p", p);
    add_ptr (&event, "p + 1", p + 1);
    emit (sink, ctx, &event);

    quick_sort_at (p + 1, end, sort_type, sink, ctx, depth + 1);
}

void viz_quick_sort (BusLine *start, BusLine *end, SortType sort_type,
                     VizSink sink, void *ctx)
{
    VizEvent event;

    event = quick_event (VIZ_SORT_BEGIN, 0, sort_type, start, end);
    event.label = "quick sort (mirror of ex2 bus_quick_sort)";
    emit (sink, ctx, &event);

    quick_sort_at (start, end, sort_type, sink, ctx, 1);

    event = quick_event (VIZ_SORT_END, 0, sort_type, start, end);
    emit (sink, ctx, &event);
}
