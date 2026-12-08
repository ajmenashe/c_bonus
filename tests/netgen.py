"""Seeded random transit networks that follow CONTRACT.md, for the router checks.

Used by tests/test_router_vs_networkx.py, tests/test_router_properties.py and
bench/. Standard library only. Plan: docs/plans/router-checks.md

    net = generate(seed)            # same seed, same network
    net.write(folder)               # folder/stops.csv, folder/segments.csv
    with Router(folder) as r: ...

A network is a list of stops and a list of segments in file order. Rows of one
(line, direction) are contiguous and chained, durations are 1 to 7,200 s and
frequencies 1 to 1,440 min, as the loader requires.
"""

import random
from dataclasses import dataclass, field, replace
from pathlib import Path

STOPS_HEADER = "stop_id,name,lat,lon"
SEGMENTS_HEADER = "line,direction,from_stop_id,to_stop_id,distance_m,duration_s,frequency_min"

SHAPES = ("random", "loops", "hub", "parallel", "islands", "long", "extreme")


@dataclass(frozen=True)
class Segment:
    line: str
    direction: int
    from_id: int
    to_id: int
    distance_m: int
    duration_s: int
    frequency_min: int

    @property
    def wait_s(self):
        return self.frequency_min * 30


@dataclass
class Network:
    n_stops: int
    segments: list                 # Segment, in file order
    seed: object = None
    shape: str = ""
    names: list = field(default_factory=list)
    coords: list = field(default_factory=list)

    def __post_init__(self):
        if not self.names:
            self.names = [f"S{i}" for i in range(self.n_stops)]
        if not self.coords:
            rng = random.Random(f"coords-{self.seed}")
            self.coords = [(round(31.7 + rng.random() / 10, 6), round(35.1 + rng.random() / 10, 6))
                           for _ in range(self.n_stops)]

    def describe(self):
        return f"seed={self.seed!r} shape={self.shape} stops={self.n_stops} segments={len(self.segments)}"

    def write(self, folder):
        folder = Path(folder)
        folder.mkdir(parents=True, exist_ok=True)
        stops = [STOPS_HEADER] + [f"{i},{self.names[i]},{lat},{lon}"
                                  for i, (lat, lon) in enumerate(self.coords)]
        segs = [SEGMENTS_HEADER] + [
            f"{s.line},{s.direction},{s.from_id},{s.to_id},{s.distance_m},{s.duration_s},{s.frequency_min}"
            for s in self.segments]
        (folder / "stops.csv").write_text("\n".join(stops) + "\n", encoding="ascii")
        (folder / "segments.csv").write_text("\n".join(segs) + "\n", encoding="ascii")
        return folder

    def groups(self):
        """[(line, direction, first index, last index + 1)] in file order."""
        out = []
        for i, s in enumerate(self.segments):
            if out and out[-1][0] == s.line and out[-1][1] == s.direction:
                out[-1][3] = i + 1
            else:
                out.append([s.line, s.direction, i, i + 1])
        return [tuple(g) for g in out]

    def lines(self):
        return sorted({s.line for s in self.segments})


def read_network(folder):
    """A Network from folder/stops.csv and folder/segments.csv (e.g. data/)."""
    folder = Path(folder)
    stop_rows = (folder / "stops.csv").read_text(encoding="utf-8").splitlines()[1:]
    names, coords = [], []
    for row in stop_rows:
        _, name, lat, lon = row.split(",")
        names.append(name)
        coords.append((float(lat), float(lon)))
    segments = []
    for row in (folder / "segments.csv").read_text(encoding="utf-8").splitlines()[1:]:
        line, d, a, b, dist, dur, freq = row.split(",")
        segments.append(Segment(line, int(d), int(a), int(b), int(dist), int(dur), int(freq)))
    return Network(len(names), segments, seed=str(folder), shape="file", names=names, coords=coords)


# --- generation ---------------------------------------------------------------

def _line_name(rng, used):
    alphabet = "abcdefghijklmnopqrstuvwxyz0123456789"
    while True:
        name = "".join(rng.choice(alphabet) for _ in range(rng.choice((1, 2, 3, 20))))
        if name not in used:
            used.add(name)
            return name


def _walk(rng, n_stops, length, allow_revisit, pool=None):
    """A stop sequence of `length` stops, never the same stop twice in a row."""
    pool = list(range(n_stops)) if pool is None else pool
    seq = [rng.choice(pool)]
    while len(seq) < length:
        if allow_revisit and len(seq) >= 2 and rng.random() < 0.3:
            options = [s for s in seq if s != seq[-1]]          # come back to an earlier stop
        else:
            options = [s for s in pool if s != seq[-1] and s not in seq]
        if not options:
            options = [s for s in pool if s != seq[-1]]
        if not options:
            break
        seq.append(rng.choice(options))
    return seq


def _duration(rng, extreme):
    if extreme and rng.random() < 0.3:
        return rng.choice((1, 7199, 7200))
    return rng.randint(30, 600)


def _frequency(rng, extreme):
    if extreme and rng.random() < 0.3:
        return rng.choice((1, 1439, 1440))
    return rng.choice((5, 7, 10, 12, 15, 20, 30, 60))


def _rows(rng, name, direction, seq, freq, extreme):
    return [Segment(name, direction, a, b, rng.randint(0, 3000), _duration(rng, extreme), freq)
            for a, b in zip(seq, seq[1:])]


def generate(seed, shape=None, n_stops=None, max_line_len=10):
    """A random contract-valid network. shape: one of SHAPES, or chosen from the seed."""
    rng = random.Random(seed)
    shape = shape or rng.choice(SHAPES)
    if n_stops is None:
        n_stops = rng.randint(2, 12) if shape != "long" else rng.randint(20, 60)
    extreme = shape == "extreme"
    used = set()
    lines = []                           # [(name, [segments of dir 0], [segments of dir 1])]

    if shape == "islands":
        cut = rng.randint(1, n_stops - 1)
        pools = [list(range(cut)), list(range(cut, n_stops))]
    else:
        pools = [list(range(n_stops))]

    n_lines = rng.randint(1, 6) if shape != "long" else rng.randint(1, 3)
    hub = rng.randrange(n_stops)
    for k in range(n_lines):
        pool = pools[k % len(pools)]
        if len(pool) < 2:
            pool = pools[0] if len(pools[0]) >= 2 else list(range(n_stops))
        name = _line_name(rng, used)
        length = rng.randint(2, max(2, min(max_line_len, len(pool) + (2 if shape == "loops" else 0))))
        if shape == "long":
            length = rng.randint(min(10, len(pool)), min(63, len(pool)))
        seq = _walk(rng, n_stops, length, allow_revisit=shape in ("loops", "extreme"), pool=pool)
        if shape == "hub" and hub not in seq and hub in pool:
            seq.insert(rng.randrange(len(seq) + 1), hub)
            seq = [s for i, s in enumerate(seq) if i == 0 or s != seq[i - 1]]
        if len(seq) < 2:
            continue
        freq = _frequency(rng, extreme)
        dir0 = _rows(rng, name, 0, seq, freq, extreme)
        dir1 = []
        if rng.random() < 0.6:
            back = list(reversed(seq)) if rng.random() < 0.8 else _walk(rng, n_stops, len(seq), False, pool)
            dir1 = _rows(rng, name, 1, back, _frequency(rng, extreme), extreme) if len(back) >= 2 else []
        lines.append((name, dir0, dir1))
        if shape == "parallel" and rng.random() < 0.7:
            twin = _line_name(rng, used)        # same stops, different name, speed and frequency
            lines.append((twin, [replace(s, line=twin, duration_s=max(1, s.duration_s + rng.randint(-20, 20)))
                                 for s in dir0], []))

    if not lines:                         # at least one segment
        lines.append((_line_name(rng, used), _rows(rng, "x", 0, [0, 1], 10, False), []))
        lines[-1] = (lines[-1][0], [replace(s, line=lines[-1][0]) for s in lines[-1][1]], [])

    # Contiguous groups, in a shuffled group order.
    groups = [g for _, d0, d1 in lines for g in (d0, d1) if g]
    rng.shuffle(groups)
    segments = [s for g in groups for s in g]
    return Network(n_stops, segments, seed=seed, shape=shape)


def generate_large(seed, n_segments, stops_per_line=26):
    """A big city-like network for the benchmark: stops on a square grid, each
    line a random walk between neighbouring grid stops, run both ways, so lines
    cross and transfers happen. About n_segments segments, at most 10,000 stops."""
    rng = random.Random(f"large-{seed}")
    n_stops = min(10000, max(4, n_segments // 10))
    side = max(2, int(n_stops ** 0.5))
    n_stops = side * side
    segments = []
    k = 0
    while len(segments) + 2 * (stops_per_line - 1) <= max(n_segments, 2 * (stops_per_line - 1)):
        name = f"l{k}"
        k += 1
        r, c = rng.randrange(side), rng.randrange(side)
        seq = [r * side + c]
        while len(seq) < stops_per_line:
            dr, dc = rng.choice(((0, 1), (0, -1), (1, 0), (-1, 0)))
            nr, nc = r + dr, c + dc
            if 0 <= nr < side and 0 <= nc < side and nr * side + nc not in seq:
                r, c = nr, nc
                seq.append(r * side + c)
            elif all(not (0 <= r + a < side and 0 <= c + b < side) or (r + a) * side + c + b in seq
                     for a, b in ((0, 1), (0, -1), (1, 0), (-1, 0))):
                break                                # boxed in: end the line here
        if len(seq) < 2:
            continue
        freq = rng.choice((5, 7, 10, 12, 15, 20, 30))
        segments += _rows(rng, name, 0, seq, freq, False)
        segments += _rows(rng, name, 1, list(reversed(seq)), freq, False)
    return Network(n_stops, segments, seed=f"large-{seed}", shape=f"grid {side}x{side}")


# --- transformations (for the metamorphic properties) ----------------------------

def slow_down(net, index, extra_s):
    """Segment `index` takes extra_s longer (capped at 7,200 s)."""
    segs = list(net.segments)
    s = segs[index]
    segs[index] = replace(s, duration_s=min(7200, s.duration_s + extra_s))
    return Network(net.n_stops, segs, seed=net.seed, shape=net.shape, names=net.names, coords=net.coords)


def add_line(net, rng):
    """The same network plus one new line (one direction), appended at the end."""
    name = _line_name(rng, set(net.lines()))
    seq = _walk(rng, net.n_stops, rng.randint(2, min(6, net.n_stops)), False)
    segs = list(net.segments) + _rows(rng, name, 0, seq, _frequency(rng, False), False)
    return Network(net.n_stops, segs, seed=net.seed, shape=net.shape, names=net.names, coords=net.coords)


def permute_stops(net, perm):
    """Stop i becomes stop perm[i]: stops.csv is reordered, ids in segments rewritten."""
    names = [None] * net.n_stops
    coords = [None] * net.n_stops
    for old, new in enumerate(perm):
        names[new] = net.names[old]
        coords[new] = net.coords[old]
    segs = [replace(s, from_id=perm[s.from_id], to_id=perm[s.to_id]) for s in net.segments]
    return Network(net.n_stops, segs, seed=net.seed, shape=net.shape, names=names, coords=coords)
