#include "sort_bus_lines.h"

static void swap_lines (BusLine *a, BusLine *b)
{
    BusLine temp = *a;
    *a = *b;
    *b = temp;
}
static int get_value (const BusLine *line, SortType sort_type)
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
BusLine *partition (BusLine *start, BusLine *end, SortType sort_type)
{
    BusLine *pivot = end;
    BusLine *boundary = start;
    for (BusLine *cur = start; cur < pivot; cur++)
    {
        if (get_value (cur, sort_type) < get_value (pivot, sort_type))
        {
            swap_lines (boundary, cur);
            boundary++;
        }
    }
    swap_lines (boundary, pivot);
    return boundary;
}
void bus_quick_sort (BusLine *start, BusLine *end, SortType sort_type)
{
    if (start >= end)
    {
        return;
    }
    BusLine *p = partition (start, end, sort_type);
    if (p > start)
    {
        bus_quick_sort (start, p - 1, sort_type);
    }
    bus_quick_sort (p + 1, end, sort_type);
}
void bus_bubble_sort (BusLine *start, BusLine *end)
{
    for (BusLine *last = end; last > start; last--)
    {
        for (BusLine *cur = start; cur < last; cur++)
        {
            if (strcmp (cur->name, (cur + 1)->name) > 0)
            {
                swap_lines (cur, cur + 1);
            }
        }
    }
}


