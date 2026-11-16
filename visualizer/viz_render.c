#include "viz_render.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#define ANSI_RESET  "\x1b[0m"
#define ANSI_BOLD   "\x1b[1m"
#define ANSI_RED    "\x1b[31m"
#define ANSI_GREEN  "\x1b[32m"
#define ANSI_YELLOW "\x1b[33m"
#define ANSI_CYAN   "\x1b[36m"
#define ANSI_DIM    "\x1b[2m"

#define MIN_NAME_WIDTH 4
#define REGION_WIDTH   9

/* Returns `code` when colours are on, "" otherwise. */
static const char *paint (const VizView *view, const char *code)
{
    return view->color ? code : "";
}

/* Length of a name, never reading past NAME_LEN bytes. */
static int name_len (const BusLine *line)
{
    const char *nul = memchr (line->name, '\0', NAME_LEN);
    return nul != NULL ? (int) (nul - line->name) : NAME_LEN;
}

static size_t index_of (const VizView *view, const BusLine *p)
{
    return (size_t) (p - view->base);
}

/* The address shown for p: real, or fake_base + index * sizeof(BusLine). */
static uintptr_t shown_addr (const VizView *view, const BusLine *p)
{
    if (view->fake)
    {
        return view->fake_base + (uintptr_t) index_of (view, p) * sizeof (BusLine);
    }
    return (uintptr_t) (const void *) p;
}

static void print_addr (const VizView *view, const BusLine *p)
{
    fprintf (view->out, "0x%04" PRIxPTR, shown_addr (view, p));
}

static void print_name (const VizView *view, const BusLine *line, int width)
{
    fprintf (view->out, "%-*.*s", width, name_len (line), line->name);
}

/*
 * 1 if p points at a cell of the array. Quick sort's `p + 1` can point one
 * past the last cell: that is a valid pointer, but it must not be read.
 */
static int in_array (const VizView *view, const BusLine *p)
{
    return p >= view->base && p < view->base + view->n;
}

/* "[2]", or "(one past the array)" for a pointer that must not be read. */
static void print_index (const VizView *view, const BusLine *p)
{
    if (in_array (view, p))
    {
        fprintf (view->out, "[%zu]", index_of (view, p));
    }
    else
    {
        fputs ("(one past the array)", view->out);
    }
}

/* "0x1048 [2]" */
static void print_addr_index (const VizView *view, const BusLine *p)
{
    print_addr (view, p);
    fputc (' ', view->out);
    print_index (view, p);
}

int viz_view_init (VizView *view, FILE *out, const BusLine *base, size_t n,
                   int color, int fake, uintptr_t fake_base)
{
    memset (view, 0, sizeof (*view));
    if (out == NULL || base == NULL || n == 0)
    {
        return 0;
    }
    if (fake && (UINTPTR_MAX - fake_base) / sizeof (BusLine) < n)
    {
        return 0;
    }
    view->final = calloc (n, 1);
    if (view->final == NULL)
    {
        return 0;
    }
    view->out = out;
    view->base = base;
    view->n = n;
    view->color = color;
    view->fake = fake;
    view->fake_base = fake_base;
    view->name_width = MIN_NAME_WIDTH;
    for (size_t i = 0; i < n; i++)
    {
        if (name_len (&base[i]) > view->name_width)
        {
            view->name_width = name_len (&base[i]);
        }
    }
    return 1;
}

void viz_view_free (VizView *view)
{
    free (view->final);
    view->final = NULL;
}

/* Prints "<-- start, cur" for the pointers that point at `cell`. */
static void print_arrows (const VizView *view, const VizEvent *event,
                          const BusLine *cell)
{
    int first = 1;
    for (int k = 0; k < event->n_ptrs; k++)
    {
        if (event->ptrs[k].at == cell)
        {
            fprintf (view->out, "%s%s", first ? "  <-- " : ", ", event->ptrs[k].name);
            first = 0;
        }
    }
}

/*
 * The memory diagram: one line per cell. Cells a and b are highlighted with
 * `hl` (a colour code); cells already in place are marked [final].
 */
static void print_diagram (const VizView *view, const VizEvent *event,
                           const BusLine *a, const BusLine *b, const char *hl)
{
    for (size_t i = 0; i < view->n; i++)
    {
        const BusLine *cell = &view->base[i];
        const char *code = "";
        if (cell == a || cell == b)
        {
            code = hl;
        }
        else if (view->final[i])
        {
            code = ANSI_GREEN;
        }
        fprintf (view->out, "  %s[%zu] ", paint (view, code), i);
        print_addr (view, cell);
        fprintf (view->out, " (+%3zu)  ", i * sizeof (BusLine));
        print_name (view, cell, view->name_width);
        fprintf (view->out, "  dist=%4d dur=%3d freq=%2d%s%s",
                 cell->distance, cell->duration, cell->frequency,
                 view->final[i] ? " [final]" : "", paint (view, ANSI_RESET));
        print_arrows (view, event, cell);
        fputc ('\n', view->out);
    }
}

/* "[Alice, Dan, Charlie]" */
static void print_array_line (const VizView *view)
{
    fputc ('[', view->out);
    for (size_t i = 0; i < view->n; i++)
    {
        fprintf (view->out, "%s", i > 0 ? ", " : "");
        print_name (view, &view->base[i], 0);
    }
    fputs ("]\n", view->out);
}

/* One line per pointer: "    cur     = 0x1000 -> [0] "Dan"" */
static void print_pointer_table (const VizView *view, const VizEvent *event)
{
    int width = 7; /* "cur + 1"; widened for longer names such as "boundary" */
    for (int k = 0; k < event->n_ptrs; k++)
    {
        int len = (int) strlen (event->ptrs[k].name);
        if (len > width)
        {
            width = len;
        }
    }
    fputs ("  Pointers:\n", view->out);
    for (int k = 0; k < event->n_ptrs; k++)
    {
        const BusLine *p = event->ptrs[k].at;
        fprintf (view->out, "    %s%-*s%s = ", paint (view, ANSI_BOLD), width,
                 event->ptrs[k].name, paint (view, ANSI_RESET));
        print_addr (view, p);
        if (!in_array (view, p))
        {
            fputs (" -> one past the array (not dereferenced)\n", view->out);
            continue;
        }
        fprintf (view->out, " -> [%zu] \"", index_of (view, p));
        print_name (view, p, 0);
        fputs ("\"\n", view->out);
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

static void render_sort_begin (VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");

    fprintf (view->out, "%s=== %s ===%s\n", paint (view, ANSI_BOLD),
             event->label != NULL ? event->label : "sort", paint (view, ANSI_RESET));
    fprintf (view->out, "%zu BusLine cells, sizeof(BusLine) = %zu bytes (0x%zx).\n",
             view->n, sizeof (BusLine), sizeof (BusLine));
    if (view->fake)
    {
        fputs ("Addresses are FAKE: base + index * sizeof(BusLine).\n", view->out);
    }
    else
    {
        fputs ("Addresses are the REAL addresses of this run.\n", view->out);
    }
    if (event->algo == VIZ_ALGO_QUICK)
    {
        fprintf (view->out, "Sort key: %s (get_value reads line->%s). "
                 "The pivot is always the last cell of the slice.\n",
                 event->key_name, event->key_name);
    }
    fputs ("As in Ex2, `end` points AT the last element (not one past it).\n\n",
           view->out);
    fputs ("Memory before sorting:\n", view->out);
    print_diagram (view, event, NULL, NULL, "");
    if (start != NULL && end != NULL)
    {
        fprintf (view->out, "  end - start = %td elements = %td bytes\n",
                 end - start, (const char *) end - (const char *) start);
    }
    fputs ("Array: ", view->out);
    print_array_line (view);
}

static void render_pass_begin (const VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *last = find_ptr (event, "last");

    fprintf (view->out, "\n%s=== Pass %d: last = ", paint (view, ANSI_BOLD), event->pass);
    print_addr (view, last);
    fprintf (view->out, " -> [%zu] \"", index_of (view, last));
    print_name (view, last, 0);
    fputs ("\" ===", view->out);
    fprintf (view->out, "%s\n  Check last > start: ", paint (view, ANSI_RESET));
    print_addr (view, last);
    fputs (" > ", view->out);
    print_addr (view, start);
    fputs (" is true, so this pass runs.\n", view->out);
}

static void render_compare (VizView *view, const VizEvent *event)
{
    int swap = event->cmp > 0;

    view->step++;
    fprintf (view->out, "\n--- Step %d (pass %d): compare ---\n", view->step, event->pass);
    print_diagram (view, event, event->a, event->b, ANSI_YELLOW);
    print_pointer_table (view, event);
    fprintf (view->out, "  cur + 1 is %td element = %td bytes after cur.\n",
             event->b - event->a, (const char *) event->b - (const char *) event->a);
    fputs ("  strcmp(cur->name, (cur + 1)->name) = strcmp(\"", view->out);
    print_name (view, event->a, 0);
    fputs ("\", \"", view->out);
    print_name (view, event->b, 0);
    fprintf (view->out, "\") %s  ->  %s%s%s\n", swap ? "> 0" : "<= 0",
             paint (view, swap ? ANSI_RED : ANSI_CYAN),
             swap ? "SWAP" : "no swap", paint (view, ANSI_RESET));
}

static void render_swap (VizView *view, const VizEvent *event)
{
    int w = view->name_width;

    view->swaps++;
    fprintf (view->out, "  %sSWAP%s: swap_lines(", paint (view, ANSI_RED),
             paint (view, ANSI_RESET));
    print_addr (view, event->a);
    fputs (", ", view->out);
    print_addr (view, event->b);
    fprintf (view->out, ") exchanged all %zu bytes of the two cells.\n",
             sizeof (BusLine));
    fputs ("  The pointers did not move; the contents did:\n", view->out);
    /* After the swap, a holds what b held before, and the other way round. */
    fputs ("    ", view->out);
    print_addr (view, event->a);
    fprintf (view->out, " [%zu]: ", index_of (view, event->a));
    print_name (view, event->b, w);
    fputs (" -> ", view->out);
    print_name (view, event->a, 0);
    fputs ("\n    ", view->out);
    print_addr (view, event->b);
    fprintf (view->out, " [%zu]: ", index_of (view, event->b));
    print_name (view, event->a, w);
    fputs (" -> ", view->out);
    print_name (view, event->b, 0);
    fputs ("\n  Memory after swap:\n", view->out);
    print_diagram (view, event, event->a, event->b, ANSI_RED);
    fputs ("  Array after swap: ", view->out);
    print_array_line (view);
}

static void render_pass_end (VizView *view, const VizEvent *event)
{
    const BusLine *last = find_ptr (event, "last");

    view->final[index_of (view, last)] = 1;
    fputs ("\n  cur = ", view->out);
    print_addr (view, last);
    fputs (" == last, so cur < last is false: pass ", view->out);
    fprintf (view->out, "%d ends.\n  %s[%zu] \"", event->pass,
             paint (view, ANSI_GREEN), index_of (view, last));
    print_name (view, last, 0);
    fprintf (view->out, "\" is now in its final place.%s\n", paint (view, ANSI_RESET));
}

static void print_keyed_array_line (const VizView *view, const VizEvent *event);

static void render_sort_end (VizView *view, const VizEvent *event)
{
    for (size_t i = 0; i < view->n; i++)
    {
        view->final[i] = 1;
    }
    if (event->algo == VIZ_ALGO_QUICK)
    {
        fputs ("\n  All calls have returned: the sort ends.\n\n", view->out);
    }
    else
    {
        fputs ("\n  last = start, so last > start is false: the sort ends.\n\n", view->out);
    }
    fprintf (view->out, "%s=== Final array ===%s\n", paint (view, ANSI_BOLD),
             paint (view, ANSI_RESET));
    print_diagram (view, event, NULL, NULL, "");
    if (event->algo == VIZ_ALGO_QUICK)
    {
        print_keyed_array_line (view, event);
        fprintf (view->out, "Comparisons: %d, swaps: %d (of which with itself: %d), "
                 "calls: %d, deepest call: depth %d\n",
                 view->step, view->swaps, view->self_swaps, view->calls, view->max_depth);
    }
    else
    {
        print_array_line (view);
        fprintf (view->out, "Comparisons: %d, swaps: %d\n", view->step, view->swaps);
    }
}

/* ------------------------------------------------------------------------ */
/* Quick sort                                                                */
/* ------------------------------------------------------------------------ */

/*
 * The partition regions (see docs/part-b/b5-quicksort-mapping.md). A cell
 * in [lo, hi] is: "pivot key" if it is `pivot_cell`; "< pivot" if it is
 * before `lt_end`; ">= pivot" if it is before `ge_end`; else "unchecked".
 * With lt_end == NULL every cell in the slice is just "in slice".
 */
typedef struct Regions
{
    const BusLine *lo;
    const BusLine *hi;
    const BusLine *lt_end;
    const BusLine *ge_end;
    const BusLine *pivot_cell;
} Regions;

static const char *region_of (const Regions *r, const BusLine *cell)
{
    if (r->lo == NULL || cell < r->lo || cell > r->hi)
    {
        return "(outside)";
    }
    if (cell == r->pivot_cell)
    {
        return "pivot key";
    }
    if (r->lt_end == NULL)
    {
        return "in slice";
    }
    if (cell < r->lt_end)
    {
        return "< pivot";
    }
    if (cell < r->ge_end)
    {
        return ">= pivot";
    }
    return "unchecked";
}

/*
 * Like print_diagram, with a region column. Cells outside the active slice
 * are dimmed: the current call never touches them.
 */
static void print_quick_diagram (const VizView *view, const VizEvent *event,
                                 const Regions *r, const BusLine *a,
                                 const BusLine *b, const char *hl)
{
    for (size_t i = 0; i < view->n; i++)
    {
        const BusLine *cell = &view->base[i];
        const char *region = region_of (r, cell);
        const char *code = "";
        if (cell == a || cell == b)
        {
            code = hl;
        }
        else if (view->final[i])
        {
            code = ANSI_GREEN;
        }
        else if (region[0] == '(')
        {
            code = ANSI_DIM;
        }
        fprintf (view->out, "  %s[%zu] ", paint (view, code), i);
        print_addr (view, cell);
        fprintf (view->out, " (+%3zu)  ", i * sizeof (BusLine));
        print_name (view, cell, view->name_width);
        fprintf (view->out, "  dist=%4d dur=%3d freq=%2d  %-*s%s%s",
                 cell->distance, cell->duration, cell->frequency,
                 REGION_WIDTH, region,
                 view->final[i] ? " [final]" : "", paint (view, ANSI_RESET));
        print_arrows (view, event, cell);
        fputc ('\n', view->out);
    }
}

/* The sort key of a cell, the same field get_value reads. */
static int key_of (const VizEvent *event, const BusLine *line)
{
    if (strcmp (event->key_name, "duration") == 0)
    {
        return line->duration;
    }
    if (strcmp (event->key_name, "frequency") == 0)
    {
        return line->frequency;
    }
    return line->distance;
}

/* "[Alice 10, Bob 20, ...]" with the sort key. */
static void print_keyed_array_line (const VizView *view, const VizEvent *event)
{
    fputc ('[', view->out);
    for (size_t i = 0; i < view->n; i++)
    {
        fprintf (view->out, "%s", i > 0 ? ", " : "");
        print_name (view, &view->base[i], 0);
        fprintf (view->out, " %d", key_of (event, &view->base[i]));
    }
    fputs ("]\n", view->out);
}

static int current_call (const VizView *view, int depth)
{
    if (depth >= 1 && depth <= VIZ_MAX_DEPTH)
    {
        return view->call_at_depth[depth];
    }
    return 0;
}

/* "start >= end: 0x1048 >= 0x1090" */
static void print_start_end_check (const VizView *view, const BusLine *start,
                                   const BusLine *end)
{
    fputs ("  Check start >= end: ", view->out);
    print_addr (view, start);
    fputs (" >= ", view->out);
    print_addr (view, end);
}

static void render_call_begin (VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");

    view->calls++;
    if (event->depth >= 1 && event->depth <= VIZ_MAX_DEPTH)
    {
        view->call_at_depth[event->depth] = view->calls;
    }
    if (event->depth > view->max_depth)
    {
        view->max_depth = event->depth;
    }

    fprintf (view->out, "\n%s=== Call %d (depth %d): bus_quick_sort(start = ",
             paint (view, ANSI_BOLD), view->calls, event->depth);
    print_addr_index (view, start);
    fputs (", end = ", view->out);
    print_addr_index (view, end);
    fprintf (view->out, ") ===%s\n", paint (view, ANSI_RESET));
    if (start <= end)
    {
        fprintf (view->out, "  Slice: [%zu]..[%zu], %td element%s.\n",
                 index_of (view, start), index_of (view, end), end - start + 1,
                 end == start ? "" : "s");
    }
    else
    {
        fputs ("  Slice: empty (start is after end).\n", view->out);
    }
}

static void render_call_base (VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");

    print_start_end_check (view, start, end);
    if (start == end)
    {
        view->final[index_of (view, start)] = 1;
        fprintf (view->out, " is true: one element, already in place. Return.\n"
                 "  %s[%zu] \"", paint (view, ANSI_GREEN), index_of (view, start));
        print_name (view, start, 0);
        fprintf (view->out, "\" is in its final place.%s\n", paint (view, ANSI_RESET));
    }
    else
    {
        fputs (" is true: empty slice, nothing to sort. Return.\n", view->out);
    }
}

static void render_partition_begin (VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");
    const BusLine *pivot = find_ptr (event, "pivot");
    Regions r = {start, end, start, start, pivot};

    print_start_end_check (view, start, end);
    fputs (" is false, so partition(start, end) runs.\n", view->out);
    fputs ("  pivot = end = ", view->out);
    print_addr_index (view, pivot);
    fputs (" \"", view->out);
    print_name (view, pivot, 0);
    fprintf (view->out, "\" (%s %d)\n  boundary = start = ", event->key_name,
             key_of (event, pivot));
    print_addr_index (view, start);
    fputs ("\n", view->out);
    print_quick_diagram (view, event, &r, NULL, NULL, "");
}

static void render_quick_compare (VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");
    const BusLine *boundary = find_ptr (event, "boundary");
    Regions r = {start, end, boundary, event->a, event->b};

    view->step++;
    fprintf (view->out, "\n--- Step %d (call %d, depth %d): compare cur with the pivot ---\n",
             view->step, current_call (view, event->depth), event->depth);
    print_quick_diagram (view, event, &r, event->a, event->b, ANSI_YELLOW);
    print_pointer_table (view, event);
    fprintf (view->out, "  get_value(cur) < get_value(pivot): %d < %d (%s)  ->  %s%s%s\n",
             event->key_a, event->key_b, event->key_name,
             paint (view, event->cmp ? ANSI_RED : ANSI_CYAN),
             event->cmp ? "true: swap_lines(boundary, cur), then boundary++"
                        : "false: only cur++",
             paint (view, ANSI_RESET));
}

/* The two "address [i]: old -> new" lines after a swap of a and b. */
static void print_swap_contents (const VizView *view, const VizEvent *event)
{
    int w = view->name_width;

    fputs ("  The pointers did not move; the contents did:\n    ", view->out);
    print_addr (view, event->a);
    fprintf (view->out, " [%zu]: ", index_of (view, event->a));
    print_name (view, event->b, w);
    fputs (" -> ", view->out);
    print_name (view, event->a, 0);
    fputs ("\n    ", view->out);
    print_addr (view, event->b);
    fprintf (view->out, " [%zu]: ", index_of (view, event->b));
    print_name (view, event->a, w);
    fputs (" -> ", view->out);
    print_name (view, event->b, 0);
    fputc ('\n', view->out);
}

static void render_quick_loop_swap (VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");
    const BusLine *pivot = find_ptr (event, "pivot");
    /* The state after this iteration: boundary++ and cur++. */
    Regions r = {start, end, event->a + 1, event->b + 1, pivot};

    view->swaps++;
    if (event->a == event->b)
    {
        view->self_swaps++;
        fputs ("  swap_lines(boundary, cur) with boundary == cur == ", view->out);
        print_addr (view, event->a);
        fputs (": the cell is swapped with itself, nothing changes.\n", view->out);
    }
    else
    {
        fprintf (view->out, "  %sSWAP%s: swap_lines(boundary = ", paint (view, ANSI_RED),
                 paint (view, ANSI_RESET));
        print_addr (view, event->a);
        fputs (", cur = ", view->out);
        print_addr (view, event->b);
        fprintf (view->out, ") exchanged all %zu bytes of the two cells.\n",
                 sizeof (BusLine));
        print_swap_contents (view, event);
    }
    fputs ("  boundary++ -> ", view->out);
    print_addr_index (view, event->a + 1);
    fputs ("\n  Memory after this step:\n", view->out);
    print_quick_diagram (view, event, &r, event->a, event->b, ANSI_RED);
    fputs ("  Array: ", view->out);
    print_keyed_array_line (view, event);
}

static void render_quick_pivot_swap (VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");
    /* After the swap: [start, p) < pivot, p holds the pivot, (p, end] >= pivot. */
    Regions r = {start, end, event->a, end + 1, event->a};

    view->swaps++;
    fputs ("\n  cur reached pivot (", view->out);
    print_addr (view, event->b);
    fputs ("), so cur < pivot is false: the loop ends.\n", view->out);
    if (event->a == event->b)
    {
        view->self_swaps++;
        fputs ("  Final swap: swap_lines(boundary, pivot) with boundary == pivot == ", view->out);
        print_addr (view, event->a);
        fputs (":\n  every key was smaller, so the pivot is already in place "
               "(swapped with itself).\n", view->out);
    }
    else
    {
        fprintf (view->out, "  %sFinal swap%s: swap_lines(boundary = ", paint (view, ANSI_RED),
                 paint (view, ANSI_RESET));
        print_addr (view, event->a);
        fputs (", pivot = ", view->out);
        print_addr (view, event->b);
        fputs (") moves the pivot's contents between the two regions.\n", view->out);
        print_swap_contents (view, event);
        fputs ("  Note: the pointer `pivot` still points at the slice's last cell; "
               "the pivot's VALUE moved.\n", view->out);
    }
    fputs ("  Memory after the final swap:\n", view->out);
    print_quick_diagram (view, event, &r, event->a, event->b, ANSI_RED);
    fputs ("  Array: ", view->out);
    print_keyed_array_line (view, event);
}

static void render_partition_end (VizView *view, const VizEvent *event)
{
    const BusLine *p = find_ptr (event, "p");

    view->final[index_of (view, p)] = 1;
    fputs ("  partition returns p = boundary = ", view->out);
    print_addr_index (view, p);
    fprintf (view->out, ".\n  %s[%zu] \"", paint (view, ANSI_GREEN), index_of (view, p));
    print_name (view, p, 0);
    fprintf (view->out, "\" is now in its final place.%s\n", paint (view, ANSI_RESET));
}

static void render_recurse (const VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *end = find_ptr (event, "end");
    const BusLine *p = find_ptr (event, "p");

    if (event->label != NULL && strcmp (event->label, "left") == 0)
    {
        fputs ("  Check p > start: ", view->out);
        print_addr (view, p);
        fputs (" > ", view->out);
        print_addr (view, start);
        fputs (" is true, so the left call runs: bus_quick_sort(start = ", view->out);
        print_addr (view, start);
        fputs (", p - 1 = ", view->out);
        print_addr (view, p - 1);
        fputs (").\n", view->out);
        return;
    }
    fprintf (view->out, "\n  [back in call %d, depth %d] Right call, always made: "
             "bus_quick_sort(p + 1 = ", current_call (view, event->depth), event->depth);
    print_addr_index (view, p + 1);
    fputs (", end = ", view->out);
    print_addr_index (view, end);
    fputs (").\n", view->out);
}

static void render_skip_left (const VizView *view, const VizEvent *event)
{
    const BusLine *start = find_ptr (event, "start");
    const BusLine *p = find_ptr (event, "p");

    fputs ("  Check p > start: ", view->out);
    print_addr (view, p);
    fputs (" > ", view->out);
    print_addr (view, start);
    fputs (" is false (p == start), so there is NO left call:\n"
           "  p - 1 would point before this slice.\n", view->out);
}

void viz_render_event (const VizEvent *event, void *ctx)
{
    VizView *view = ctx;

    if (event->algo == VIZ_ALGO_QUICK)
    {
        switch (event->type)
        {
            case VIZ_COMPARE:
                render_quick_compare (view, event);
                return;
            case VIZ_SWAP:
                if (event->swap_kind == VIZ_SWAP_PIVOT)
                {
                    render_quick_pivot_swap (view, event);
                }
                else
                {
                    render_quick_loop_swap (view, event);
                }
                return;
            case VIZ_CALL_BEGIN:
                render_call_begin (view, event);
                return;
            case VIZ_CALL_BASE:
                render_call_base (view, event);
                return;
            case VIZ_PARTITION_BEGIN:
                render_partition_begin (view, event);
                return;
            case VIZ_PARTITION_END:
                render_partition_end (view, event);
                return;
            case VIZ_RECURSE:
                render_recurse (view, event);
                return;
            case VIZ_SKIP_LEFT:
                render_skip_left (view, event);
                return;
            default:
                break; /* SORT_BEGIN and SORT_END are shared below */
        }
    }

    switch (event->type)
    {
        case VIZ_SORT_BEGIN:
            render_sort_begin (view, event);
            break;
        case VIZ_PASS_BEGIN:
            render_pass_begin (view, event);
            break;
        case VIZ_COMPARE:
            render_compare (view, event);
            break;
        case VIZ_SWAP:
            render_swap (view, event);
            break;
        case VIZ_PASS_END:
            render_pass_end (view, event);
            break;
        case VIZ_SORT_END:
            render_sort_end (view, event);
            break;
        default:
            break;
    }
}
