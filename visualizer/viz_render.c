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

#define MIN_NAME_WIDTH 4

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
    fputs ("  Pointers:\n", view->out);
    for (int k = 0; k < event->n_ptrs; k++)
    {
        const BusLine *p = event->ptrs[k].at;
        fprintf (view->out, "    %s%-7s%s = ", paint (view, ANSI_BOLD),
                 event->ptrs[k].name, paint (view, ANSI_RESET));
        print_addr (view, p);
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

static void render_sort_end (VizView *view, const VizEvent *event)
{
    (void) event;
    for (size_t i = 0; i < view->n; i++)
    {
        view->final[i] = 1;
    }
    fprintf (view->out, "\n  last = start, so last > start is false: the sort ends.\n\n"
             "%s=== Final array ===%s\n", paint (view, ANSI_BOLD), paint (view, ANSI_RESET));
    print_diagram (view, event, NULL, NULL, "");
    print_array_line (view);
    fprintf (view->out, "Comparisons: %d, swaps: %d\n", view->step, view->swaps);
}

void viz_render_event (const VizEvent *event, void *ctx)
{
    VizView *view = ctx;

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
