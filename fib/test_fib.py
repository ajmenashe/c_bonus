"""Tests for fib_module.fib, which calls CFib in fib/libfib.so.

Build the library first (from the repo root): make fib
"""
import pytest

from fib_module import fib


@pytest.mark.parametrize("n, expected", [
    (0, 0),
    (1, 1),
    (2, 1),
    (10, 55),
    (40, 102334155),   # fib(46) is the real limit but takes ~14 s
])
def test_fib_known_values(n, expected):
    assert fib(n) == expected


def test_fib_returns_python_int():
    assert type(fib(10)) is int


@pytest.mark.parametrize("n", [
    -1,
    -5,
    47,            # first n whose result overflows C int
    50,
    2**32 + 10,    # without the check, ctypes cuts this to 10 and returns 55
])
def test_fib_rejects_out_of_range(n):
    with pytest.raises(ValueError):
        fib(n)


@pytest.mark.parametrize("n", [
    2.5,
    10.0,
    "a",
    "10",
    None,
    [10],
    True,     # bool is an int subclass, rejected on purpose
    False,
])
def test_fib_rejects_non_int(n):
    with pytest.raises(TypeError):
        fib(n)
