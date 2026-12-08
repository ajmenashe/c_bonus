"""Independent models of the router's cost rules, and checks on its answers.

Two models, written from the rules in router/dijkstra.h and README "Cost model",
not from the C code:

- `NxModel`: a networkx graph with "on foot at stop s" and "on the vehicle after
  segment e" nodes. Boarding segment e costs wait + duration (+300 s for every
  boarding after the first), staying on (segment e to e + 1 of the same run)
  costs the duration, getting off is free. The C code instead relaxes every
  departure from each arrival state; the two must agree on every cost.
- `brute_force_costs`: enumerates rides (board at one segment of a run, get off
  at a later one) depth-first. Only for tiny networks; used to check NxModel.

`check_routes` checks one router answer against the network's own rows.
Plan: docs/plans/router-checks.md
"""

import math

import networkx as nx

PENALTY_S = 300          # DIJKSTRA_DEFAULT_TRANSFER_PENALTY, the router's fixed penalty
MAX_EXTRA_COST_S = 1800  # DIJKSTRA_MAX_EXTRA_COST
MAX_ROUTES = 8

SRC = "src"


def _next_in_run(net):
    """index -> index of the next segment of the same (line, direction) run, or None."""
    nxt = {}
    for _, _, start, end in net.groups():
        for i in range(start, end - 1):
            nxt[i] = i + 1
    return nxt


class NxModel:
    """Best costs from one origin to every stop, optionally with the first
    boarding forced onto one line (either direction)."""

    def __init__(self, net):
        self.net = net
        g = nx.DiGraph()
        nxt = _next_in_run(net)
        for e, s in enumerate(net.segments):
            g.add_edge(("foot", s.from_id), ("ride", e), weight=s.wait_s + PENALTY_S + s.duration_s)
            g.add_edge(("ride", e), ("foot", s.to_id), weight=0)
            if e in nxt:
                g.add_edge(("ride", e), ("ride", nxt[e]), weight=net.segments[nxt[e]].duration_s)
        self.graph = g

    def costs(self, origin, first_line=None):
        """{stop: best cost_s} for every stop reachable from origin (origin itself: 0)."""
        g = self.graph
        firsts = [(e, s) for e, s in enumerate(self.net.segments)
                  if s.from_id == origin and (first_line is None or s.line == first_line)]
        for e, s in firsts:
            g.add_edge(SRC, ("ride", e), weight=s.wait_s + s.duration_s)   # first boarding: no penalty
        try:
            dist = nx.single_source_dijkstra_path_length(g, SRC) if firsts else {}
        finally:
            if SRC in g:
                g.remove_node(SRC)
        out = {} if first_line is not None else {origin: 0}
        for node, d in dist.items():
            if node != SRC and node[0] == "foot":
                out[node[1]] = min(d, out.get(node[1], math.inf))
        return out


def brute_force_costs(net, origin):
    """{stop: best cost_s}, by trying every sequence of rides. Tiny networks only."""
    rides_from = {}
    for _, _, start, end in net.groups():
        for i in range(start, end):
            ride = 0
            for j in range(i, end):
                ride += net.segments[j].duration_s
                s = net.segments[i]
                rides_from.setdefault(s.from_id, []).append(
                    (i, net.segments[j].to_id, s.wait_s + ride))
    best = {origin: 0}
    best_on_foot = {}                     # after >= 1 boarding: later costs don't depend on the path

    def dfs(stop, cost, boarded, used):
        if boarded:
            if cost >= best_on_foot.get(stop, math.inf):
                return
            best_on_foot[stop] = cost
        for board, to, ride_cost in rides_from.get(stop, ()):
            if board in used:
                continue
            c = cost + ride_cost + (PENALTY_S if boarded else 0)
            if c < best.get(to, math.inf):
                best[to] = c
            used.add(board)
            dfs(to, c, True, used)
            used.discard(board)

    dfs(origin, 0, False, set())
    return best


# --- checks on the router's answers ------------------------------------------------

def leg_ids(leg):
    return [s.id for s in leg.stops]


def route_stop_ids(route):
    """Every stop the route passes, a transfer stop counted once."""
    ids = []
    for leg in route.legs:
        ids.extend(leg_ids(leg) if not ids else leg_ids(leg)[1:])
    return ids


def route_key(route):
    return tuple((leg.line, leg.direction, tuple(leg_ids(leg))) for leg in route.legs)


def _leg_matches(net, leg):
    """True if the leg is a contiguous run of its (line, direction)'s rows whose
    durations add up to ride_s and whose frequency gives wait_s."""
    ids = leg_ids(leg)
    for line, direction, start, end in net.groups():
        if (line, direction) != (leg.line, leg.direction):
            continue
        rows = net.segments[start:end]
        hops = len(ids) - 1
        for i in range(len(rows) - hops + 1):
            run = rows[i:i + hops]
            if [run[0].from_id] + [r.to_id for r in run] == ids \
                    and sum(r.duration_s for r in run) == leg.ride_s \
                    and run[0].wait_s == leg.wait_s:
                return True
    return False


def check_routes(net, src, dst, routes, where=""):
    """Asserts everything that must hold for one router answer, whatever the network."""
    at = f"{net.describe()} {src}->{dst}{where}"
    assert len(routes) <= MAX_ROUTES, at
    if src == dst:
        assert len(routes) == 1 and routes[0].legs == () and routes[0].cost_s == 0, at
        return
    keys = set()
    for i, r in enumerate(routes):
        assert r.legs, f"{at}: route {i} has no legs"
        assert r.legs[0].board_id == src and r.legs[-1].alight_id == dst, f"{at}: route {i} ends"
        for a, b in zip(r.legs, r.legs[1:]):
            assert a.alight_id == b.board_id, f"{at}: route {i} legs don't connect"
        for leg in r.legs:
            assert len(leg.stops) >= 2, f"{at}: route {i} leg {leg.line}"
            assert leg.stops[0].id == leg.board_id and leg.stops[-1].id == leg.alight_id, at
            assert _leg_matches(net, leg), f"{at}: route {i} leg {leg.line} is not a run of its rows"
        assert r.travel_s == sum(leg.wait_s + leg.ride_s for leg in r.legs), f"{at}: route {i} travel"
        assert r.transfers == len(r.legs) - 1, f"{at}: route {i} transfers"
        assert r.cost_s == r.travel_s + PENALTY_S * r.transfers, f"{at}: route {i} cost"
        key = route_key(r)
        assert key not in keys, f"{at}: route {i} is a duplicate"
        keys.add(key)
        if i > 0:
            assert r.cost_s >= routes[i - 1].cost_s, f"{at}: costs decrease at route {i}"
            assert r.cost_s <= routes[0].cost_s + MAX_EXTRA_COST_S, f"{at}: route {i} too expensive"
            ids = route_stop_ids(r)
            assert len(ids) == len(set(ids)), f"{at}: alternative {i} visits a stop twice"


def check_against_model(net, model, src, dst, routes, costs, where=""):
    """The best cost equals the model's; each alternative's cost equals the model's
    best with the first boarding forced onto that alternative's first line."""
    at = f"{net.describe()} {src}->{dst}{where}"
    expected = costs.get(dst)
    if expected is None:
        assert routes == [], f"{at}: router found a route, the model none"
        return
    assert routes, f"{at}: router found no route, the model one costing {expected}"
    assert routes[0].cost_s == expected, f"{at}: best cost {routes[0].cost_s}, model {expected}"
    for i, r in enumerate(routes[1:], 1):
        forced = model.costs(src, first_line=r.legs[0].line).get(dst)
        assert r.cost_s == forced, \
            f"{at}: alternative {i} (first line {r.legs[0].line}) costs {r.cost_s}, model {forced}"
