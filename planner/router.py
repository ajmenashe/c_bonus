"""Python wrapper for the C router (build/router/librouter.so, `make router-lib`).

All routing runs in C (router/router_api.h). This module only converts the
fixed-size C result structs to Python objects and adds stop names.
Contract: CONTRACT.md, "Part C: router C API" and "query result format".
Plan: docs/plans/router-api.md

    with Router("data") as r:
        for route in r.route(0, 5):        # best first; [] if no route
            print(route.travel_min, route.transfers, route.legs)

Linux only (on Windows, run under WSL): the library is a Linux .so.
"""

import csv
import ctypes
import os
from dataclasses import dataclass
from pathlib import Path
from typing import NamedTuple

__all__ = ["Router", "Stop", "Leg", "Route", "MAX_ROUTES"]

# Relative to this file's folder, never the current directory.
_LIB_PATH = Path(__file__).resolve().parent.parent / "build" / "router" / "librouter.so"

# --- Mirror of router/router_api.h --------------------------------------------
# Same field order and types as the C structs, and the same constants. Loading
# the library checks every offset and size against C's router_layout() and
# every constant against router_constant(), and refuses to run on any mismatch.

MAX_ROUTES = 8           # ROUTER_MAX_ROUTES
MAX_LEGS = 16            # ROUTER_MAX_LEGS
MAX_LEG_STOPS = 64       # ROUTER_MAX_LEG_STOPS
LINE_LEN = 21            # ROUTER_LINE_LEN
ERR_MSG_LEN = 256        # ROUTER_ERR_MSG_LEN

# RouterStatus
OK = 0
NO_ROUTE = 1
ERR_NULL = 2
ERR_BAD_STOP = 3
ERR_BAD_ARG = 4
ERR_NOMEM = 5
ERR_LOAD = 6
ERR_TOO_MANY_LEGS = 7
ERR_TOO_MANY_STOPS = 8


def _constants():
    """C name -> this module's value, read at call time (so a test can patch one)."""
    g = globals()
    names = ("MAX_ROUTES", "MAX_LEGS", "MAX_LEG_STOPS", "LINE_LEN", "ERR_MSG_LEN",
             "OK", "NO_ROUTE", "ERR_NULL", "ERR_BAD_STOP", "ERR_BAD_ARG",
             "ERR_NOMEM", "ERR_LOAD", "ERR_TOO_MANY_LEGS", "ERR_TOO_MANY_STOPS")
    return {f"ROUTER_{name}": g[name] for name in names}


class _RouterLeg(ctypes.Structure):
    _fields_ = [
        ("direction", ctypes.c_int),
        ("board_stop", ctypes.c_int),
        ("alight_stop", ctypes.c_int),
        ("wait_s", ctypes.c_int),
        ("ride_s", ctypes.c_int),
        ("line", ctypes.c_char * LINE_LEN),
        ("num_stops", ctypes.c_int),
        ("stops", ctypes.c_int * MAX_LEG_STOPS),
    ]


class _RouterRoute(ctypes.Structure):
    _fields_ = [
        ("travel_s", ctypes.c_int),
        ("cost_s", ctypes.c_int),
        ("transfers", ctypes.c_int),
        ("num_legs", ctypes.c_int),
        ("legs", _RouterLeg * MAX_LEGS),
    ]


# --- Public result types ------------------------------------------------------


class Stop(NamedTuple):
    id: int
    name: str
    lat: float
    lon: float


@dataclass(frozen=True)
class Leg:
    """One continuous ride. stops: tuple of Stop, every stop passed in ride
    order, stops[0] the board stop and stops[-1] the alight stop."""
    line: str
    direction: int
    board_id: int
    board_name: str
    alight_id: int
    alight_name: str
    wait_s: int
    ride_s: int
    stops: tuple

    @property
    def wait_min(self):
        return self.wait_s / 60

    @property
    def ride_min(self):
        return self.ride_s / 60


@dataclass(frozen=True)
class Route:
    travel_s: int
    cost_s: int
    transfers: int
    legs: tuple

    @property
    def travel_min(self):
        return self.travel_s / 60


# --- Library loading ----------------------------------------------------------

_lib = None


def _load_lib():
    global _lib
    if _lib is not None:
        return _lib
    try:
        lib = ctypes.CDLL(str(_LIB_PATH))
    except OSError as err:
        raise RuntimeError(
            f"cannot load {_LIB_PATH}: {err}. Run `make router-lib` from the repo root first."
        ) from err

    P_HANDLE = ctypes.c_void_p
    # int router_open (const char *, const char *, RouterHandle **, char *err_msg);
    lib.router_open.argtypes = [ctypes.c_char_p, ctypes.c_char_p,
                                ctypes.POINTER(P_HANDLE), ctypes.c_char_p]
    lib.router_open.restype = ctypes.c_int
    # int router_query (const RouterHandle *, int, int, int, RouterRoute *, int *);
    lib.router_query.argtypes = [P_HANDLE, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                                 ctypes.POINTER(_RouterRoute), ctypes.POINTER(ctypes.c_int)]
    lib.router_query.restype = ctypes.c_int
    # void router_close (RouterHandle *);
    lib.router_close.argtypes = [P_HANDLE]
    lib.router_close.restype = None
    # int router_num_stops (const RouterHandle *, int *);
    lib.router_num_stops.argtypes = [P_HANDLE, ctypes.POINTER(ctypes.c_int)]
    lib.router_num_stops.restype = ctypes.c_int
    # size_t router_layout (const char *);
    lib.router_layout.argtypes = [ctypes.c_char_p]
    lib.router_layout.restype = ctypes.c_size_t
    # int router_constant (const char *, int *);
    lib.router_constant.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_int)]
    lib.router_constant.restype = ctypes.c_int
    # const char *router_status_str (int);
    lib.router_status_str.argtypes = [ctypes.c_int]
    lib.router_status_str.restype = ctypes.c_char_p

    _check_layout(lib)
    _check_constants(lib)
    _lib = lib
    return lib


def _check_layout(lib):
    """Every ctypes size and field offset must equal C's, by name."""
    for cls, c_name in ((_RouterLeg, "RouterLeg"), (_RouterRoute, "RouterRoute")):
        expected = {c_name: ctypes.sizeof(cls)}
        for field, _ in cls._fields_:
            expected[f"{c_name}.{field}"] = getattr(cls, field).offset
        for name, py_value in expected.items():
            c_value = lib.router_layout(name.encode("ascii"))
            if c_value != py_value:
                raise RuntimeError(
                    f"{_LIB_PATH.name} layout mismatch for {name}: C {c_value}, "
                    f"ctypes {py_value}. router.py is out of date with router_api.h."
                )


def _check_constants(lib):
    """Every limit and status code must equal C's, by name."""
    for name, py_value in _constants().items():
        c_value = ctypes.c_int()
        status = lib.router_constant(name.encode("ascii"), ctypes.byref(c_value))
        if status != 0:   # ROUTER_OK, not the Python OK: that is what's being checked
            raise RuntimeError(
                f"{_LIB_PATH.name} has no constant {name} (router_constant returned "
                f"{status}). router.py is out of date with router_api.h."
            )
        if c_value.value != py_value:
            raise RuntimeError(
                f"{_LIB_PATH.name} constant mismatch for {name}: C {c_value.value}, "
                f"Python {py_value}. router.py is out of date with router_api.h."
            )


def _status_name(lib, status):
    return lib.router_status_str(status).decode("ascii")


# --- Router -------------------------------------------------------------------


class Router:
    """Opens the C router on data_dir/stops.csv and data_dir/segments.csv."""

    def __init__(self, data_dir):
        self._handle = None
        lib = _load_lib()
        data_dir = Path(data_dir)
        stops_path = data_dir / "stops.csv"
        segments_path = data_dir / "segments.csv"

        handle = ctypes.c_void_p()
        msg = ctypes.create_string_buffer(ERR_MSG_LEN)
        status = lib.router_open(os.fsencode(stops_path), os.fsencode(segments_path),
                                 ctypes.byref(handle), msg)
        if status != OK:
            detail = msg.value.decode("utf-8", "replace")
            raise RuntimeError(f"router_open: {_status_name(lib, status)}: {detail}")
        self._lib = lib
        self._handle = handle

        # From here on the C handle is open: free it before any exception leaves
        # __init__, instead of waiting for __del__.
        try:
            # C has already validated the file, so a plain csv read is safe
            # here unless the file changed in between (then this may raise).
            with open(stops_path, newline="", encoding="utf-8") as f:
                rows = list(csv.DictReader(f))
            self._stops = [Stop(int(r["stop_id"]), r["name"], float(r["lat"]), float(r["lon"]))
                           for r in rows]
            n = ctypes.c_int()
            status = lib.router_num_stops(self._handle, ctypes.byref(n))
            if status != OK:
                raise RuntimeError(f"router_num_stops: {_status_name(lib, status)}")
            if n.value != len(self._stops):
                raise RuntimeError(
                    f"{stops_path} has {len(self._stops)} stops but C loaded {n.value}"
                )
        except BaseException:
            self.close()
            raise

    def stops(self):
        """All stops as Stop(id, name, lat, lon), in stop_id order (a new list)."""
        return list(self._stops)

    def route(self, from_id, to_id, max_routes=5):
        """Best route then ranked alternatives (cost_s never decreases).

        Returns [] when the stops aren't connected. Raises TypeError for a
        non-int id, ValueError for an unknown stop id or max_routes outside
        1..MAX_ROUTES, RuntimeError for other C errors or a closed Router.
        An alternative with more than MAX_LEGS legs or a leg of more than
        MAX_LEG_STOPS stops is left out; a best route like that raises
        RuntimeError (ROUTER_ERR_TOO_MANY_LEGS / ROUTER_ERR_TOO_MANY_STOPS).
        """
        if self._handle is None:
            raise RuntimeError("Router is closed")
        for name, value in (("from_id", from_id), ("to_id", to_id), ("max_routes", max_routes)):
            if isinstance(value, bool) or not isinstance(value, int):
                raise TypeError(f"{name} must be an int, got {value!r}")
        for name, value in (("from_id", from_id), ("to_id", to_id)):
            if not 0 <= value < len(self._stops):
                raise ValueError(f"{name}={value} is not a stop id (0..{len(self._stops) - 1})")
        if not 1 <= max_routes <= MAX_ROUTES:
            raise ValueError(f"max_routes={max_routes} must be 1..{MAX_ROUTES}")

        results = (_RouterRoute * max_routes)()
        count = ctypes.c_int()
        status = self._lib.router_query(self._handle, from_id, to_id, max_routes,
                                        results, ctypes.byref(count))
        if status == NO_ROUTE:
            return []
        if status == ERR_BAD_STOP:
            raise ValueError(f"router_query: bad stop id ({from_id}, {to_id})")
        if status != OK:
            raise RuntimeError(f"router_query: {_status_name(self._lib, status)}")
        return [self._to_route(results[i]) for i in range(count.value)]

    def _to_route(self, r):
        legs = tuple(
            Leg(
                line=leg.line.decode("ascii"),
                direction=leg.direction,
                board_id=leg.board_stop,
                board_name=self._stops[leg.board_stop].name,
                alight_id=leg.alight_stop,
                alight_name=self._stops[leg.alight_stop].name,
                wait_s=leg.wait_s,
                ride_s=leg.ride_s,
                stops=tuple(self._stops[i] for i in leg.stops[:leg.num_stops]),
            )
            for leg in r.legs[:r.num_legs]
        )
        return Route(travel_s=r.travel_s, cost_s=r.cost_s, transfers=r.transfers, legs=legs)

    def close(self):
        """Free the C handle. Safe to call more than once."""
        handle, self._handle = getattr(self, "_handle", None), None
        if handle is not None:
            self._lib.router_close(handle)

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def __del__(self):
        self.close()
