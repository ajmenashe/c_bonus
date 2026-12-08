"""The router's best-route search in pure Python: the baseline for the C vs
Python benchmark (bench/bench.py). Plan: docs/plans/router-checks.md

Same rules and the same state space as router/dijkstra.c's dijkstra_route:
state 0 is "at the start, not on a vehicle", state e + 1 is "just arrived by
segment e". Staying on is riding segment e + 1 of the same (line, direction)
run; any other segment is a boarding: wait (frequency_min * 30), plus 300 s if
it isn't the first. Ties are broken by (cost, state), like the C heap.
Standard library only (heapq).

    r = PyRouter("data")
    cost, edges = r.best_route(0, 5)     # (None, None) if there's no route
"""

import csv
import heapq
from pathlib import Path

PENALTY_S = 300
COST_LIMIT = 2**31 - 1      # INT_MAX: a costlier route counts as unreachable, as in C


class PyRouter:
    def __init__(self, folder):
        folder = Path(folder)
        with open(folder / "stops.csv", newline="", encoding="utf-8") as f:
            self.n_stops = sum(1 for _ in csv.DictReader(f))
        self.frm, self.to, self.dur, self.wait, self.group = [], [], [], [], []
        group_of = {}
        with open(folder / "segments.csv", newline="", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                key = (row["line"], row["direction"])
                self.frm.append(int(row["from_stop_id"]))
                self.to.append(int(row["to_stop_id"]))
                self.dur.append(int(row["duration_s"]))
                self.wait.append(int(row["frequency_min"]) * 30)
                self.group.append(group_of.setdefault(key, len(group_of)))
        self.out = [[] for _ in range(self.n_stops)]
        for e, a in enumerate(self.frm):
            self.out[a].append(e)

    def best_route(self, src, dst):
        """(cost_s, [segment indices in ride order]) of the cheapest route, or (None, None)."""
        if src == dst:
            return 0, []
        n_states = len(self.frm) + 1
        dist = [-1] * n_states
        prev = [-1] * n_states
        dist[0] = 0
        heap = [(0, 0)]
        frm, to, dur, wait, group, out = self.frm, self.to, self.dur, self.wait, self.group, self.out
        while heap:
            cost, st = heapq.heappop(heap)
            if cost > dist[st]:
                continue                              # stale entry
            stop = src if st == 0 else to[st - 1]
            if st != 0 and stop == dst:
                edges = []
                while st != 0:
                    edges.append(st - 1)
                    st = prev[st]
                return cost, edges[::-1]
            for e in out[stop]:
                step = dur[e]
                if st == 0:
                    step += wait[e]
                elif not (e == st and group[e] == group[st - 1]):    # e == (st - 1) + 1
                    step += wait[e] + PENALTY_S
                if step > COST_LIMIT - cost:
                    continue
                c = cost + step
                ns = e + 1
                if dist[ns] < 0 or c < dist[ns]:
                    dist[ns] = c
                    prev[ns] = st
                    heapq.heappush(heap, (c, ns))
        return None, None
