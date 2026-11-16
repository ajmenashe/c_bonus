#ifndef EX2_TRACE_HOOKS_H
#define EX2_TRACE_HOOKS_H

/*
 * Hooks into the REAL ex2/sort_bus_lines.c, for tests/c/test_viz_mirror.c.
 *
 * ex2/ is never edited. Instead, the test build compiles the unchanged file
 * with this header forced in first (-include) and two macros:
 *
 *   -Dstrcmp=viz_trace_strcmp
 *       bus_bubble_sort's only strcmp call now reports each comparison;
 *   -D'switch(x)=switch (viz_trace_key (line, x))'
 *       the file's only `switch` is in get_value, where `line` is the cell
 *       being read, so every key read in partition reports here first.
 *
 * Both hooks return exactly what the original code would have used
 * (strcmp's result, and sort_type unchanged), so the sorts behave the same.
 * If ex2's code ever changed so these assumptions broke, the trace would
 * no longer match and the test would fail, not pass silently.
 */

#include "sort_bus_lines.h"

int viz_trace_strcmp (const char *a, const char *b);

SortType viz_trace_key (const BusLine *line, SortType sort_type);

#endif /* EX2_TRACE_HOOKS_H */
