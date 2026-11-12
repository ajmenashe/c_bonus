/* isatty() is POSIX, not C99. */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "viz_render.h"
#include "viz_sorts.h"

/*
 * Pointer and memory visualizer for Ex2's sorts (Part B).
 * External and educational only: it never modifies or replaces ex2/.
 *
 * B.4 version: runs bubble sort on the built-in example
 * ["Dan", "Alice", "Charlie"]. User input, the menu and quick sort come in B.7.
 */

#define USAGE_MSG "Usage: visualize [bubble] [--fake-base ADDR] [--no-color]\n"

static const BusLine EXAMPLE[] = {
    {"Dan", 12, 15, 5},
    {"Alice", 7, 12, 3},
    {"Charlie", 20, 23, 8},
};

#define EXAMPLE_LEN (sizeof (EXAMPLE) / sizeof (EXAMPLE[0]))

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

int main (int argc, char *argv[])
{
    int no_color = 0;
    int fake = 0;
    uintptr_t fake_base = 0;

    for (int i = 1; i < argc; i++)
    {
        if (strcmp (argv[i], "bubble") == 0)
        {
            continue;
        }
        if (strcmp (argv[i], "--no-color") == 0)
        {
            no_color = 1;
        }
        else if (strcmp (argv[i], "--fake-base") == 0 && i + 1 < argc
                 && parse_address (argv[i + 1], &fake_base))
        {
            fake = 1;
            i++;
        }
        else
        {
            fprintf (stderr, USAGE_MSG);
            return EXIT_FAILURE;
        }
    }

    /* Colours only on a terminal, and never with --no-color or NO_COLOR. */
    int color = !no_color && getenv ("NO_COLOR") == NULL && isatty (STDOUT_FILENO);

    BusLine lines[EXAMPLE_LEN];
    memcpy (lines, EXAMPLE, sizeof (EXAMPLE));

    VizView view;
    if (!viz_view_init (&view, stdout, lines, EXAMPLE_LEN, color, fake, fake_base))
    {
        fprintf (stderr, "Error: could not set up the view (bad --fake-base?)\n");
        return EXIT_FAILURE;
    }
    viz_bubble_sort (lines, lines + EXAMPLE_LEN - 1, viz_render_event, &view);
    viz_view_free (&view);
    return EXIT_SUCCESS;
}
