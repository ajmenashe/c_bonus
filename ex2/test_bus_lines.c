#include "test_bus_lines.h"
int is_sorted_by_distance (const BusLine *start, const BusLine *end)
{
    for (const BusLine *cur = start; cur < end; cur++)
    {
        {
            if (cur->distance > (cur + 1)->distance)
                return 0;
        }
    }
    return 1;
}

int is_sorted_by_duration (const BusLine *start, const BusLine *end)
{
    for (const BusLine *cur = start; cur < end; cur++)
    {
        {
            if (cur->duration > (cur + 1)->duration)
                return 0;
        }
    }
    return 1;
}

int is_sorted_by_frequency (const BusLine *start, const BusLine *end)
{
    for (const BusLine *cur = start; cur < end; cur++)
    {
        {
            if (cur->frequency > (cur + 1)->frequency)
                return 0;
        }
    }
    return 1;
}

int is_sorted_by_name (const BusLine *start, const BusLine *end)
{
    for (const BusLine *cur = start; cur < end; cur++)
    {
        if (strcmp (cur->name, (cur + 1)->name) > 0)
        {
            return 0;
        }
    }
    return 1;
}

int is_equal (const BusLine *start_sorted, const BusLine *end_sorted,
              const BusLine *start_original, const BusLine *end_original)
{
    if ((end_sorted - start_sorted) != (end_original - start_original))
    {
        return 0;
    }
    for (const BusLine *orig = start_original; orig <= end_original; orig++)
    {
        int found = 0;
        for (const BusLine *cur = start_sorted; cur <= end_sorted; cur++)
        {
            if (strcmp (cur->name, orig->name) == 0)
            {
                found = 1;
            }

        }
        if (found == 0)
        {
            return 0;
        }

    }
    return 1;
}