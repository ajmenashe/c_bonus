"""Python binding for Avi's Ex2 bus-line sorts (Part A).

All sorting, partitioning and checking runs in C, in binding/libbus.so, which
is built from ex2/sort_bus_lines.c and ex2/test_bus_lines.c (`make binding`).
This module only converts Python tuples to a C BusLine array, calls the C
functions and converts the result back. There is no Python fallback: if the
library can't be loaded, importing this module fails.

A line is a tuple (name, distance, duration, frequency): a str and three ints.

Ex2 convention: `end` points AT the last element, not one past it.

The C calls of bubble_sort, quick_sort and partition run on a dedicated worker
thread with a fixed 16 MB stack, so they are safe to call from any thread,
including one created with a small stack.
"""

import ctypes
import threading
from pathlib import Path

__all__ = [
    "BusLine", "DISTANCE", "DURATION", "FREQUENCY", "MAX_LINES",
    "bubble_sort", "quick_sort", "partition", "is_sorted", "is_equal",
]

# --- Mirror of ex2/sort_bus_lines.h -----------------------------------------

NAME_LEN = 21                      # #define NAME_LEN 21
MAX_NAME_BYTES = NAME_LEN - 1      # room for the terminating '\0'
C_INT_MIN = -(2 ** 31)
C_INT_MAX = 2 ** 31 - 1

# Most lines bubble_sort, quick_sort and is_equal pass to C.
# - Ex2's quicksort uses the last element as pivot and recurses once per line on
#   sorted or equal-key input. The worker stack below holds 10,000 levels with a
#   wide margin (about 65 bytes per level, so ~650 KB of 16 MB), leaving room for
#   bigger frames in debug or sanitizer builds. Without a limit, a large enough
#   list would still overflow 16 MB and crash the whole Python process.
# - Both sorts and is_equal are quadratic in the worst case, so the limit also
#   bounds how long one call can block.
MAX_LINES = 10_000

# Stack size of the worker thread that runs the sort and partition C calls.
# threading.stack_size() is process-wide, so it is only changed under this lock
# and restored right after the worker starts.
_WORKER_STACK = 16 * 1024 * 1024
_STACK_LOCK = threading.Lock()


class BusLine(ctypes.Structure):
    """typedef struct BusLine { char name[NAME_LEN]; int distance, duration, frequency; }"""
    _fields_ = [
        ("name", ctypes.c_char * NAME_LEN),
        ("distance", ctypes.c_int),
        ("duration", ctypes.c_int),
        ("frequency", ctypes.c_int),
    ]


# typedef enum SortType { DISTANCE, DURATION, FREQUENCY } SortType;  (passed as int)
DISTANCE, DURATION, FREQUENCY = 0, 1, 2

_SORT_TYPES = {"distance": DISTANCE, "duration": DURATION, "frequency": FREQUENCY}

# --- Load the library and declare every C function ---------------------------

_LIB_PATH = Path(__file__).resolve().with_name("libbus.so")
try:
    _lib = ctypes.CDLL(str(_LIB_PATH))
except OSError as err:
    raise ImportError(
        f"cannot load {_LIB_PATH}: {err}. Run `make binding` from the repo root first."
    ) from err

_P = ctypes.POINTER(BusLine)

# void bus_bubble_sort (BusLine *start, BusLine *end);
_lib.bus_bubble_sort.argtypes = [_P, _P]
_lib.bus_bubble_sort.restype = None

# void bus_quick_sort (BusLine *start, BusLine *end, SortType sort_type);
_lib.bus_quick_sort.argtypes = [_P, _P, ctypes.c_int]
_lib.bus_quick_sort.restype = None

# BusLine *partition (BusLine *start, BusLine *end, SortType sort_type);
_lib.partition.argtypes = [_P, _P, ctypes.c_int]
_lib.partition.restype = _P

# int is_sorted_by_distance (const BusLine *start, const BusLine *end);
# int is_sorted_by_duration (const BusLine *start, const BusLine *end);
# int is_sorted_by_frequency (const BusLine *start, const BusLine *end);
# int is_sorted_by_name (const BusLine *start, const BusLine *end);
for _fn in (_lib.is_sorted_by_distance, _lib.is_sorted_by_duration,
            _lib.is_sorted_by_frequency, _lib.is_sorted_by_name):
    _fn.argtypes = [_P, _P]
    _fn.restype = ctypes.c_int

# int is_equal (const BusLine *start_sorted, const BusLine *end_sorted,
#               const BusLine *start_original, const BusLine *end_original);
_lib.is_equal.argtypes = [_P, _P, _P, _P]
_lib.is_equal.restype = ctypes.c_int

_CHECKERS = {
    "distance": _lib.is_sorted_by_distance,
    "duration": _lib.is_sorted_by_duration,
    "frequency": _lib.is_sorted_by_frequency,
    "name": _lib.is_sorted_by_name,
}

# --- Conversion and validation (memory safety only) --------------------------


def _check_key(key, allowed):
    if not isinstance(key, str) or key not in allowed:
        raise ValueError(f"key must be one of {list(allowed)!r}, got {key!r}")


def _check_line(line, index):
    """Return (name_bytes, distance, duration, frequency) or raise."""
    try:
        name, distance, duration, frequency = line
    except (TypeError, ValueError):
        raise TypeError(
            f"line {index}: expected (name, distance, duration, frequency), got {line!r}"
        ) from None
    if not isinstance(name, str):
        raise TypeError(f"line {index}: name must be a str, got {name!r}")
    encoded = name.encode("utf-8")
    if b"\0" in encoded:
        raise ValueError(f"line {index}: name must not contain a NUL character")
    if len(encoded) > MAX_NAME_BYTES:
        raise ValueError(
            f"line {index}: name is {len(encoded)} bytes, max is {MAX_NAME_BYTES}"
        )
    numbers = (("distance", distance), ("duration", duration), ("frequency", frequency))
    for field, value in numbers:
        if isinstance(value, bool) or not isinstance(value, int):
            raise TypeError(f"line {index}: {field} must be an int, got {value!r}")
        if not C_INT_MIN <= value <= C_INT_MAX:
            raise ValueError(f"line {index}: {field}={value} does not fit in a C int")
    return encoded, distance, duration, frequency


def _check_lines(lines):
    return [_check_line(line, i) for i, line in enumerate(lines)]


_SORT_LIMIT_REASON = "Ex2's C sorts are quadratic and quicksort recurses once per line"
_EQUAL_LIMIT_REASON = "Ex2's C is_equal compares every pair of names"


def _check_count(checked, func, reason=_SORT_LIMIT_REASON):
    if len(checked) > MAX_LINES:
        raise ValueError(
            f"{func}: got {len(checked)} lines, max is {MAX_LINES} ({reason})"
        )


def _call_on_big_stack(cfunc, *args):
    """Run cfunc(*args) on a new thread with a _WORKER_STACK stack and return its result.

    The stack size is set under _STACK_LOCK and restored as soon as the thread
    has started (or failed to start). The join happens outside the lock, so
    concurrent callers don't wait for each other. An exception raised in the
    worker is re-raised here, in the caller. The worker's closure keeps the
    C array alive until the C call returns, even if the caller stops waiting.
    """
    outcome = {}

    def work():
        try:
            outcome["result"] = cfunc(*args)
        except BaseException as exc:  # re-raised in the caller below
            outcome["error"] = exc

    worker = threading.Thread(target=work, name="bus_module-c-call", daemon=True)
    with _STACK_LOCK:
        previous = threading.stack_size(_WORKER_STACK)
        try:
            worker.start()
        finally:
            threading.stack_size(previous)
    worker.join()
    if "error" in outcome:
        raise outcome["error"]
    return outcome["result"]


def _as_tuples(checked):
    """Checked lines back to (str, int, int, int) tuples, without touching C."""
    return [(name.decode("utf-8"), d, du, f) for name, d, du, f in checked]


def _to_array(checked):
    arr = (BusLine * len(checked))()
    for i, (name, distance, duration, frequency) in enumerate(checked):
        arr[i].name = name
        arr[i].distance = distance
        arr[i].duration = duration
        arr[i].frequency = frequency
    return arr


def _bounds(arr):
    """(start, end) for an array of at least 2 lines; end points AT the last element.

    Callers return early for 0 or 1 lines, so n - 1 is always a valid index here.
    """
    n = len(arr)
    start = ctypes.cast(arr, _P)
    end = ctypes.cast(ctypes.addressof(arr) + (n - 1) * ctypes.sizeof(BusLine), _P)
    return start, end


def _from_array(arr):
    return [(s.name.decode("utf-8"), s.distance, s.duration, s.frequency) for s in arr]


# --- Public wrappers (CONTRACT.md, Part A) -----------------------------------
# Every wrapper copies the input into a fresh C array; the input is never changed.
# Lists of 0 or 1 lines return before any array or pointer is built, because
# start + n - 1 is invalid when n = 0 (and there is nothing to sort when n = 1).
# bubble_sort, quick_sort and partition make their C call through
# _call_on_big_stack, so the caller's own stack size doesn't matter.


def bubble_sort(lines):
    """Sort by name with C bus_bubble_sort. Returns a new list of tuples.

    Raises ValueError for more than MAX_LINES lines.
    """
    checked = _check_lines(lines)
    _check_count(checked, "bubble_sort")
    if len(checked) < 2:
        return _as_tuples(checked)
    arr = _to_array(checked)
    _call_on_big_stack(_lib.bus_bubble_sort, *_bounds(arr))
    return _from_array(arr)


def quick_sort(lines, key):
    """Sort by key ("distance", "duration" or "frequency") with C bus_quick_sort.

    Raises ValueError for more than MAX_LINES lines.
    """
    _check_key(key, _SORT_TYPES)
    checked = _check_lines(lines)
    _check_count(checked, "quick_sort")
    if len(checked) < 2:
        return _as_tuples(checked)
    arr = _to_array(checked)
    _call_on_big_stack(_lib.bus_quick_sort, *_bounds(arr), _SORT_TYPES[key])
    return _from_array(arr)


def partition(lines, key):
    """Run C partition once. Returns (rearranged lines, pivot index)."""
    _check_key(key, _SORT_TYPES)
    checked = _check_lines(lines)
    if not checked:
        raise ValueError("partition needs at least one line")
    if len(checked) == 1:
        return _as_tuples(checked), 0
    arr = _to_array(checked)
    pivot = _call_on_big_stack(_lib.partition, *_bounds(arr), _SORT_TYPES[key])
    index = (ctypes.addressof(pivot.contents) - ctypes.addressof(arr)) // ctypes.sizeof(BusLine)
    return _from_array(arr), index


def is_sorted(lines, key):
    """C is_sorted_by_<key>; key is "distance", "duration", "frequency" or "name"."""
    _check_key(key, _CHECKERS)
    checked = _check_lines(lines)
    if len(checked) < 2:
        return True
    arr = _to_array(checked)
    return bool(_CHECKERS[key](*_bounds(arr)))


def is_equal(sorted_lines, original_lines):
    """C is_equal: same length and every original name appears in sorted_lines.

    Raises ValueError if either list has more than MAX_LINES lines.
    """
    a = _check_lines(sorted_lines)
    b = _check_lines(original_lines)
    _check_count(a, "is_equal", _EQUAL_LIMIT_REASON)
    _check_count(b, "is_equal", _EQUAL_LIMIT_REASON)
    if not a or not b:
        return len(a) == len(b)
    arr_a = _to_array(a)
    arr_b = _to_array(b)
    return bool(_lib.is_equal(*_bounds(arr_a), *_bounds(arr_b)))
