#ifndef VIZ_CHECK_H
#define VIZ_CHECK_H

/*
 * Small helpers shared by the visualizer's C tests (tests/c/test_viz_*.c):
 * a CHECK macro that counts checks and failures, a fixed-seed random
 * generator (the same sequence on every machine, unlike rand()), and
 * generators for BusLine arrays with many ties.
 */

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sort_bus_lines.h"

static long viz_checks = 0;
static long viz_failures = 0;

/* Stop printing after this many failures; the count still goes up. */
#define VIZ_MAX_PRINTED_FAILURES 20

static inline void viz_check_impl (int ok, const char *file, int line,
                                   const char *fmt, ...)
{
    viz_checks++;
    if (ok)
    {
        return;
    }
    viz_failures++;
    if (viz_failures <= VIZ_MAX_PRINTED_FAILURES)
    {
        va_list args;
        fprintf (stderr, "FAIL %s:%d: ", file, line);
        va_start (args, fmt);
        vfprintf (stderr, fmt, args);
        va_end (args);
        fputc ('\n', stderr);
    }
}

/* CHECK (condition, "printf-style message", ...) */
#define CHECK(cond, ...) viz_check_impl ((cond) ? 1 : 0, __FILE__, __LINE__, __VA_ARGS__)

/* Prints the totals; returns the process exit code. */
static inline int viz_report (const char *suite)
{
    printf ("%s: %ld checks, %ld failures\n", suite, viz_checks, viz_failures);
    return viz_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* xorshift32: deterministic, the same on every platform. */
static uint32_t viz_rng_state = 1;

static inline void viz_seed (uint32_t seed)
{
    viz_rng_state = seed != 0 ? seed : 1;
}

static inline uint32_t viz_rand (void)
{
    uint32_t x = viz_rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    viz_rng_state = x;
    return x;
}

/* A value in [0, bound). */
static inline int viz_rand_below (int bound)
{
    return (int) (viz_rand () % (uint32_t) bound);
}

typedef enum VizShape
{
    VIZ_SHAPE_RANDOM,    /* keys and names from small ranges: many ties */
    VIZ_SHAPE_WIDE,      /* keys and names from large ranges: few ties */
    VIZ_SHAPE_EQUAL,     /* every key and name equal */
    VIZ_SHAPE_SORTED,    /* already in order (every key and the name) */
    VIZ_SHAPE_REVERSED,  /* in reverse order */
    VIZ_SHAPE_COUNT
} VizShape;

static inline const char *viz_shape_name (VizShape shape)
{
    static const char *const names[] = {"random", "wide", "equal", "sorted", "reversed"};
    return shape < VIZ_SHAPE_COUNT ? names[shape] : "?";
}

/*
 * Fills lines[0..n-1]. Every byte is set (memset first), so the name
 * buffers have no garbage after the '\0'.
 */
static inline void viz_make_lines (BusLine *lines, int n, VizShape shape)
{
    memset (lines, 0, (size_t) n * sizeof (BusLine));
    for (int i = 0; i < n; i++)
    {
        int v;
        switch (shape)
        {
            case VIZ_SHAPE_EQUAL:
                v = 7;
                break;
            case VIZ_SHAPE_SORTED:
                v = i;
                break;
            case VIZ_SHAPE_REVERSED:
                v = n - i;
                break;
            case VIZ_SHAPE_WIDE:
                v = viz_rand_below (100000);
                break;
            default:
                v = viz_rand_below (5);
                break;
        }
        int name_v = shape == VIZ_SHAPE_RANDOM ? viz_rand_below (6)
                   : shape == VIZ_SHAPE_WIDE ? viz_rand_below (100000) : v;
        /* "l" + 6 digits: zero-padded, so strcmp order == numeric order. */
        snprintf (lines[i].name, NAME_LEN, "l%06d", name_v);
        lines[i].distance = v;
        lines[i].duration = shape == VIZ_SHAPE_RANDOM ? viz_rand_below (4) : v;
        lines[i].frequency = shape == VIZ_SHAPE_RANDOM ? viz_rand_below (3) : v;
    }
}

/* 1 if both arrays hold the same lines in the same order (every name byte). */
static inline int viz_same_lines (const BusLine *a, const BusLine *b, int n)
{
    for (int i = 0; i < n; i++)
    {
        if (memcmp (a[i].name, b[i].name, NAME_LEN) != 0
            || a[i].distance != b[i].distance || a[i].duration != b[i].duration
            || a[i].frequency != b[i].frequency)
        {
            return 0;
        }
    }
    return 1;
}

static inline int viz_key (const BusLine *line, SortType type)
{
    return type == DURATION ? line->duration
         : type == FREQUENCY ? line->frequency : line->distance;
}

/* FNV-1a over every field of every line: a fingerprint of the array's state. */
static inline uint64_t viz_hash_lines (const BusLine *lines, int n)
{
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < n; i++)
    {
        const unsigned char *name = (const unsigned char *) lines[i].name;
        int ints[3] = {lines[i].distance, lines[i].duration, lines[i].frequency};
        const unsigned char *raw = (const unsigned char *) ints;
        for (int k = 0; k < NAME_LEN; k++)
        {
            h = (h ^ name[k]) * 1099511628211ULL;
        }
        for (size_t k = 0; k < sizeof (ints); k++)
        {
            h = (h ^ raw[k]) * 1099511628211ULL;
        }
    }
    return h;
}

#endif /* VIZ_CHECK_H */
