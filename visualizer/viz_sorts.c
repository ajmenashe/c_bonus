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
