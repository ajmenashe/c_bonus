"""Python access to the C function CFib in fib/libfib.so, through ctypes.

Build the library first (from the repo root): make fib
All ctypes code for fib lives here; callers only use fib(n).
"""
import ctypes
from pathlib import Path

__all__ = ["fib"]

# Next to this file, not the current directory, so it works from anywhere.
_LIB_PATH = Path(__file__).resolve().parent / "libfib.so"

try:
    _lib = ctypes.CDLL(str(_LIB_PATH))
except OSError as err:
    raise ImportError(
        f"can't load {_LIB_PATH}: run `make fib` from the repo root first"
    ) from err

# int CFib(int n);  (see fib.h)
_lib.CFib.argtypes = [ctypes.c_int]
_lib.CFib.restype = ctypes.c_int

# fib(47) = 2971215073 doesn't fit in a 32-bit C int.
_MAX_N = 46


def fib(n):
    """Return the n-th Fibonacci number, computed by CFib in C.

    n must be an int (not bool) with 0 <= n <= 46. The checks run in Python
    before calling C, because past them CFib or ctypes give a wrong answer
    without an error: a negative n returns n, n > 46 overflows C's int, and
    ctypes keeps only the low 32 bits of a larger Python int.

    Raises TypeError if n isn't an int, ValueError if it's out of range.
    """
    if isinstance(n, bool) or not isinstance(n, int):
        raise TypeError(f"fib: n must be an int, got {type(n).__name__}")
    if n < 0:
        raise ValueError(f"fib: n must be >= 0, got {n}")
    if n > _MAX_N:
        raise ValueError(
            f"fib: n must be <= {_MAX_N} (larger results overflow C int), got {n}"
        )
    return _lib.CFib(n)
