"""C vs Python benchmark for the router. Plan: docs/plans/router-checks.md

    make bench          # full run, writes bench/results.md
    make bench-smoke    # real network only, one rep: checks the benchmark still runs

For each network, the same queries are timed three ways:
  C core          dijkstra_route() called directly from C (bench/bench_c.c, -O2)
  C via ctypes    planner/router.py Router.route(): the full query (best route
                  plus up to 31 alternative searches) through librouter.so
  pure Python     bench/py_router.py, the same best-route search with heapq
Before any timing, Python's best cost must equal C's on every query, or the
benchmark stops. Times are the median of several reps, after a warm-up.
"""

import argparse
import datetime
import os
import platform
import random
import statistics
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "planner"))
sys.path.insert(0, str(ROOT / "tests"))
sys.path.insert(0, str(ROOT / "bench"))

from netgen import generate_large  # noqa: E402
from py_router import PyRouter  # noqa: E402
from router import Router  # noqa: E402

BUILD = ROOT / "build" / "bench"
BENCH_C = BUILD / "bench_c"

# (name, segments for a generated grid or None for data/, queries, C reps, Python reps)
FULL = [
    ("real data", None, None, 7, 5),
    ("grid 1k", 1_000, 1000, 7, 5),
    ("grid 10k", 10_000, 300, 7, 3),
    ("grid 100k", 100_000, 40, 5, 1),
]
SMOKE = [("real data", None, None, 1, 1)]


def network_folder(name, n_segments):
    if n_segments is None:
        return ROOT / "data"
    folder = BUILD / name.replace(" ", "-")
    if not (folder / "segments.csv").exists():
        generate_large(1, n_segments).write(folder)
    return folder


def queries_for(folder, n_queries):
    n_stops = sum(1 for _ in open(folder / "stops.csv", encoding="utf-8")) - 1
    if n_queries is None:            # every ordered pair of different stops
        return [(a, b) for a in range(n_stops) for b in range(n_stops) if a != b]
    rng = random.Random(f"queries-{folder.name}")
    pairs = []
    while len(pairs) < n_queries:
        a, b = rng.randrange(n_stops), rng.randrange(n_stops)
        if a != b:
            pairs.append((a, b))
    return pairs


def run_c(folder, qfile, mode):
    out = subprocess.run([str(BENCH_C), str(folder / "stops.csv"), str(folder / "segments.csv"),
                          str(qfile), str(mode)], check=True, capture_output=True, text=True)
    return out.stdout.split()


def median_per_query(times, n):
    return statistics.median(times) / n


def time_python(fn, pairs, reps):
    fn(*pairs[0])                                   # warm-up
    times = []
    for _ in range(reps):
        t0 = time.perf_counter()
        for a, b in pairs:
            fn(a, b)
        times.append(time.perf_counter() - t0)
    return median_per_query(times, len(pairs))


def bench_one(name, n_segments, n_queries, c_reps, py_reps):
    folder = network_folder(name, n_segments)
    pairs = queries_for(folder, n_queries)
    qfile = BUILD / f"{folder.name}.queries"
    qfile.write_text("".join(f"{a} {b}\n" for a, b in pairs))

    # Correctness gate: same best cost on every query.
    c_costs = [int(c) for c in run_c(folder, qfile, "costs")]
    py = PyRouter(folder)
    py_costs = [py.best_route(a, b)[0] for a, b in pairs]
    py_costs = [-1 if c is None else c for c in py_costs]
    if py_costs != c_costs:
        bad = next(i for i, (p, c) in enumerate(zip(py_costs, c_costs)) if p != c)
        sys.exit(f"{name}: Python and C disagree on query {pairs[bad]}: {py_costs[bad]} vs {c_costs[bad]}")

    c_core = median_per_query([float(t) for t in run_c(folder, qfile, c_reps)], len(pairs))
    py_time = time_python(lambda a, b: py.best_route(a, b), pairs, py_reps)
    with Router(folder) as router:
        def full_query(a, b):
            try:
                router.route(a, b, max_routes=8)
            except RuntimeError:                    # e.g. a best route over 16 legs
                pass
        ctypes_time = time_python(full_query, pairs, py_reps)

    segments = sum(1 for _ in open(folder / "segments.csv", encoding="utf-8")) - 1
    return {
        "name": name, "stops": py.n_stops, "segments": segments, "queries": len(pairs),
        "routes": sum(c >= 0 for c in c_costs),
        "c_core": c_core, "ctypes": ctypes_time, "python": py_time,
    }


def fmt_time(seconds):
    if seconds < 1e-3:
        return f"{seconds * 1e6:.1f} µs"
    if seconds < 1:
        return f"{seconds * 1e3:.2f} ms"
    return f"{seconds:.2f} s"


def machine():
    cpu = platform.processor() or platform.machine()
    try:
        for line in open("/proc/cpuinfo", encoding="utf-8"):
            if line.startswith("model name"):
                cpu = line.split(":", 1)[1].strip()
                break
    except OSError:
        pass
    gcc = subprocess.run(["gcc", "--version"], capture_output=True, text=True).stdout.splitlines()[0]
    return (f"{cpu}, {os.cpu_count()} CPUs; {gcc}; Python {platform.python_version()}; "
            f"{platform.system()} {platform.release()}")


def table(rows):
    lines = ["| Network | Stops | Segments | Queries | C core | C via ctypes (full query) "
             "| Pure Python | Python ÷ C core |",
             "|---|---:|---:|---:|---:|---:|---:|---:|"]
    for r in rows:
        lines.append(f"| {r['name']} | {r['stops']:,} | {r['segments']:,} | {r['queries']:,} "
                     f"| {fmt_time(r['c_core'])} | {fmt_time(r['ctypes'])} | {fmt_time(r['python'])} "
                     f"| **{r['python'] / r['c_core']:.0f}×** |")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--smoke", action="store_true", help="real network only, one rep")
    parser.add_argument("--out", type=Path, help="write the results as Markdown here")
    args = parser.parse_args()
    BUILD.mkdir(parents=True, exist_ok=True)
    rows = []
    for spec in (SMOKE if args.smoke else FULL):
        print(f"{spec[0]} ...", flush=True)
        rows.append(bench_one(*spec))
    text = (f"Times are per query (median of the reps).\n\n{table(rows)}\n\n"
            f"Machine: {machine()}.\n")
    print(text)
    if args.out:
        args.out.write_text(
            "# Benchmark results: C vs Python\n\n"
            f"Generated by `make bench` (bench/bench.py) on {datetime.date.today().isoformat()}.\n\n"
            "- **C core**: `dijkstra_route()` (best route only), `bench/bench_c.c` built with `-O2`.\n"
            "- **C via ctypes**: `Router.route()` from `planner/router.py`: the full query (best route "
            "plus up to 31 alternative searches and Ex2 ranking) through `librouter.so`, which "
            "`make router-lib` builds with the repo's flags (no `-O`).\n"
            "- **Pure Python**: `bench/py_router.py`, the same best-route search with `heapq`.\n"
            "- Before timing, Python's best cost matched C's on every query.\n"
            "- Generated grids come from `tests/netgen.py` `generate_large(1, n)`: stops on a square "
            "grid, lines of up to 26 stops that wander between neighbouring stops, both directions.\n\n"
            + text)
        print(f"wrote {args.out.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
