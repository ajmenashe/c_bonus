#include "viz_input.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* Ex2's limits (ex2/main.c). */
#define MIN_DISTANCE  0
#define MAX_DISTANCE  1000
#define MIN_DURATION  10
#define MAX_DURATION  100
#define MIN_FREQUENCY 1
#define MAX_FREQUENCY 50
#define MAX_NAME_LEN  (NAME_LEN - 1)

/* Longest number field we try to parse; longer is always out of range. */
#define MAX_NUM_LEN 11

/* Ex2's prompts and messages, so typed input feels the same. */
#define NUM_LINES_PROMPT "Enter number of lines. Then enter\n"
#define LINE_PROMPT      "Enter line info. Then enter\n"
#define NUM_LINES_MSG    "number of lines should be an integer between 1 and 20"
#define FORMAT_MSG       "line should be in the format name,distance,duration,frequency"
#define NAME_MSG         "bus name should contain only digits and small chars"
#define NAME_LEN_MSG     "bus name should be 1 to 20 characters long"
#define DISTANCE_MSG     "distance should be an integer between 0 and 1000 (includes)"
#define DURATION_MSG     "duration should be an integer between 10 and 100 (includes)"
#define FREQUENCY_MSG    "frequency should be an integer between 1 and 50 (includes)"
#define TOO_LONG_MSG     "line is too long (at most 100 characters)"
#define NUL_MSG          "line contains a NUL byte"

typedef enum LineStatus
{
    LINE_OK,
    LINE_EOF,      /* end of input before any character */
    LINE_TOO_LONG, /* the rest of the line was read and dropped */
    LINE_NUL       /* the line had a '\0' byte; the rest was dropped */
} LineStatus;

/*
 * Reads one line into buf (cap >= VIZ_MAX_LINE_LEN + 1), without the
 * newline and without a trailing '\r'. Reads byte by byte, so a long line
 * can never overflow buf and a NUL byte can't hide the rest of the line.
 */
static LineStatus read_line (FILE *in, char *buf, size_t cap)
{
    size_t len = 0;
    int too_long = 0;
    int nul = 0;
    int c = getc (in);

    if (c == EOF)
    {
        return LINE_EOF;
    }
    while (c != EOF && c != '\n')
    {
        if (c == '\0')
        {
            nul = 1;
        }
        else if (len + 1 < cap)
        {
            buf[len++] = (char) c;
        }
        else
        {
            too_long = 1;
        }
        c = getc (in);
    }
    if (len > 0 && buf[len - 1] == '\r')
    {
        len--;
    }
    buf[len] = '\0';
    if (nul)
    {
        return LINE_NUL;
    }
    return too_long ? LINE_TOO_LONG : LINE_OK;
}

/*
 * Parses text[0..len-1] as a whole decimal int in [min, max]. An optional
 * sign is allowed (so "-5" is reported as out of range, not as a format
 * error); nothing else, not even spaces.
 */
static int parse_int (const char *text, size_t len, int min, int max, int *out)
{
    char buf[MAX_NUM_LEN + 1];
    char *rest = NULL;
    long value;
    size_t i = 0;

    if (len == 0 || len > MAX_NUM_LEN)
    {
        return 0;
    }
    memcpy (buf, text, len);
    buf[len] = '\0';
    if (buf[0] == '-' || buf[0] == '+')
    {
        i = 1;
    }
    if (buf[i] == '\0')
    {
        return 0;
    }
    for (; buf[i] != '\0'; i++)
    {
        if (buf[i] < '0' || buf[i] > '9')
        {
            return 0;
        }
    }
    errno = 0;
    value = strtol (buf, &rest, 10);
    if (errno != 0 || *rest != '\0' || value < min || value > max)
    {
        return 0;
    }
    *out = (int) value;
    return 1;
}

static int parse_count (const char *text, size_t *n)
{
    int value;
    if (!parse_int (text, strlen (text), 1, VIZ_MAX_LINES, &value))
    {
        return 0;
    }
    *n = (size_t) value;
    return 1;
}

/* Parses "name,distance,duration,frequency". Returns NULL or the error. */
static const char *parse_bus_line (const char *text, BusLine *line)
{
    const char *field[4];
    size_t len[4];
    const char *p = text;

    for (int k = 0; k < 4; k++)
    {
        const char *comma = strchr (p, ',');
        field[k] = p;
        if (k < 3)
        {
            if (comma == NULL)
            {
                return FORMAT_MSG;
            }
            len[k] = (size_t) (comma - p);
            p = comma + 1;
        }
        else
        {
            if (comma != NULL)
            {
                return FORMAT_MSG;
            }
            len[k] = strlen (p);
        }
    }

    if (len[0] == 0 || len[0] > MAX_NAME_LEN)
    {
        return NAME_LEN_MSG;
    }
    for (size_t i = 0; i < len[0]; i++)
    {
        char c = field[0][i];
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9'))
        {
            return NAME_MSG;
        }
    }

    BusLine temp;
    memset (&temp, 0, sizeof (temp));
    memcpy (temp.name, field[0], len[0]);
    temp.name[len[0]] = '\0';
    if (!parse_int (field[1], len[1], MIN_DISTANCE, MAX_DISTANCE, &temp.distance))
    {
        return DISTANCE_MSG;
    }
    if (!parse_int (field[2], len[2], MIN_DURATION, MAX_DURATION, &temp.duration))
    {
        return DURATION_MSG;
    }
    if (!parse_int (field[3], len[3], MIN_FREQUENCY, MAX_FREQUENCY, &temp.frequency))
    {
        return FREQUENCY_MSG;
    }
    *line = temp;
    return NULL;
}

static const char *status_msg (LineStatus status)
{
    return status == LINE_TOO_LONG ? TOO_LONG_MSG : NUL_MSG;
}

int viz_read_file (FILE *in, const char *source, BusLine *lines, size_t *n,
                   FILE *err)
{
    char buf[VIZ_MAX_LINE_LEN + 1];
    size_t count;
    size_t line_no = 1;
    LineStatus status = read_line (in, buf, sizeof (buf));

    if (status == LINE_EOF)
    {
        fprintf (err, "%s: empty input, expected the number of lines\n", source);
        return 0;
    }
    if (status != LINE_OK)
    {
        fprintf (err, "%s:%zu: %s\n", source, line_no, status_msg (status));
        return 0;
    }
    if (!parse_count (buf, &count))
    {
        fprintf (err, "%s:%zu: %s\n", source, line_no, NUM_LINES_MSG);
        return 0;
    }

    for (size_t i = 0; i < count; i++)
    {
        line_no++;
        status = read_line (in, buf, sizeof (buf));
        if (status == LINE_EOF)
        {
            fprintf (err, "%s: expected %zu bus lines, found only %zu\n", source, count, i);
            return 0;
        }
        const char *msg = status == LINE_OK ? parse_bus_line (buf, &lines[i])
                                            : status_msg (status);
        if (msg != NULL)
        {
            fprintf (err, "%s:%zu: %s\n", source, line_no, msg);
            return 0;
        }
    }
    *n = count;
    return 1;
}

int viz_read_interactive (FILE *in, FILE *out, BusLine *lines, size_t *n)
{
    char buf[VIZ_MAX_LINE_LEN + 1];
    size_t count = 0;
    LineStatus status;

    while (1)
    {
        fputs (NUM_LINES_PROMPT, out);
        fflush (out);
        status = read_line (in, buf, sizeof (buf));
        if (status == LINE_EOF)
        {
            return 0;
        }
        if (status == LINE_OK && parse_count (buf, &count))
        {
            break;
        }
        fprintf (out, "Error: %s\n", NUM_LINES_MSG);
    }

    size_t i = 0;
    while (i < count)
    {
        fputs (LINE_PROMPT, out);
        fflush (out);
        status = read_line (in, buf, sizeof (buf));
        if (status == LINE_EOF)
        {
            return 0;
        }
        const char *msg = status == LINE_OK ? parse_bus_line (buf, &lines[i])
                                            : status_msg (status);
        if (msg != NULL)
        {
            fprintf (out, "Error: %s\n", msg);
            continue;
        }
        i++;
    }
    *n = count;
    return 1;
}

/* Asks until the answer is one of `valid` (single characters). */
static int ask (FILE *in, FILE *out, const char *question, const char *valid,
                char *answer)
{
    char buf[VIZ_MAX_LINE_LEN + 1];

    while (1)
    {
        fputs (question, out);
        fflush (out);
        LineStatus status = read_line (in, buf, sizeof (buf));
        if (status == LINE_EOF)
        {
            return 0;
        }
        if (status == LINE_OK && strlen (buf) == 1 && strchr (valid, buf[0]) != NULL)
        {
            *answer = buf[0];
            return 1;
        }
        fprintf (out, "Please enter one of: %s\n", valid);
    }
}

int viz_menu (FILE *in, FILE *out, VizMenuChoice *choice)
{
    char answer;

    fputs ("=== Ex2 sort visualizer ===\n", out);
    if (!ask (in, out,
              "Choose a sort:\n"
              "  1) bubble sort by name\n"
              "  2) quick sort by distance\n"
              "  3) quick sort by duration\n"
              "  4) quick sort by frequency\n"
              "  q) quit\n"
              "> ", "1234q", &answer) || answer == 'q')
    {
        return 0;
    }
    choice->sort = answer == '1' ? VIZ_MENU_BUBBLE : VIZ_MENU_QUICK;
    choice->key = answer == '3' ? DURATION : answer == '4' ? FREQUENCY : DISTANCE;

    if (!ask (in, out,
              "Input:\n"
              "  1) the built-in example\n"
              "  2) type my own lines (Ex2's format)\n"
              "> ", "12", &answer))
    {
        return 0;
    }
    choice->typed = answer == '2';
    return 1;
}
