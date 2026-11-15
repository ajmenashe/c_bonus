#!/usr/bin/env python3
"""Build data/stops.csv and data/segments.csv from the hand-edited input files.

Inputs (never modified):
    data/input/stops_input.csv   name,lat,lon
    data/input/lines_input.csv   line,direction,frequency_min,seq,stop,minute

Outputs, in the formats of the Part C section of CONTRACT.md (draft):
    data/stops.csv     stop_id,name,lat,lon
    data/segments.csv  line,direction,from_stop_id,to_stop_id,distance_m,duration_s,frequency_min

stop_id is 0..N-1 in stops_input.csv order.

duration_s is the minute difference between two consecutive stops times 60,
or 30 when both stops share a minute.

distance_m is the haversine (great-circle) distance between the two stops'
coordinates, rounded half-up to whole meters. It is shorter than the road
distance the bus actually drives, because roads are never perfectly straight.

Any input error is reported as file:line: message and nothing is written.
The generated text is checked again against the contract before it is
written, so this script never writes a file the contract would reject.

Afterwards it prints Ex2's validation report per (line, direction). Its
checks only flag a direction; they never reject it.

Exit codes: 0 written, 1 input errors, 2 internal or write error.
Standard library only.
"""

import argparse
import math
import os
import re
import sys
import tempfile

# Contract limits (CONTRACT.md, Part C: data files).
STOPS_MIN, STOPS_MAX = 2, 10000
SEGMENTS_MIN, SEGMENTS_MAX = 1, 100000
NAME_MAX_BYTES = 64
LINE_MAX_BYTES = 20
DISTANCE_M_MAX = 100000
DURATION_S_MIN, DURATION_S_MAX = 1, 7200
FREQUENCY_MIN, FREQUENCY_MAX = 1, 1440

# Ex2 limits for the report (ex2/main.c, applied to per-direction totals).
EX2_DISTANCE_M_MAX = 1000 * 1000
EX2_DURATION_S_MIN, EX2_DURATION_S_MAX = 10 * 60, 100 * 60
EX2_FREQUENCY_MIN, EX2_FREQUENCY_MAX = 1, 50

SAME_MINUTE_S = 30
EARTH_RADIUS_M = 6371000.0

STOPS_INPUT_HEADER = ["name", "lat", "lon"]
LINES_INPUT_HEADER = ["line", "direction", "frequency_min", "seq", "stop", "minute"]
STOPS_HEADER = ["stop_id", "name", "lat", "lon"]
SEGMENTS_HEADER = ["line", "direction", "from_stop_id", "to_stop_id",
                   "distance_m", "duration_s", "frequency_min"]

INT_RE = re.compile(r"[0-9]+")
DECIMAL_RE = re.compile(r"-?[0-9]+(\.[0-9]+)?")
LINE_NAME_RE = re.compile(r"[a-z0-9]+")
TOO_BIG = 10 ** 10  # stands in for any integer with more than 9 digits


class Errors:
    """Collects file:line: message errors."""

    def __init__(self):
        self.items = []

    def add(self, file, line, message):
        where = file if line is None else "%s:%d" % (file, line)
        self.items.append("%s: %s" % (where, message))

    def __bool__(self):
        return bool(self.items)


def display_path(path):
    try:
        return os.path.relpath(path).replace(os.sep, "/")
    except ValueError:  # different drive on Windows
        return path


def parse_int(text):
    """Digits only (no sign, point or spaces). Returns None if malformed."""
    if not INT_RE.fullmatch(text):
        return None
    if len(text.lstrip("0")) > 9:
        return TOO_BIG
    return int(text)


def name_problem(name):
    """Contract stop-name rule. Returns a message, or None if valid."""
    size = len(name.encode("utf-8"))
    if size < 1 or size > NAME_MAX_BYTES:
        return "stop name must be 1 to %d bytes, got %d" % (NAME_MAX_BYTES, size)
    for ch in name:
        if not (" " <= ch <= "~"):
            return "stop name has a character that isn't printable English ASCII: %r" % ch
        if ch in ",\"'":
            return "stop name must not contain %s" % ch
    return None


def line_name_problem(line):
    """Ex2's name rule plus the contract's length. Returns a message or None."""
    if not LINE_NAME_RE.fullmatch(line):
        return "line name %r must contain only a-z and 0-9" % line
    if len(line) > LINE_MAX_BYTES:
        return "line name %r is longer than %d bytes" % (line, LINE_MAX_BYTES)
    return None


def decimal_problem(text, what, low, high):
    if not DECIMAL_RE.fullmatch(text):
        return "%s %r is not a decimal number like 31.77865" % (what, text)
    if not (low <= float(text) <= high):
        return "%s %s is outside %d to %d" % (what, text, low, high)
    return None


def split_csv_text(text, file, header, errors):
    """Split text into (line_number, fields) rows after checking the header.

    No quoting: a '"' anywhere is an error. Trailing blank lines are ignored;
    a blank line before the last row is an error.
    """
    lines = text.split("\n")
    lines = [ln[:-1] if ln.endswith("\r") else ln for ln in lines]
    while lines and lines[-1] == "":
        lines.pop()
    if not lines:
        errors.add(file, None, "file is empty; expected header %s" % ",".join(header))
        return []
    if lines[0] != ",".join(header):
        errors.add(file, 1, "header must be exactly %s, got %r" % (",".join(header), lines[0]))
        return []
    rows = []
    for number, text_line in enumerate(lines[1:], start=2):
        if text_line == "":
            errors.add(file, number, "blank line")
            continue
        if '"' in text_line:
            errors.add(file, number, 'quotes (") are not allowed')
            continue
        fields = text_line.split(",")
        if len(fields) != len(header):
            errors.add(file, number, "expected %d fields (%s), got %d"
                       % (len(header), ",".join(header), len(fields)))
            continue
        rows.append((number, fields))
    return rows


def read_csv(path, header, errors):
    file = display_path(path)
    try:
        with open(path, encoding="utf-8-sig", newline="") as f:
            text = f.read()
    except UnicodeDecodeError:
        errors.add(file, None, "file is not valid UTF-8")
        return []
    except OSError as e:
        errors.add(file, None, "cannot read: %s" % e.strerror)
        return []
    return split_csv_text(text, file, header, errors)


def read_stops(path, errors):
    """Returns a list of (name, lat_text, lon_text) in file order."""
    file = display_path(path)
    rows = read_csv(path, STOPS_INPUT_HEADER, errors)
    stops = []
    first_line = {}
    for number, (name, lat, lon) in rows:
        ok = True
        for problem in (name_problem(name),
                        decimal_problem(lat, "lat", -90, 90),
                        decimal_problem(lon, "lon", -180, 180)):
            if problem:
                errors.add(file, number, problem)
                ok = False
        if name in first_line:
            errors.add(file, number, "duplicate stop name %r (first on line %d)"
                       % (name, first_line[name]))
            ok = False
        else:
            first_line[name] = number
        if ok:
            stops.append((name, lat, lon))
    if not errors and not (STOPS_MIN <= len(stops) <= STOPS_MAX):
        errors.add(file, None, "%d stops; the contract allows %d to %d"
                   % (len(stops), STOPS_MIN, STOPS_MAX))
    return stops


def haversine_m(lat1, lon1, lat2, lon2):
    """Great-circle distance in meters (shorter than the road distance)."""
    phi1, phi2 = math.radians(lat1), math.radians(lat2)
    dphi = phi2 - phi1
    dlam = math.radians(lon2 - lon1)
    a = math.sin(dphi / 2) ** 2 + math.cos(phi1) * math.cos(phi2) * math.sin(dlam / 2) ** 2
    return 2 * EARTH_RADIUS_M * math.asin(min(1.0, math.sqrt(a)))


def round_half_up(x):
    return int(math.floor(x + 0.5))


def parse_line_row(number, fields, file, stop_ids, errors):
    """Returns a dict of parsed fields; a field that failed its check is None."""
    line, direction, frequency, seq, stop, minute = fields
    row = {"number": number, "line": line, "direction": direction}

    problem = line_name_problem(line)
    if problem:
        errors.add(file, number, problem)
    if direction not in ("0", "1"):
        errors.add(file, number, "direction must be 0 or 1, got %r" % direction)

    row["frequency"] = parse_int(frequency)
    if row["frequency"] is None:
        errors.add(file, number, "frequency_min %r is not a whole number" % frequency)
    elif not (FREQUENCY_MIN <= row["frequency"] <= FREQUENCY_MAX):
        errors.add(file, number, "frequency_min %s is outside %d to %d"
                   % (frequency, FREQUENCY_MIN, FREQUENCY_MAX))
        row["frequency"] = None

    row["seq"] = parse_int(seq)
    if row["seq"] is None:
        errors.add(file, number, "seq %r is not a whole number" % seq)

    row["stop"] = stop
    row["stop_id"] = stop_ids.get(stop)
    if row["stop_id"] is None:
        errors.add(file, number, "unknown stop name %r (not in stops_input.csv)" % stop)

    row["minute"] = parse_int(minute)
    if row["minute"] is None:
        errors.add(file, number, "minute %r is not a whole number" % minute)
    return row


def check_group(rows, file, stops, errors):
    """Checks one (line, direction) in ride order; returns its segments or []."""
    first = rows[0]
    key = "line %s direction %s" % (first["line"], first["direction"])
    if len(rows) < 2:
        errors.add(file, first["number"], "%s has only one stop; it needs at least 2" % key)
    segments = []
    for index, row in enumerate(rows):
        expected = index + 1
        if row["seq"] is not None and row["seq"] != expected:
            errors.add(file, row["number"], "%s: seq is %d, expected %d (seq must be 1..n in order)"
                       % (key, row["seq"], expected))
        if (row["frequency"] is not None and first["frequency"] is not None
                and row["frequency"] != first["frequency"]):
            errors.add(file, row["number"], "%s: frequency_min %d differs from %d on line %d"
                       % (key, row["frequency"], first["frequency"], first["number"]))
        if index == 0:
            continue
        prev = rows[index - 1]
        if row["stop_id"] is not None and row["stop_id"] == prev["stop_id"]:
            errors.add(file, row["number"], "%s: stop %r appears twice in a row" % (key, row["stop"]))
            continue
        if row["minute"] is None or prev["minute"] is None:
            continue
        if row["minute"] < prev["minute"]:
            errors.add(file, row["number"], "%s: minute %d is earlier than %d on line %d"
                       % (key, row["minute"], prev["minute"], prev["number"]))
            continue
        if row["stop_id"] is None or prev["stop_id"] is None:
            continue
        diff = row["minute"] - prev["minute"]
        duration = SAME_MINUTE_S if diff == 0 else diff * 60
        if duration > DURATION_S_MAX:
            errors.add(file, row["number"], "%s: hop takes %d s; the contract allows at most %d"
                       % (key, duration, DURATION_S_MAX))
            continue
        a, b = stops[prev["stop_id"]], stops[row["stop_id"]]
        distance = round_half_up(haversine_m(float(a[1]), float(a[2]), float(b[1]), float(b[2])))
        if distance > DISTANCE_M_MAX:
            errors.add(file, row["number"], "%s: hop is %d m; the contract allows at most %d"
                       % (key, distance, DISTANCE_M_MAX))
            continue
        segments.append([first["line"], int(first["direction"]), prev["stop_id"],
                         row["stop_id"], distance, duration, first["frequency"]])
    return segments


def read_lines(path, stops, errors):
    """Returns the segment rows, in input order."""
    file = display_path(path)
    stop_ids = {name: i for i, (name, _, _) in enumerate(stops)}
    groups = []          # lists of rows, one per (line, direction), in file order
    ended_at = {}        # (line, direction) -> last line number of its group
    current = None
    before = len(errors.items)
    csv_rows = read_csv(path, LINES_INPUT_HEADER, errors)
    rows_dropped = len(errors.items) > before
    for number, fields in csv_rows:
        row = parse_line_row(number, fields, file, stop_ids, errors)
        key = (row["line"], row["direction"])
        if key != current:
            if key in ended_at:
                errors.add(file, number, "rows of line %s direction %s must be next to each other "
                           "(its earlier rows end on line %d)" % (key[0], key[1], ended_at[key]))
                current = None
                continue
            groups.append([])
            current = key
        groups[-1].append(row)
        ended_at[key] = number

    if rows_dropped:
        # A malformed row is missing from its group, so seq and hop checks
        # would report false errors. Fix the format errors first.
        return []
    segments = []
    for rows in groups:
        segments.extend(check_group(rows, file, stops, errors))
    if not errors and not (SEGMENTS_MIN <= len(segments) <= SEGMENTS_MAX):
        errors.add(file, None, "%d segments; the contract allows %d to %d"
                   % (len(segments), SEGMENTS_MIN, SEGMENTS_MAX))
    return segments


def render(header, rows):
    out = [",".join(header)]
    out.extend(",".join(str(v) for v in row) for row in rows)
    return "\n".join(out) + "\n"


def check_contract(stops_text, segments_text):
    """Independent check of the generated text against the contract.

    Returns a list of problems; empty means both files are valid.
    """
    errors = Errors()
    stops_rows = split_csv_text(stops_text, "stops.csv", STOPS_HEADER, errors)
    seg_rows = split_csv_text(segments_text, "segments.csv", SEGMENTS_HEADER, errors)

    if not (STOPS_MIN <= len(stops_rows) <= STOPS_MAX):
        errors.add("stops.csv", None, "%d stops is outside the limits" % len(stops_rows))
    for index, (number, (stop_id, name, lat, lon)) in enumerate(stops_rows):
        if parse_int(stop_id) != index:
            errors.add("stops.csv", number, "stop_id %r should be %d" % (stop_id, index))
        for problem in (name_problem(name), decimal_problem(lat, "lat", -90, 90),
                        decimal_problem(lon, "lon", -180, 180)):
            if problem:
                errors.add("stops.csv", number, problem)

    n_stops = len(stops_rows)
    if not (SEGMENTS_MIN <= len(seg_rows) <= SEGMENTS_MAX):
        errors.add("segments.csv", None, "%d segments is outside the limits" % len(seg_rows))
    seen = set()
    prev = None  # (key, to_stop_id, frequency) of the previous row
    for number, (line, direction, frm, to, dist, dur, freq) in seg_rows:
        problem = line_name_problem(line)
        if problem:
            errors.add("segments.csv", number, problem)
        if direction not in ("0", "1"):
            errors.add("segments.csv", number, "bad direction %r" % direction)
        values = [parse_int(v) for v in (frm, to, dist, dur, freq)]
        if None in values:
            errors.add("segments.csv", number, "an integer column is malformed")
            prev = None
            continue
        frm_i, to_i, dist_i, dur_i, freq_i = values
        if not (frm_i < n_stops and to_i < n_stops):
            errors.add("segments.csv", number, "stop id not in stops.csv")
        if frm_i == to_i:
            errors.add("segments.csv", number, "from_stop_id equals to_stop_id")
        if dist_i > DISTANCE_M_MAX:
            errors.add("segments.csv", number, "distance_m out of range")
        if not (DURATION_S_MIN <= dur_i <= DURATION_S_MAX):
            errors.add("segments.csv", number, "duration_s out of range")
        if not (FREQUENCY_MIN <= freq_i <= FREQUENCY_MAX):
            errors.add("segments.csv", number, "frequency_min out of range")
        key = (line, direction)
        if prev is not None and prev[0] == key:
            if prev[1] != frm_i:
                errors.add("segments.csv", number, "breaks chaining")
            if prev[2] != freq_i:
                errors.add("segments.csv", number, "frequency_min changes within a direction")
        else:
            if key in seen:
                errors.add("segments.csv", number, "rows of %s,%s are not contiguous" % key)
            seen.add(key)
        prev = (key, to_i, freq_i)
    return errors.items


def write_atomically(out_dir, files):
    """Writes {name: text} to temp files in out_dir, then moves them into place."""
    temps = []
    try:
        for name, text in files.items():
            fd, tmp = tempfile.mkstemp(prefix="." + name + ".", suffix=".tmp", dir=out_dir)
            temps.append((tmp, os.path.join(out_dir, name)))
            with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
        for tmp, final in temps:
            os.replace(tmp, final)
    finally:
        for tmp, _ in temps:
            if os.path.exists(tmp):
                os.remove(tmp)


def ex2_report(segments):
    """Prints Ex2's checks on each (line, direction)'s totals. Flags only."""
    totals = []  # [line, direction, distance_m, duration_s, frequency]
    for line, direction, _, _, dist, dur, freq in segments:
        if totals and totals[-1][0] == line and totals[-1][1] == direction:
            totals[-1][2] += dist
            totals[-1][3] += dur
        else:
            totals.append([line, direction, dist, dur, freq])

    print("Ex2 validation report (flags only, nothing is rejected)")
    print("%-8s %3s %10s %9s %5s  %s" % ("line", "dir", "distance", "duration", "freq", "result"))
    flagged = 0
    for line, direction, dist, dur, freq in totals:
        flags = []
        if dist > EX2_DISTANCE_M_MAX:
            flags.append("distance %d m is above %d m (1000 km)" % (dist, EX2_DISTANCE_M_MAX))
        if dur < EX2_DURATION_S_MIN:
            flags.append("duration %d s is below %d s (10 min)" % (dur, EX2_DURATION_S_MIN))
        if dur > EX2_DURATION_S_MAX:
            flags.append("duration %d s is above %d s (100 min)" % (dur, EX2_DURATION_S_MAX))
        if not (EX2_FREQUENCY_MIN <= freq <= EX2_FREQUENCY_MAX):
            flags.append("frequency %d min is outside 1 to 50" % freq)
        flagged += bool(flags)
        print("%-8s %3d %7.1f km %5.1f min %5d  %s"
              % (line, direction, dist / 1000.0, dur / 60.0, freq,
                 "OK" if not flags else "FLAG: " + "; ".join(flags)))
    print("%d of %d directions flagged" % (flagged, len(totals)))


def main(argv=None):
    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--input", default=os.path.join(repo, "data", "input"),
                        help="folder with stops_input.csv and lines_input.csv (default: data/input)")
    parser.add_argument("--output", default=os.path.join(repo, "data"),
                        help="folder for stops.csv and segments.csv (default: data)")
    args = parser.parse_args(argv)

    if not os.path.isdir(args.output):
        print("error: output folder %s does not exist" % display_path(args.output), file=sys.stderr)
        return 2

    errors = Errors()
    stops = read_stops(os.path.join(args.input, "stops_input.csv"), errors)
    segments = []
    if not errors:
        segments = read_lines(os.path.join(args.input, "lines_input.csv"), stops, errors)
    if errors:
        for item in errors.items:
            print(item, file=sys.stderr)
        print("%d error(s); nothing written" % len(errors.items), file=sys.stderr)
        return 1

    stops_text = render(STOPS_HEADER, ([i, n, la, lo] for i, (n, la, lo) in enumerate(stops)))
    segments_text = render(SEGMENTS_HEADER, segments)
    problems = check_contract(stops_text, segments_text)
    if problems:
        for item in problems:
            print("internal error: generated " + item, file=sys.stderr)
        print("nothing written", file=sys.stderr)
        return 2

    try:
        write_atomically(args.output, {"stops.csv": stops_text, "segments.csv": segments_text})
    except OSError as e:
        print("error: could not write output: %s" % e, file=sys.stderr)
        return 2

    print("wrote %s (%d stops) and %s (%d segments)"
          % (display_path(os.path.join(args.output, "stops.csv")), len(stops),
             display_path(os.path.join(args.output, "segments.csv")), len(segments)))
    print()
    ex2_report(segments)
    return 0


if __name__ == "__main__":
    sys.exit(main())
