#ifndef VIZ_INPUT_H
#define VIZ_INPUT_H

/*
 * User input for the visualizer: Ex2's input format and the interactive menu.
 *
 * Ex2's format (ex2/main.c): a line with the number of lines, then that many
 * lines of `name,distance,duration,frequency`. The rules are Ex2's:
 *   name       1-20 characters, lowercase letters and digits only
 *   distance   0-1000
 *   duration   10-100
 *   frequency  1-50
 * The visualizer is stricter than Ex2's sscanf in two ways: a number must be
 * the whole field (Ex2 accepts "10abc"), and an out-of-range number is an
 * error instead of undefined behaviour.
 */

#include <stddef.h>
#include <stdio.h>

#include "sort_bus_lines.h"

/* More cells than this make the diagrams unreadable. */
#define VIZ_MAX_LINES 20

/* Longest input line accepted, without the newline. */
#define VIZ_MAX_LINE_LEN 100

/*
 * Reads Ex2's format from `in` without prompting. On the first error prints
 * "<source>:<line>: <message>" to `err` and returns 0. On success fills
 * lines[0..*n-1] (at most VIZ_MAX_LINES) and returns 1. Anything after the
 * last expected line is ignored, as in Ex2.
 */
int viz_read_file (FILE *in, const char *source, BusLine *lines, size_t *n,
                   FILE *err);

/*
 * Reads Ex2's format interactively: prompts on `out` like Ex2, and on a bad
 * line prints the error and asks again. Returns 0 only on end of input.
 */
int viz_read_interactive (FILE *in, FILE *out, BusLine *lines, size_t *n);

typedef enum VizMenuSort
{
    VIZ_MENU_BUBBLE,
    VIZ_MENU_QUICK
} VizMenuSort;

typedef struct VizMenuChoice
{
    VizMenuSort sort;
    SortType key;       /* quick sort only */
    int typed;          /* 1 = the user types lines, 0 = built-in example */
} VizMenuChoice;

/*
 * The interactive menu: which sort, then the built-in example or typed
 * lines. Returns 1 with a choice, 0 if the user quits or input ends.
 */
int viz_menu (FILE *in, FILE *out, VizMenuChoice *choice);

#endif /* VIZ_INPUT_H */
