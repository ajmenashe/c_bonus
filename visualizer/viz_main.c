/* isatty() is POSIX, not C99. */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "viz_input.h"
#include "viz_render.h"
#include "viz_sorts.h"

/*
 * Pointer and memory visualizer for Ex2's sorts (Part B).
 * External and educational only: it never modifies or replaces ex2/.
 *
 *   visualize bubble                     built-in example, bubble sort by name
 *   visualize quick distance             built-in example, quick sort by distance
 *   visualize quick duration --file F    lines from F in Ex2's format ("-" = stdin)
 *   visualize                            interactive menu (on a terminal)
 */

#define USAGE_MSG \
    "Usage: visualize [bubble | quick <distance|duration|frequency>]\n" \
    "                 [--file PATH | --file -] [--fake-base ADDR] [--no-color]\n" \
    "With no sort given, an interactive menu starts (stdin must be a terminal).\n"

/* B.4's example: bubble sort by name. */
static const BusLine BUBBLE_EXAMPLE[] = {
    {"Dan", 12, 15, 5},
    {"Alice", 7, 12, 3},
    {"Charlie", 20, 23, 8},
};

/* B.6's example: quick sort, traced by hand in docs/part-b/b6-quicksort-trace.md. */
static const BusLine QUICK_EXAMPLE[] = {
    {"Dan", 30, 25, 10},
    {"Alice", 10, 15, 5},
    {"Charlie", 40, 35, 20},
    {"Eve", 50, 45, 15},
    {"Bob", 20, 20, 8},
};

#define ARRAY_LEN(a) (sizeof (a) / sizeof ((a)[0]))

typedef struct Options
{
    int have_sort;
    VizMenuSort sort;
    SortType key;
    const char *file;   /* NULL = built-in example */
    int no_color;
    int fake;
    uintptr_t fake_base;
} Options;

/* Parses a hex (0x...) or decimal address. Returns 1 on success. */
static int parse_address (const char *text, uintptr_t *out)
{
    char *rest = NULL;
    unsigned long long value;

    if (text == NULL || text[0] == '\0' || text[0] == '-')
    {
        return 0;
    }
    errno = 0;
    value = strtoull (text, &rest, 0);
    if (errno != 0 || *rest != '\0' || value > UINTPTR_MAX)
    {
        return 0;
    }
    *out = (uintptr_t) value;
    return 1;
}

static int parse_key (const char *text, SortType *key)
{
    if (strcmp (text, "distance") == 0)
    {
        *key = DISTANCE;
    }
    else if (strcmp (text, "duration") == 0)
    {
        *key = DURATION;
    }
    else if (strcmp (text, "frequency") == 0)
    {
        *key = FREQUENCY;
    }
    else
    {
        return 0;
    }
    return 1;
}

/* Returns 1 on success, 0 on a usage error. */
static int parse_args (int argc, char *argv[], Options *opt)
{
    memset (opt, 0, sizeof (*opt));
    for (int i = 1; i < argc; i++)
    {
        if (strcmp (argv[i], "bubble") == 0 && !opt->have_sort)
        {
            opt->have_sort = 1;
            opt->sort = VIZ_MENU_BUBBLE;
        }
        else if (strcmp (argv[i], "quick") == 0 && !opt->have_sort && i + 1 < argc
                 && parse_key (argv[i + 1], &opt->key))
        {
            opt->have_sort = 1;
            opt->sort = VIZ_MENU_QUICK;
            i++;
        }
        else if (strcmp (argv[i], "--no-color") == 0)
        {
            opt->no_color = 1;
        }
        else if (strcmp (argv[i], "--fake-base") == 0 && i + 1 < argc
                 && parse_address (argv[i + 1], &opt->fake_base))
        {
            opt->fake = 1;
            i++;
        }
        else if (strcmp (argv[i], "--file") == 0 && i + 1 < argc && opt->file == NULL)
        {
            opt->file = argv[i + 1];
            i++;
        }
        else
        {
            return 0;
        }
    }
    /* A file only makes sense with a sort; the menu asks for its own input. */
    return opt->have_sort || opt->file == NULL;
}

/* Fills lines/n from --file, or returns 0 after printing the error. */
static int load_file (const char *path, BusLine *lines, size_t *n)
{
    if (strcmp (path, "-") == 0)
    {
        return viz_read_file (stdin, "stdin", lines, n, stderr);
    }
    FILE *in = fopen (path, "r");
    if (in == NULL)
    {
        fprintf (stderr, "Error: cannot open %s: %s\n", path, strerror (errno));
        return 0;
    }
    int ok = viz_read_file (in, path, lines, n, stderr);
    fclose (in);
    return ok;
}

static void load_example (VizMenuSort sort, BusLine *lines, size_t *n)
{
    if (sort == VIZ_MENU_BUBBLE)
    {
        memcpy (lines, BUBBLE_EXAMPLE, sizeof (BUBBLE_EXAMPLE));
        *n = ARRAY_LEN (BUBBLE_EXAMPLE);
    }
    else
    {
        memcpy (lines, QUICK_EXAMPLE, sizeof (QUICK_EXAMPLE));
        *n = ARRAY_LEN (QUICK_EXAMPLE);
    }
}

int main (int argc, char *argv[])
{
    Options opt;
    BusLine lines[VIZ_MAX_LINES];
    size_t n = 0;

    if (!parse_args (argc, argv, &opt))
    {
        fprintf (stderr, USAGE_MSG);
        return EXIT_FAILURE;
    }

    if (!opt.have_sort)
    {
        VizMenuChoice choice;
        if (!isatty (STDIN_FILENO))
        {
            fprintf (stderr, "Error: no sort given and stdin is not a terminal.\n" USAGE_MSG);
            return EXIT_FAILURE;
        }
        if (!viz_menu (stdin, stdout, &choice))
        {
            return EXIT_SUCCESS;
        }
        opt.sort = choice.sort;
        opt.key = choice.key;
        if (choice.typed)
        {
            if (!viz_read_interactive (stdin, stdout, lines, &n))
            {
                fprintf (stderr, "Error: input ended before all lines were read.\n");
                return EXIT_FAILURE;
            }
        }
        else
        {
            load_example (opt.sort, lines, &n);
        }
        fputc ('\n', stdout);
    }
    else if (opt.file != NULL)
    {
        if (!load_file (opt.file, lines, &n))
        {
            return EXIT_FAILURE;
        }
    }
    else
    {
        load_example (opt.sort, lines, &n);
    }

    /* Colours only on a terminal, and never with --no-color or NO_COLOR. */
    int color = !opt.no_color && getenv ("NO_COLOR") == NULL && isatty (STDOUT_FILENO);

    VizView view;
    if (!viz_view_init (&view, stdout, lines, n, color, opt.fake, opt.fake_base))
    {
        fprintf (stderr, "Error: could not set up the view (bad --fake-base?)\n");
        return EXIT_FAILURE;
    }
    if (opt.sort == VIZ_MENU_BUBBLE)
    {
        viz_bubble_sort (lines, lines + n - 1, viz_render_event, &view);
    }
    else
    {
        viz_quick_sort (lines, lines + n - 1, opt.key, viz_render_event, &view);
    }
    viz_view_free (&view);
    return EXIT_SUCCESS;
}
