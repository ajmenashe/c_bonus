#include "sort_bus_lines.h"
#include "test_bus_lines.h"
#include <stdio.h>    // printf, fgets
#include <stdlib.h>   // malloc, free, EXIT_SUCCESS, EXIT_FAILURE
#include <string.h>   // strcmp
#define USAGE_MSG "Usage: sort_lines <distance|duration|frequency|name|test>\n"
#define BUF_SIZE 64
#define NUM_LINES_PROMPT "Enter number of lines. Then enter\n"
#define NUM_LINES_ERROR "Error: number of lines should be a positive integer\n"
#define NAME_ERROR "Error: bus name should contain only digits and small chars\n"
#define DISTANCE_ERROR "Error: distance should be an integer between 0 and 1000 (includes)\n"
#define DURATION_ERROR "Error: duration should be an integer between 10 and 100 (includes)\n"
#define FREQUENCY_ERROR "Error: frequency should be an integer between 1 and 50 (includes)\n"
#define MIN_DISTANCE 0
#define MAX_DISTANCE 1000
#define MIN_DURATION 10
#define MAX_DURATION 100
#define MIN_FREQUENCY 1
#define MAX_FREQUENCY 50
#define LINE_PROMPT "Enter line info. Then enter\n"
#define FORMAT_ERROR "Error: line should be in the format name,distance,duration,frequency\n"

static int is_valid_mode (const char *arg)
{
    if (strcmp (arg, "distance") == 0)
    {
        return 1;
    }
    if (strcmp (arg, "duration") == 0)
    {
        return 1;
    }
    if (strcmp (arg, "frequency") == 0)
    {
        return 1;
    }
    if (strcmp (arg, "name") == 0)
    {
        return 1;
    }
    if (strcmp (arg, "test") == 0)
    {
        return 1;
    }
    return 0;
}
static int read_num_lines (void)
{
    char buffer[BUF_SIZE];
    int n = 0;

    while (1)
    {
        printf (NUM_LINES_PROMPT);

        if (fgets (buffer, BUF_SIZE, stdin) == NULL)
        {
            return -1;
        }

        if (sscanf (buffer, "%d", &n) == 1 && n > 0)
        {
            return n;
        }

        printf (NUM_LINES_ERROR);
    }
}
static int is_valid_name (const char *name)
{
    for (const char *c = name; *c != '\0'; c++)
    {
        if (!(*c >= 'a' && *c <= 'z') && !(*c >= '0' && *c <= '9'))
        {
            return 0;
        }
    }
    return 1;
}
static int validate_line (const BusLine *line)
{
    if (is_valid_name (line->name) == 0)
    {
        printf (NAME_ERROR);
        return 0;
    }
    if (line->distance < MIN_DISTANCE || line->distance > MAX_DISTANCE)
    {
        printf (DISTANCE_ERROR);
        return 0;
    }
    if (line->duration < MIN_DURATION || line->duration > MAX_DURATION)
    {
        printf (DURATION_ERROR);
        return 0;
    }
    if (line->frequency < MIN_FREQUENCY || line->frequency > MAX_FREQUENCY)
    {
        printf (FREQUENCY_ERROR);
        return 0;
    }
    return 1;
}
static int read_lines (BusLine *lines, int n)
{
    char buffer[BUF_SIZE];
    int count = 0;

    while (count < n)
    {
        printf (LINE_PROMPT);
        if (fgets (buffer, BUF_SIZE, stdin) == NULL)
        {
            return 0;
        }
        BusLine temp;
        if (sscanf (buffer, "%20[^,],%d,%d,%d", temp.name, &temp.distance, &temp.duration, &temp.frequency) != 4)
        {
            printf (FORMAT_ERROR);
            continue;
        }
        if (validate_line (&temp))
        {
            lines[count] = temp;
            count++;
        }
    }
    return 1;
}
static void sort_by_mode (BusLine *lines, int n, const char *mode)
{
    BusLine *end = lines + n - 1;
    if (strcmp (mode, "name") == 0)
    {
        bus_bubble_sort (lines, end);
    }
    if (strcmp (mode, "distance") == 0)
    {
        bus_quick_sort (lines, end, DISTANCE);
    }
    if (strcmp (mode, "duration") == 0)
    {
        bus_quick_sort (lines, end, DURATION);
    }
    if (strcmp (mode, "frequency") == 0)
    {
        bus_quick_sort (lines, end, FREQUENCY);
    }
}
static void print_lines (const BusLine *lines, int n)
{
    for (int i = 0; i < n; i++)
    {
        printf ("%s,%d,%d,%d\n", lines[i].name, lines[i].distance, lines[i].duration, lines[i].frequency);
    }
}
static void print_test (int num, int passed, const char *msg)
{
    if (passed)
    {
        printf ("TEST %d PASSED: %s\n", num, msg);
    }
    else
    {
        printf ("TEST %d FAILED: %s\n", num, msg);
    }
}
static int run_tests (BusLine *lines, int n)
{
    BusLine *end = lines + n - 1;
    BusLine *original = malloc (n * sizeof (BusLine));
    if (original == NULL)
    {
        return 0;
    }
    memcpy (original, lines, n * sizeof (BusLine));
    const BusLine *orig_end = original + n - 1;
    int test_num = 1;
    bus_quick_sort (lines, end, DISTANCE);
    print_test (test_num++, is_sorted_by_distance (lines, end), "sorted by distance");
    print_test (test_num++, is_equal (lines, end, original, orig_end), "same lines as before");
    bus_quick_sort (lines, end, DURATION);
    print_test (test_num++, is_sorted_by_duration (lines, end), "sorted by duration");
    print_test (test_num++, is_equal (lines, end, original, orig_end), "same lines as before");
    bus_quick_sort (lines, end, FREQUENCY);
    print_test (test_num++, is_sorted_by_frequency (lines, end), "sorted by frequency");
    print_test (test_num++, is_equal (lines, end, original, orig_end), "same lines as before");
    bus_bubble_sort (lines, end);
    print_test (test_num++, is_sorted_by_name (lines, end), "sorted by name");
    print_test (test_num++, is_equal (lines, end, original, orig_end), "same lines as before");
    free (original);
    return 1;
}
int main (int argc, char *argv[])
{
    if (argc != 2)
    {
        printf (USAGE_MSG);
        return EXIT_FAILURE;
    }
    if (is_valid_mode (argv[1]) == 0)
    {
        printf (USAGE_MSG);
        return EXIT_FAILURE;
    }
    const int n = read_num_lines ();
    if (n == -1)
    {
        return EXIT_FAILURE;
    }

    BusLine *lines = malloc (n * sizeof (BusLine));
    if (lines == NULL)
    {
        return EXIT_FAILURE;
    }

    if (read_lines (lines, n) == 0)
    {
        free (lines);
        return EXIT_FAILURE;
    }
    if (strcmp (argv[1], "test") == 0)
    {
        int ok = run_tests (lines, n);
        free (lines);
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    sort_by_mode (lines, n, argv[1]);
    print_lines (lines, n);
    free (lines);
    return EXIT_SUCCESS;
}