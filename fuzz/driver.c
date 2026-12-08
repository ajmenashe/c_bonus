/*
 * A fuzz driver for fuzz_graph.c that needs no libFuzzer: plain gcc with
 * AddressSanitizer and UBSan. Plan: docs/plans/fuzzing.md
 *
 *   driver replay [-v] PATH...
 *       Run every file given, and every file directly inside every folder
 *       given (sorted by name). -v prints each file's status.
 *   driver fuzz -t SECONDS -s SEED -o CRASH_DIR [-d DICT] PATH...
 *       Mutate the inputs in PATH... for SECONDS. The same seed gives the
 *       same sequence of inputs. Before a crash kills the process, the input
 *       that caused it is written to CRASH_DIR/crash-s<SEED>-i<ITERATION>.
 *
 * No coverage feedback: an input joins the pool when it gives a (status,
 * line) pair not seen before, which keeps the pool spread across the
 * loader's error paths. Mutations are byte-level and CSV-aware.
 */

#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "fuzz_graph.h"

/* From the sanitizer runtime (ASan/UBSan): called just before a report kills
 * the process. */
void __sanitizer_set_death_callback (void (*callback) (void));

#define MAX_INPUT   (4u << 20)     /* 4 MiB: 100,000 segments fit */
#define MAX_POOL    4096
#define MAX_TOKENS  256
#define NUM_STATUS  ((int) GRAPH_ERR_TOO_MANY_ROWS + 1)
#define LINE_BUCKETS 40

typedef struct Buf
{
    uint8_t *data;
    size_t len;
} Buf;

/* ---------- small helpers ---------- */

static void die (const char *what)
{
    fprintf (stderr, "driver: %s\n", what);
    exit (2);
}

static void *xmalloc (size_t n)
{
    void *p = malloc (n == 0 ? 1 : n);
    if (p == NULL)
    {
        die ("out of memory");
    }
    return p;
}

static int read_file (const char *path, Buf *out)
{
    FILE *f = fopen (path, "rb");
    if (f == NULL)
    {
        return -1;
    }
    size_t cap = 4096, len = 0;
    uint8_t *data = xmalloc (cap);
    size_t got;
    while ((got = fread (data + len, 1, cap - len, f)) > 0)
    {
        len += got;
        if (len == cap)
        {
            if (cap >= MAX_INPUT)
            {
                break;
            }
            cap *= 2;
            uint8_t *bigger = realloc (data, cap);
            if (bigger == NULL)
            {
                die ("out of memory");
            }
            data = bigger;
        }
    }
    fclose (f);
    out->data = data;
    out->len = len;
    return 0;
}

static int cmp_str (const void *a, const void *b)
{
    return strcmp (*(char *const *) a, *(char *const *) b);
}

/* Every file named in paths, folders expanded one level, sorted per folder. */
static char **list_files (char **paths, int n_paths, int *n_out)
{
    int cap = 64, n = 0;
    char **files = xmalloc (sizeof *files * (size_t) cap);
    for (int i = 0; i < n_paths; i++)
    {
        struct stat st;
        if (stat (paths[i], &st) != 0)
        {
            fprintf (stderr, "driver: %s: %s\n", paths[i], strerror (errno));
            exit (2);
        }
        int first = n;
        if (S_ISDIR (st.st_mode))
        {
            DIR *dir = opendir (paths[i]);
            if (dir == NULL)
            {
                die ("cannot open a folder");
            }
            struct dirent *ent;
            while ((ent = readdir (dir)) != NULL)
            {
                if (ent->d_name[0] == '.')
                {
                    continue;
                }
                size_t len = strlen (paths[i]) + strlen (ent->d_name) + 2;
                char *full = xmalloc (len);
                snprintf (full, len, "%s/%s", paths[i], ent->d_name);
                struct stat fst;
                if (stat (full, &fst) != 0 || !S_ISREG (fst.st_mode))
                {
                    free (full);
                    continue;
                }
                if (n == cap)
                {
                    cap *= 2;
                    char **bigger = realloc (files, sizeof *files * (size_t) cap);
                    if (bigger == NULL)
                    {
                        die ("out of memory");
                    }
                    files = bigger;
                }
                files[n++] = full;
            }
            closedir (dir);
            qsort (files + first, (size_t) (n - first), sizeof *files, cmp_str);
        }
        else
        {
            if (n == cap)
            {
                cap *= 2;
                char **bigger = realloc (files, sizeof *files * (size_t) cap);
                if (bigger == NULL)
                {
                    die ("out of memory");
                }
                files = bigger;
            }
            files[n] = xmalloc (strlen (paths[i]) + 1);
            strcpy (files[n++], paths[i]);
        }
    }
    *n_out = n;
    return files;
}

/* ---------- crash saving ---------- */

static const uint8_t *g_current = NULL;   /* the input being run */
static size_t g_current_len = 0;
static const char *g_crash_dir = NULL;
static unsigned long long g_seed = 0;
static unsigned long long g_iter = 0;

static void save_current (void)
{
    static int saved = 0;
    if (saved || g_current == NULL || g_crash_dir == NULL)
    {
        return;
    }
    saved = 1;
    char path[4096];
    snprintf (path, sizeof path, "%s/crash-s%llu-i%llu", g_crash_dir, g_seed, g_iter);
    int fd = open (path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0)
    {
        size_t done = 0;
        while (done < g_current_len)
        {
            ssize_t w = write (fd, g_current + done, g_current_len - done);
            if (w <= 0)
            {
                break;
            }
            done += (size_t) w;
        }
        close (fd);
        fprintf (stderr, "driver: crashing input saved to %s (%zu bytes)\n", path, g_current_len);
    }
}

static void on_signal (int sig)
{
    save_current ();
    signal (sig, SIG_DFL);
    raise (sig);
}

static void install_crash_handlers (void)
{
    __sanitizer_set_death_callback (save_current);
    struct sigaction sa;
    memset (&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset (&sa.sa_mask);
    sigaction (SIGABRT, &sa, NULL);
    sigaction (SIGSEGV, &sa, NULL);
    sigaction (SIGBUS, &sa, NULL);
    sigaction (SIGFPE, &sa, NULL);
}

/* ---------- random numbers (xorshift64*) ---------- */

static uint64_t g_rng = 1;

static uint64_t rnd (void)
{
    g_rng ^= g_rng >> 12;
    g_rng ^= g_rng << 25;
    g_rng ^= g_rng >> 27;
    return g_rng * 2685821657736338717ULL;
}

static size_t below (size_t n)          /* 0 .. n-1; n must be > 0 */
{
    return (size_t) (rnd () % n);
}

/* ---------- dictionary (libFuzzer format: optional name=, then "value") ---------- */

static Buf g_tokens[MAX_TOKENS];
static int g_n_tokens = 0;

static int hexval (int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void load_dict (const char *path)
{
    FILE *f = fopen (path, "r");
    if (f == NULL)
    {
        die ("cannot open the dictionary");
    }
    char line[1024];
    while (fgets (line, sizeof line, f) != NULL && g_n_tokens < MAX_TOKENS)
    {
        char *q = strchr (line, '"');
        if (line[0] == '#' || q == NULL)
        {
            continue;
        }
        uint8_t value[1024];
        size_t len = 0;
        for (char *p = q + 1; *p != '\0' && *p != '"'; p++)
        {
            int c = (unsigned char) *p;
            if (c == '\\' && p[1] == 'x' && hexval (p[2]) >= 0 && hexval (p[3]) >= 0)
            {
                c = hexval (p[2]) * 16 + hexval (p[3]);
                p += 3;
            }
            else if (c == '\\' && (p[1] == '\\' || p[1] == '"'))
            {
                c = (unsigned char) *++p;
            }
            value[len++] = (uint8_t) c;
        }
        if (len > 0)
        {
            g_tokens[g_n_tokens].data = xmalloc (len);
            memcpy (g_tokens[g_n_tokens].data, value, len);
            g_tokens[g_n_tokens].len = len;
            g_n_tokens++;
        }
    }
    fclose (f);
}

/* ---------- mutations ---------- */

/* Work buffer: always MAX_INPUT bytes; *len is how much is used. */

static int insert_bytes (uint8_t *b, size_t *len, size_t at, const uint8_t *src, size_t n)
{
    if (*len + n > MAX_INPUT)
    {
        return 0;
    }
    memmove (b + at + n, b + at, *len - at);
    memcpy (b + at, src, n);
    *len += n;
    return 1;
}

static void erase_bytes (uint8_t *b, size_t *len, size_t at, size_t n)
{
    memmove (b + at, b + at + n, *len - at - n);
    *len -= n;
}

/* A random line: [*start, *end), end after its '\n' if it has one. */
static int pick_line (const uint8_t *b, size_t len, size_t *start, size_t *end)
{
    if (len == 0)
    {
        return 0;
    }
    size_t at = below (len);
    size_t s = at;
    while (s > 0 && b[s - 1] != '\n')
    {
        s--;
    }
    size_t e = at;
    while (e < len && b[e] != '\n')
    {
        e++;
    }
    if (e < len)
    {
        e++;
    }
    *start = s;
    *end = e;
    return 1;
}

static const char *const BOUNDARY[] = {
    "0", "1", "-1", "2", "9", "10", "00", "000000000001", "-0", "0.0", "-0.0",
    "20", "21", "63", "64", "65", "89.9999999", "90", "90.0000001", "-90", "-90.1",
    "179.9", "180", "180.0000000001", "-180", "-181", "100000", "100001", "7200",
    "7201", "1440", "1441", "10000", "10001", "99999", "2147483647", "2147483648",
    "4294967296", "9223372036854775807", "99999999999999999999", "1.", ".5", "1e3",
    "0x10", "+1", " 1", "1 ",
};

/* A numeric run (digits, '-' and '.') at a random spot, replaced by a boundary value. */
static void replace_number (uint8_t *b, size_t *len)
{
    if (*len == 0)
    {
        return;
    }
    size_t at = below (*len);
    while (at < *len && !(b[at] >= '0' && b[at] <= '9'))
    {
        at++;
    }
    if (at == *len)
    {
        return;
    }
    size_t s = at, e = at;
    while (s > 0 && ((b[s - 1] >= '0' && b[s - 1] <= '9') || b[s - 1] == '-' || b[s - 1] == '.'))
    {
        s--;
    }
    while (e < *len && ((b[e] >= '0' && b[e] <= '9') || b[e] == '-' || b[e] == '.'))
    {
        e++;
    }
    const char *v = BOUNDARY[below (sizeof BOUNDARY / sizeof BOUNDARY[0])];
    size_t vlen = strlen (v);
    if (*len - (e - s) + vlen > MAX_INPUT)
    {
        return;
    }
    erase_bytes (b, len, s, e - s);
    insert_bytes (b, len, s, (const uint8_t *) v, vlen);
}

/* A whole valid-shaped input: n_stops stops and n_segs segments of one line
 * shuttling between stops 0 and 1. Used to reach the size limits. */
static void generate_big (uint8_t *b, size_t *len)
{
    static const int STOP_COUNTS[] = { 1, 2, 3, 9999, 10000, 10001 };
    static const int SEG_COUNTS[] = { 0, 1, 2, 99999, 100000, 100001 };
    int n_stops = STOP_COUNTS[below (6)];
    int n_segs = SEG_COUNTS[below (6)];
    if (n_stops > 3 && n_segs > 3)
    {
        n_segs = 3;      /* keep one of the two small: each run must stay fast */
    }
    size_t n = 0;
    n += (size_t) snprintf ((char *) b + n, MAX_INPUT - n, "stop_id,name,lat,lon\n");
    for (int i = 0; i < n_stops && n + 64 < MAX_INPUT; i++)
    {
        n += (size_t) snprintf ((char *) b + n, MAX_INPUT - n, "%d,S%d,31.%d,35.%d\n", i, i, i, i);
    }
    n += (size_t) snprintf ((char *) b + n, MAX_INPUT - n,
                            "----SEGMENTS----\nline,direction,from_stop_id,to_stop_id,"
                            "distance_m,duration_s,frequency_min\n");
    for (int i = 0; i < n_segs && n + 64 < MAX_INPUT; i++)
    {
        n += (size_t) snprintf ((char *) b + n, MAX_INPUT - n, "x,0,%d,%d,100,60,10\n",
                                i % 2, (i + 1) % 2);
    }
    *len = n;
}

/* Copy one comma-separated field of a random line over another field of the
 * same line, e.g. to_stop_id := from_stop_id. */
static void copy_field (uint8_t *b, size_t *len)
{
    size_t s, e;
    if (!pick_line (b, *len, &s, &e))
    {
        return;
    }
    size_t starts[16], ends[16];
    int n = 0;
    size_t f = s;
    for (size_t i = s; i <= e && n < 16; i++)
    {
        if (i == e || b[i] == ',' || b[i] == '\n' || b[i] == '\r')
        {
            starts[n] = f;
            ends[n] = i;
            n++;
            f = i + 1;
            if (i == e || b[i] != ',')
            {
                break;
            }
        }
    }
    if (n < 2)
    {
        return;
    }
    int from = (int) below ((size_t) n), to = (int) below ((size_t) n);
    if (from == to)
    {
        return;
    }
    uint8_t value[GRAPH_MAX_LINE * 4];
    size_t vlen = ends[from] - starts[from];
    if (vlen > sizeof value)
    {
        return;
    }
    memcpy (value, b + starts[from], vlen);
    erase_bytes (b, len, starts[to], ends[to] - starts[to]);
    insert_bytes (b, len, starts[to], value, vlen);
}

static const uint8_t SPECIAL[] = { ',', '\n', '\r', '\0', '-', '.', '0', '9', 'a', 'z', 'A', ' ',
                                   '"', '\t', 0x7f, 0x80, 0xff };

static void mutate_once (uint8_t *b, size_t *len, const Buf *pool, int n_pool)
{
    size_t s, e;
    switch (below (15))
    {
    case 0:                                         /* flip a bit */
        if (*len > 0)
        {
            b[below (*len)] ^= (uint8_t) (1u << below (8));
        }
        break;
    case 1:                                         /* set a special byte */
        if (*len > 0)
        {
            b[below (*len)] = SPECIAL[below (sizeof SPECIAL)];
        }
        break;
    case 2:                                         /* insert a special byte */
    {
        uint8_t c = SPECIAL[below (sizeof SPECIAL)];
        insert_bytes (b, len, below (*len + 1), &c, 1);
        break;
    }
    case 3:                                         /* delete a few bytes */
        if (*len > 0)
        {
            size_t at = below (*len);
            size_t n = 1 + below (8);
            erase_bytes (b, len, at, n > *len - at ? *len - at : n);
        }
        break;
    case 4:                                         /* duplicate a line, maybe many times */
        if (pick_line (b, *len, &s, &e) && e > s)
        {
            size_t times = below (4) == 0 ? 1 + below (64) : 1;
            uint8_t line[GRAPH_MAX_LINE * 4];
            size_t n = e - s < sizeof line ? e - s : sizeof line;
            memcpy (line, b + s, n);
            for (size_t k = 0; k < times; k++)
            {
                if (!insert_bytes (b, len, e, line, n))
                {
                    break;
                }
            }
        }
        break;
    case 5:                                         /* delete a line */
        if (pick_line (b, *len, &s, &e))
        {
            erase_bytes (b, len, s, e - s);
        }
        break;
    case 6:                                         /* swap two lines (move one) */
        if (pick_line (b, *len, &s, &e) && e - s < GRAPH_MAX_LINE * 4)
        {
            uint8_t line[GRAPH_MAX_LINE * 4];
            size_t n = e - s;
            memcpy (line, b + s, n);
            erase_bytes (b, len, s, n);
            size_t s2, e2;
            size_t at = pick_line (b, *len, &s2, &e2) ? s2 : 0;
            insert_bytes (b, len, at, line, n);
        }
        break;
    case 7:                                         /* a number becomes a boundary value */
        replace_number (b, len);
        break;
    case 8:                                         /* insert a dictionary token */
        if (g_n_tokens > 0)
        {
            const Buf *t = &g_tokens[below ((size_t) g_n_tokens)];
            insert_bytes (b, len, below (*len + 1), t->data, t->len);
        }
        break;
    case 9:                                         /* overwrite with a dictionary token */
        if (g_n_tokens > 0 && *len > 0)
        {
            const Buf *t = &g_tokens[below ((size_t) g_n_tokens)];
            size_t at = below (*len);
            size_t n = t->len < *len - at ? t->len : *len - at;
            memcpy (b + at, t->data, n);
        }
        break;
    case 10:                                        /* pad a line to the length limit */
        if (pick_line (b, *len, &s, &e))
        {
            size_t body = e - s - (e > s && b[e - 1] == '\n' ? 1 : 0);
            size_t want = GRAPH_MAX_LINE - 1 + below (3);    /* 511, 512 or 513 bytes */
            if (want > body)
            {
                uint8_t pad[GRAPH_MAX_LINE + 2];
                memset (pad, below (2) ? '0' : 'a', want - body);
                insert_bytes (b, len, s + body, pad, want - body);
            }
        }
        break;
    case 11:                                        /* splice in part of another input */
        if (n_pool > 0)
        {
            const Buf *o = &pool[below ((size_t) n_pool)];
            if (o->len > 0)
            {
                size_t from = below (o->len);
                size_t n = 1 + below (o->len - from);
                if (n > 4096)
                {
                    n = 4096;
                }
                insert_bytes (b, len, below (*len + 1), o->data + from, n);
            }
        }
        break;
    case 13:                                        /* copy a field over another */
        copy_field (b, len);
        break;
    case 12:                                        /* truncate */
        if (*len > 0)
        {
            *len = below (*len + 1);
        }
        break;
    default:                                        /* rarely: a big generated input */
        if (below (16) == 0)
        {
            generate_big (b, len);
        }
        else if (*len > 0)
        {
            b[below (*len)] = (uint8_t) rnd ();
        }
        break;
    }
}

/* ---------- running ---------- */

static unsigned long long g_status_count[NUM_STATUS];

static void run_one (const uint8_t *data, size_t len)
{
    g_current = data;
    g_current_len = len;
    LLVMFuzzerTestOneInput (data, len);
    g_status_count[fuzz_graph_last_status]++;
}

static void print_stats (unsigned long long runs, double seconds)
{
    printf ("runs: %llu in %.1f s (%.0f inputs/s, 3 loads each)\n", runs, seconds,
            seconds > 0 ? (double) runs / seconds : 0.0);
    for (int s = 0; s < NUM_STATUS; s++)
    {
        if (g_status_count[s] > 0)
        {
            printf ("  %-26s %llu\n", graph_status_str ((GraphStatus) s), g_status_count[s]);
        }
    }
}

static double now (void)
{
    struct timespec ts;
    clock_gettime (CLOCK_MONOTONIC, &ts);
    return (double) ts.tv_sec + (double) ts.tv_nsec / 1e9;
}

static int replay (int argc, char **argv)
{
    int verbose = 0, first = 0;
    if (argc > 0 && strcmp (argv[0], "-v") == 0)
    {
        verbose = 1;
        first = 1;
    }
    int n = 0;
    char **files = list_files (argv + first, argc - first, &n);
    double start = now ();
    for (int i = 0; i < n; i++)
    {
        Buf in;
        if (read_file (files[i], &in) != 0)
        {
            fprintf (stderr, "driver: cannot read %s\n", files[i]);
            return 2;
        }
        run_one (in.data, in.len);
        if (verbose)
        {
            printf ("%-40s %s\n", files[i], graph_status_str (fuzz_graph_last_status));
        }
        free (in.data);
        free (files[i]);
    }
    free (files);
    printf ("replay: %d files, no invariant broken\n", n);
    print_stats ((unsigned long long) n, now () - start);
    return 0;
}

static int fuzz (int argc, char **argv)
{
    double seconds = -1;
    const char *dict = NULL;
    int i = 0;
    int have_seed = 0;
    for (; i + 1 < argc && argv[i][0] == '-'; i += 2)
    {
        if (strcmp (argv[i], "-t") == 0)
        {
            seconds = atof (argv[i + 1]);
        }
        else if (strcmp (argv[i], "-s") == 0)
        {
            g_seed = strtoull (argv[i + 1], NULL, 10);
            have_seed = 1;
        }
        else if (strcmp (argv[i], "-o") == 0)
        {
            g_crash_dir = argv[i + 1];
        }
        else if (strcmp (argv[i], "-d") == 0)
        {
            dict = argv[i + 1];
        }
        else
        {
            die ("unknown option");
        }
    }
    if (seconds <= 0 || !have_seed || g_crash_dir == NULL || i >= argc)
    {
        die ("usage: driver fuzz -t SECONDS -s SEED -o CRASH_DIR [-d DICT] PATH...");
    }
    if (dict != NULL)
    {
        load_dict (dict);
    }
    g_rng = g_seed * 0x9E3779B97F4A7C15ULL + 1;

    int n_files = 0;
    char **files = list_files (argv + i, argc - i, &n_files);
    Buf *pool = xmalloc (sizeof *pool * MAX_POOL);
    int n_pool = 0;
    static unsigned char seen[NUM_STATUS][LINE_BUCKETS];
    for (int f = 0; f < n_files && n_pool < MAX_POOL; f++)
    {
        if (read_file (files[f], &pool[n_pool]) != 0)
        {
            fprintf (stderr, "driver: cannot read %s\n", files[f]);
            return 2;
        }
        n_pool++;
        free (files[f]);
    }
    free (files);
    if (n_pool == 0)
    {
        die ("no seed inputs");
    }

    /* Inputs that load (GRAPH_OK): half the runs start from one of them, since
     * the deeper rules only matter in an otherwise valid file. */
    int *ok = xmalloc (sizeof *ok * MAX_POOL);
    int n_ok = 0;
    for (int k = 0; k < n_pool; k++)
    {
        run_one (pool[k].data, pool[k].len);
        if (fuzz_graph_last_status == GRAPH_OK)
        {
            ok[n_ok++] = k;
        }
    }
    static unsigned char seen_ok_size[64];

    uint8_t *work = xmalloc (MAX_INPUT);
    double start = now (), last_report = start;
    unsigned long long added = 0;
    while (now () - start < seconds)
    {
        g_iter++;
        int pick = (n_ok > 0 && below (2) == 0) ? ok[below ((size_t) n_ok)]
                                                : (int) below ((size_t) n_pool);
        const Buf *base = &pool[pick];
        size_t len = base->len;
        memcpy (work, base->data, len);
        int rounds = 1;                       /* 1 half the time, 2 a quarter, ... up to 8 */
        while (rounds < 8 && below (2) == 0)
        {
            rounds++;
        }
        for (int r = 0; r < rounds; r++)
        {
            mutate_once (work, &len, pool, n_pool);
        }
        run_one (work, len);

        /* New (status, line bucket) pair: keep this input. */
        long line = fuzz_graph_last_line;
        int bucket = line < 32 ? (int) line : 32;
        while (line >= 64 && bucket < LINE_BUCKETS - 1)
        {
            line /= 4;
            bucket++;
        }
        int is_new = !seen[fuzz_graph_last_status][bucket];
        seen[fuzz_graph_last_status][bucket] = 1;
        if (fuzz_graph_last_status == GRAPH_OK)
        {
            int size_bucket = 0;              /* valid inputs: one per power-of-two size */
            for (size_t l = len; l > 1 && size_bucket < 63; l /= 2)
            {
                size_bucket++;
            }
            is_new = !seen_ok_size[size_bucket];
            seen_ok_size[size_bucket] = 1;
        }
        if (is_new)
        {
            Buf keep = { xmalloc (len), len };
            memcpy (keep.data, work, len);
            int replacing = n_pool == MAX_POOL;
            int slot = replacing ? (int) below (MAX_POOL) : n_pool++;
            if (replacing)
            {
                free (pool[slot].data);
                for (int k = 0; k < n_ok; k++)       /* the old entry may have been valid */
                {
                    if (ok[k] == slot)
                    {
                        ok[k] = ok[--n_ok];
                        break;
                    }
                }
            }
            pool[slot] = keep;
            if (fuzz_graph_last_status == GRAPH_OK && n_ok < MAX_POOL)
            {
                ok[n_ok++] = slot;
            }
            added++;
        }
        if (now () - last_report >= 10.0)
        {
            last_report = now ();
            fprintf (stderr, "driver: %.0f s, %llu runs, pool %d\n", last_report - start,
                     g_iter, n_pool);
        }
    }
    g_current = NULL;
    for (int k = 0; k < n_pool; k++)
    {
        free (pool[k].data);
    }
    free (pool);
    free (ok);
    free (work);
    for (int k = 0; k < g_n_tokens; k++)
    {
        free (g_tokens[k].data);
    }
    printf ("fuzz: seed %llu, no invariant broken, %llu inputs added to the pool "
            "(pool %d, %d of them valid)\n", g_seed, added, n_pool, n_ok);
    print_stats (g_iter, now () - start);
    return 0;
}

int main (int argc, char **argv)
{
    setvbuf (stdout, NULL, _IOLBF, 0);
    install_crash_handlers ();
    if (argc >= 3 && strcmp (argv[1], "replay") == 0)
    {
        return replay (argc - 2, argv + 2);
    }
    if (argc >= 3 && strcmp (argv[1], "fuzz") == 0)
    {
        return fuzz (argc - 2, argv + 2);
    }
    fprintf (stderr, "usage: driver replay [-v] PATH...\n"
                     "       driver fuzz -t SECONDS -s SEED -o CRASH_DIR [-d DICT] PATH...\n");
    return 2;
}
