"""Shared helpers for the visualizer's pytest files (tests/test_visualizer_*.py).

Paths, running the visualizer (also inside a pseudo-terminal, for the menu and
colours), and checkers for the memory diagrams it prints. Standard library
only; pytest itself is only needed to collect and run the tests.
"""
import os
import re
import select
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VISUALIZE = ROOT / "build" / "visualizer" / "visualize"
SORT_LINES = ROOT / "build" / "sort_lines"
DATA = ROOT / "tests" / "data" / "viz"
GOLDEN = ROOT / "tests" / "golden"
TEST_BINARIES = ROOT / "build" / "visualizer" / "tests"

SIZEOF_BUSLINE = 36  # checked by test_viz_addresses.c and printed by the visualizer
KEYS = ("distance", "duration", "frequency")

# Input files that are valid in Ex2's format; every other .txt in DATA is bad.
GOOD_FILES = ("crlf_ok", "equal", "mixed", "names5", "one", "quick6", "reversed",
              "sorted", "twenty")


def clean_env(**extra):
    """The environment without NO_COLOR, plus `extra`."""
    env = {k: v for k, v in os.environ.items() if k != "NO_COLOR"}
    env.update(extra)
    return env


def run(args, stdin_bytes=None, **env):
    """Runs the visualizer with a pipe for stdout/stderr. Returns CompletedProcess (text)."""
    proc = subprocess.run([str(VISUALIZE), *args], input=stdin_bytes,
                          capture_output=True, env=clean_env(**env), timeout=60)
    return subprocess.CompletedProcess(
        proc.args, proc.returncode,
        proc.stdout.decode("utf-8", "replace"), proc.stderr.decode("utf-8", "replace"))


def run_in_pty(args, typed="", **env):
    """Runs the visualizer with stdin/stdout/stderr on a pseudo-terminal, types
    `typed`, and returns (exit code, everything it printed, with \\r removed)."""
    master, slave = os.openpty()
    proc = subprocess.Popen([str(VISUALIZE), *args], stdin=slave, stdout=slave,
                            stderr=slave, env=clean_env(**env), close_fds=True)
    os.close(slave)
    if typed:
        os.write(master, typed.encode())
    chunks = []
    while True:
        ready, _, _ = select.select([master], [], [], 30)
        if not ready:
            proc.kill()
            break
        try:
            data = os.read(master, 65536)
        except OSError:  # Linux: EIO once the program has closed the terminal
            break
        if not data:
            break
        chunks.append(data)
    code = proc.wait(timeout=30)
    os.close(master)
    return code, b"".join(chunks).decode("utf-8", "replace").replace("\r", "")


def ex2_order(path, mode):
    """The real Ex2 program's output order: [(name, dist, dur, freq), ...]."""
    proc = subprocess.run([str(SORT_LINES), mode], stdin=open(path, "rb"),
                          capture_output=True, timeout=60)
    rows = []
    for line in proc.stdout.decode().splitlines():
        if line.startswith(("Enter", "Error")):
            continue
        name, d, du, f = line.split(",")
        rows.append((name, int(d), int(du), int(f)))
    return rows


ROW = re.compile(r"^  \[(\d+)\] (0x[0-9a-f]+) \(\+ *(\d+)\) +(\S+) +dist= *(-?\d+) "
                 r"dur= *(-?\d+) freq= *(-?\d+)(?:  (.{9}))?")


def final_order(text):
    """The rows of the visualizer's '=== Final array ===' diagram."""
    rows = []
    in_final = False
    for line in text.splitlines():
        if "=== Final array ===" in line:
            in_final = True
            continue
        if in_final:
            m = ROW.match(line)
            if not m:
                break
            rows.append((m[4], int(m[5]), int(m[6]), int(m[7])))
    return rows


def check_memory(text, key=None):
    """Checks every address, pointer and region label in a visualizer run.

    key=None for bubble sort, else the quick-sort key. Returns (problems, counts).
    - each diagram row: address == start + index * 36, offset == index * 36;
    - each pointer-table entry and each "0x... [i]": address == start + i * 36;
    - each "(one past the array)": address == start + n * 36;
    - bubble: "cur + 1 is 1 element = 36 bytes after cur" every step;
    - quick: every region label agrees with the slice and the pivot's key, and
      at each comparison with the exact pointers (start, boundary, cur, pivot, end).
    """
    lines = text.splitlines()
    n = int(re.search(r"^(\d+) BusLine cells, sizeof\(BusLine\) = (\d+)", text, re.M)[1])
    size = int(re.search(r"sizeof\(BusLine\) = (\d+) bytes", text)[1])
    problems = []
    counts = dict(rows=0, pointers=0, addr_index=0, one_past=0, regions=0, strides=0)
    if size != SIZEOF_BUSLINE:
        problems.append(f"sizeof(BusLine) printed as {size}")
    base = None
    for line in lines:
        m = ROW.match(line)
        if m:
            base = int(m[2], 16) - size * int(m[1])
            break
    if base is None:
        return ["no memory diagram found"], counts
    field = {"distance": 5, "duration": 6, "frequency": 7}.get(key)

    slice_ = pivot_val = None
    step_rows, ptr = None, {}
    for line in lines:
        if line.startswith("=== Call"):
            pivot_val = None
        m = re.match(r"^  Slice: \[(\d+)\]\.\.\[(\d+)\]", line)
        if m:
            slice_ = (int(m[1]), int(m[2]))
        m = re.match(r"^  pivot = end = .* \((?:distance|duration|frequency) (-?\d+)\)$", line)
        if m:
            pivot_val = int(m[1])

        m = ROW.match(line)
        if m:
            i, addr, off = int(m[1]), int(m[2], 16), int(m[3])
            counts["rows"] += 1
            if addr != base + size * i or off != size * i:
                problems.append("row address/offset: " + line.strip())
            region = (m[8] or "").strip()
            if key is not None:
                k = int(m[field])
                if step_rows is not None:
                    step_rows.append((i, k, region))
                if region and pivot_val is not None and slice_ is not None:
                    counts["regions"] += 1
                    inside = slice_[0] <= i <= slice_[1]
                    ok = {"(outside)": not inside, "unchecked": inside, "in slice": inside,
                          "< pivot": inside and k < pivot_val,
                          ">= pivot": inside and k >= pivot_val,
                          "pivot key": inside and k == pivot_val}.get(region, False)
                    if not ok:
                        problems.append(f"region '{region}' wrong for [{i}] key {k}, "
                                        f"slice {slice_}, pivot {pivot_val}")
            continue

        for a, i in re.findall(r"(0x[0-9a-f]+) \[(\d+)\]", line):
            counts["addr_index"] += 1
            if int(a, 16) != base + size * int(i):
                problems.append("address [i]: " + line.strip())
        for a in re.findall(r"(0x[0-9a-f]+) \(one past the array\)", line):
            counts["one_past"] += 1
            if int(a, 16) != base + size * n:
                problems.append("one past: " + line.strip())
        m = re.match(r"^    ([a-z0-9 +-]+?) += (0x[0-9a-f]+) -> \[(\d+)\]", line)
        if m:
            counts["pointers"] += 1
            ptr[m[1]] = int(m[3])
            if int(m[2], 16) != base + size * int(m[3]):
                problems.append("pointer: " + line.strip())
            continue
        if f"is 1 element = {SIZEOF_BUSLINE} bytes after cur" in line:
            counts["strides"] += 1
        if line.startswith("--- Step"):
            step_rows, ptr = [], {}
            continue
        if line.startswith("  Pointers:"):
            compare_rows, step_rows = step_rows, None
            continue
        m = re.match(r"^  get_value\(cur\) < get_value\(pivot\): (-?\d+) < (-?\d+)", line)
        if m and key is not None:
            s, e, b, c, p = (ptr[x] for x in ("start", "end", "boundary", "cur", "pivot"))
            for i, k, region in compare_rows:
                want = ("(outside)" if i < s or i > e else "pivot key" if i == p
                        else "< pivot" if i < b else ">= pivot" if i < c else "unchecked")
                if region != want:
                    problems.append(f"at a comparison, [{i}] is '{region}', expected '{want}'")
            if p != e:
                problems.append(f"pivot [{p}] is not end [{e}]")
            if int(m[1]) != dict((i, k) for i, k, _ in compare_rows)[c]:
                problems.append("cur's key is not the reported key: " + line.strip())
            if int(m[2]) != dict((i, k) for i, k, _ in compare_rows)[p]:
                problems.append("pivot's key is not the reported key: " + line.strip())
    return problems, counts
