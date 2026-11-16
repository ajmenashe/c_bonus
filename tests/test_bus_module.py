"""A.14: tests for the Part A binding, binding/bus_module.py.

The binding copies Python tuples into a C BusLine array and calls Avi's Ex2
code in binding/libbus.so. These tests check that:

- it gives exactly the same order as the original Ex2 program (build/sort_lines);
- every result is sorted and keeps all four fields of every line;
- it keeps the promises in CONTRACT.md Part A (input unchanged, 0/1 lines,
  partition's pivot, MAX_LINES, key names);
- its memory-safety checks hold at their exact boundaries, in every function.

A few tests pin Ex2's own behaviour (byte-order name sort, names-only
is_equal). ex2/ is frozen, so they describe it; they don't endorse it.

Needs `make all` first (`make test` does that).
"""
import random
import subprocess
import sys
from collections import Counter

import pytest

from viz_helpers import ROOT, SORT_LINES, ex2_order

sys.path.insert(0, str(ROOT / "binding"))
import bus_module as bm  # noqa: E402  (needs the path above)

INT_MAX = 2 ** 31 - 1
INT_MIN = -(2 ** 31)
KEYS = ("distance", "duration", "frequency")
FIELD = {"distance": 1, "duration": 2, "frequency": 3}

SAMPLE = [
    ("line42", 120, 35, 10),
    ("7", 5, 25, 15),
    ("68", 900, 26, 15),
    ("a1", 120, 99, 1),
    ("zz", 0, 10, 50),
    ("b", 333, 26, 7),
]


# --- helpers -----------------------------------------------------------------


def random_lines(rng, n):
    """n lines that Ex2's sort_lines accepts (a-z0-9 names, Ex2's number ranges).

    Names come from a small pool so duplicates and equal keys are common.
    """
    pool = ["".join(rng.choice("abc019") for _ in range(rng.randint(1, 4)))
            for _ in range(max(2, n // 2))]
    return [(rng.choice(pool), rng.randint(0, 1000), rng.randint(10, 100),
             rng.randint(1, 50)) for _ in range(n)]


def run_sort_lines(lines, mode, tmp_path):
    """The real Ex2 program's output for `lines` in `mode`."""
    path = tmp_path / f"input_{mode}.txt"
    body = "".join(f"{n},{d},{du},{f}\n" for n, d, du, f in lines)
    path.write_text(f"{len(lines)}\n{body}")
    return ex2_order(path, mode)


def binding_sort(lines, mode):
    return bm.bubble_sort(lines) if mode == "name" else bm.quick_sort(lines, mode)


def pairwise_sorted(lines, mode):
    """Independent of C: each line <= the next. Names compare as UTF-8 bytes, like strcmp."""
    if mode == "name":
        keys = [line[0].encode("utf-8") for line in lines]
    else:
        keys = [line[FIELD[mode]] for line in lines]
    return all(a <= b for a, b in zip(keys, keys[1:]))


@pytest.fixture(scope="module", autouse=True)
def _built():
    if not SORT_LINES.exists():
        pytest.fail(f"{SORT_LINES} is missing: run `make all` first")


# --- 1. same output as the original Ex2 program ------------------------------

_rng = random.Random(14)
CASES = {
    "sample": SAMPLE,
    "two": SAMPLE[:2],
    "random_10": random_lines(_rng, 10),
    "random_50": random_lines(_rng, 50),
    "random_200": random_lines(_rng, 200),
    "equal_keys": [(f"n{i}", 500, 50, 25) for i in range(8)],
    "duplicate_names": [("same", 9 - i, 10 + i, 1 + i) for i in range(6)],
}
CASES["sorted"] = bm.quick_sort(CASES["random_50"], "distance")
CASES["reversed"] = CASES["sorted"][::-1]


@pytest.mark.parametrize("mode", ("name",) + KEYS)
@pytest.mark.parametrize("case", list(CASES))
def test_same_order_as_sort_lines(case, mode, tmp_path):
    lines = CASES[case]
    assert binding_sort(lines, mode) == run_sort_lines(lines, mode, tmp_path)


# --- 2. every result is sorted and keeps every line ---------------------------


@pytest.mark.parametrize("mode", ("name",) + KEYS)
@pytest.mark.parametrize("case", list(CASES))
def test_result_sorted_and_permutation(case, mode):
    lines = CASES[case]
    result = binding_sort(lines, mode)
    assert bm.is_sorted(result, mode)          # Ex2's C checker
    assert pairwise_sorted(result, mode)       # independent Python check
    assert Counter(result) == Counter(lines)   # all four fields, duplicates counted


# --- 3. contract behaviour -----------------------------------------------------

CALLS = {
    "bubble_sort": lambda x: bm.bubble_sort(x),
    "quick_sort": lambda x: bm.quick_sort(x, "duration"),
    "partition": lambda x: bm.partition(x, "frequency"),
    "is_sorted": lambda x: bm.is_sorted(x, "name"),
    "is_equal": lambda x: bm.is_equal(x, x),
}


@pytest.mark.parametrize("func", list(CALLS))
def test_input_is_not_changed(func):
    lines = list(SAMPLE)
    before = list(lines)
    CALLS[func](lines)
    assert lines == before


def test_returns_new_list_of_tuples():
    lines = list(SAMPLE)
    for result in (bm.bubble_sort(lines), bm.quick_sort(lines, "distance"),
                   bm.partition(lines, "distance")[0]):
        assert result is not lines
        assert all(type(line) is tuple for line in result)
        assert all(type(line[0]) is str and all(type(v) is int for v in line[1:])
                   for line in result)


def test_accepts_any_iterable():
    expected = bm.quick_sort(SAMPLE, "distance")
    assert bm.quick_sort(iter(SAMPLE), "distance") == expected
    assert bm.quick_sort(tuple(SAMPLE), "distance") == expected
    assert bm.quick_sort([list(line) for line in SAMPLE], "distance") == expected


def test_negative_numbers_are_sorted():
    # The binding checks memory safety only, not Ex2's input ranges.
    lines = [("a", 5, -3, 0), ("b", -10, 7, -1), ("c", 0, -100, 2)]
    assert [x[1] for x in bm.quick_sort(lines, "distance")] == [-10, 0, 5]
    assert [x[2] for x in bm.quick_sort(lines, "duration")] == [-100, -3, 7]
    assert [x[3] for x in bm.quick_sort(lines, "frequency")] == [-1, 0, 2]


# --- 4. edge cases: 0, 1 and 2 lines, partition ------------------------------

ONE = [("solo", 1, 2, 3)]


def test_zero_lines():
    assert bm.bubble_sort([]) == []
    assert bm.quick_sort([], "distance") == []
    for key in KEYS + ("name",):
        assert bm.is_sorted([], key) is True
    assert bm.is_equal([], []) is True
    assert bm.is_equal([], ONE) is False
    assert bm.is_equal(ONE, []) is False
    with pytest.raises(ValueError):
        bm.partition([], "distance")


def test_one_line():
    assert bm.bubble_sort(ONE) == ONE
    assert bm.quick_sort(ONE, "frequency") == ONE
    assert bm.partition(ONE, "duration") == (ONE, 0)
    assert bm.is_sorted(ONE, "name") is True
    assert bm.is_equal(ONE, ONE) is True


@pytest.mark.parametrize("mode", ("name",) + KEYS)
def test_two_lines_both_orders(mode):
    small, big = ("a", 1, 10, 1), ("b", 2, 20, 2)
    assert binding_sort([big, small], mode) == [small, big]
    assert binding_sort([small, big], mode) == [small, big]


@pytest.mark.parametrize("key", KEYS)
@pytest.mark.parametrize("case", ["sample", "random_50", "equal_keys", "sorted", "reversed"])
def test_partition_pivot(case, key):
    lines = CASES[case]
    pivot_value = lines[-1][FIELD[key]]          # Ex2 uses the last line as the pivot
    result, index = bm.partition(lines, key)
    assert 0 <= index < len(lines)
    assert Counter(result) == Counter(lines)
    assert result[index][FIELD[key]] == pivot_value
    assert all(line[FIELD[key]] < pivot_value for line in result[:index])
    assert all(line[FIELD[key]] >= pivot_value for line in result[index + 1:])


# --- 5. MAX_LINES --------------------------------------------------------------


def test_max_lines_is_10000():
    assert bm.MAX_LINES == 10_000


@pytest.mark.parametrize("mode", ("name", "distance"))
def test_max_lines_sorted_input_works(mode):
    # Already sorted is quicksort's worst case: one recursion level per line.
    lines = [(f"n{i:05d}", i, 10, 1) for i in range(bm.MAX_LINES)]
    assert binding_sort(lines, mode) == lines


@pytest.mark.parametrize("mode", ("name", "distance"))
def test_over_max_lines_raises(mode):
    lines = [("x", i, 10, 1) for i in range(bm.MAX_LINES + 1)]
    with pytest.raises(ValueError, match="max is 10000"):
        binding_sort(lines, mode)


def test_partition_and_is_sorted_have_no_limit():
    lines = [("x", i, 10, 1) for i in range(bm.MAX_LINES + 1)]
    assert bm.is_sorted(lines, "distance") is True
    result, index = bm.partition(lines, "distance")
    assert index == bm.MAX_LINES and result == lines


# --- 6. input checks at their boundaries, in every function --------------------

GOOD = ("good", 1, 2, 3)
BAD_LINES = [
    pytest.param(("a" * 21, 1, 2, 3), ValueError, id="name-21-bytes"),
    pytest.param(("é" * 11, 1, 2, 3), ValueError, id="name-22-utf8-bytes"),
    pytest.param(("a\0b", 1, 2, 3), ValueError, id="name-with-NUL"),
    pytest.param((b"bytes", 1, 2, 3), TypeError, id="name-bytes"),
    pytest.param((42, 1, 2, 3), TypeError, id="name-int"),
    pytest.param(("a", True, 2, 3), TypeError, id="bool-distance"),
    pytest.param(("a", 1, False, 3), TypeError, id="bool-duration"),
    pytest.param(("a", 1, 2, 3.0), TypeError, id="float-frequency"),
    pytest.param(("a", "1", 2, 3), TypeError, id="str-distance"),
    pytest.param(("a", INT_MAX + 1, 2, 3), ValueError, id="int-max-plus-1"),
    pytest.param(("a", 1, INT_MIN - 1, 3), ValueError, id="int-min-minus-1"),
    pytest.param(("a", 1, 2), TypeError, id="3-fields"),
    pytest.param(("a", 1, 2, 3, 4), TypeError, id="5-fields"),
    pytest.param(None, TypeError, id="None"),
]


@pytest.mark.parametrize("func", list(CALLS))
@pytest.mark.parametrize("bad, error", BAD_LINES)
def test_bad_line_rejected(func, bad, error):
    # A good line first, so the list is long enough to reach C if not caught.
    with pytest.raises(error):
        CALLS[func]([GOOD, bad])


@pytest.mark.parametrize("bad, error", BAD_LINES)
def test_bad_single_line_rejected(bad, error):
    # 0/1-line lists skip C but must still be checked.
    with pytest.raises(error):
        bm.bubble_sort([bad])


GOOD_EDGES = [
    pytest.param(("a" * 20, 1, 2, 3), id="name-20-bytes"),
    pytest.param(("é" * 10, 1, 2, 3), id="name-20-utf8-bytes"),
    pytest.param(("", 1, 2, 3), id="empty-name"),
    pytest.param(("a", INT_MAX, INT_MAX, INT_MAX), id="int-max"),
    pytest.param(("a", INT_MIN, INT_MIN, INT_MIN), id="int-min"),
]


@pytest.mark.parametrize("edge", GOOD_EDGES)
def test_boundary_values_round_trip_through_c(edge):
    other = ("b", 0, 0, 0)
    for mode in ("name",) + KEYS:
        result = binding_sort([edge, other], mode)
        assert Counter(result) == Counter([edge, other])


@pytest.mark.parametrize("bad_key", ["name", "Distance", "", "speed", None, 0])
def test_bad_sort_key(bad_key):
    with pytest.raises(ValueError):
        bm.quick_sort(SAMPLE, bad_key)
    with pytest.raises(ValueError):
        bm.partition(SAMPLE, bad_key)


@pytest.mark.parametrize("bad_key", ["Name", "speed", None, 1])
def test_bad_is_sorted_key(bad_key):
    with pytest.raises(ValueError):
        bm.is_sorted(SAMPLE, bad_key)


def test_bad_key_checked_even_for_short_lists():
    with pytest.raises(ValueError):
        bm.quick_sort([], "bogus")
    with pytest.raises(ValueError):
        bm.is_sorted(ONE, "bogus")


# --- 7. the C checkers ---------------------------------------------------------


@pytest.mark.parametrize("key", KEYS + ("name",))
def test_is_sorted_false_on_unsorted(key):
    lines = [("b", 2, 20, 2), ("a", 1, 10, 1)]
    assert bm.is_sorted(lines, key) is False
    assert bm.is_sorted(lines[::-1], key) is True


def test_is_sorted_finds_a_late_inversion():
    lines = [(f"n{i:02d}", i, 10, 1) for i in range(20)]
    lines[18], lines[19] = lines[19], lines[18]
    assert bm.is_sorted(lines, "distance") is False


def test_is_equal_cases():
    a, b, c = ("a", 1, 10, 1), ("b", 2, 20, 2), ("c", 3, 30, 3)
    assert bm.is_equal([b, a, c], [a, b, c]) is True       # permutation
    assert bm.is_equal([a, c], [a, b]) is False            # name missing
    assert bm.is_equal([a, b], [a, b, c]) is False         # different length
    assert bm.is_equal([a, a], [a, b]) is False            # duplicate hides a missing name


def test_is_equal_compares_names_only():
    """Ex2 behaviour, documented: changed numbers are NOT detected.

    This is why the property tests above compare whole tuples with Counter
    instead of trusting is_equal.
    """
    assert bm.is_equal([("a", 999, 99, 9)], [("a", 1, 10, 1)]) is True
    assert bm.is_equal([("a", 9, 9, 9), ("b", 9, 9, 9)],
                       [("a", 1, 1, 1), ("b", 2, 2, 2)]) is True


# --- 8. name-sort quirks (Ex2 behaviour, documented) ---------------------------


def test_name_sort_is_byte_order():
    # strcmp compares bytes: digits < uppercase < lowercase < UTF-8 multibyte,
    # and "10" < "9" because '1' < '9'.
    lines = [("é", 1, 1, 1), ("a", 1, 1, 1), ("B", 1, 1, 1), ("9", 1, 1, 1), ("10", 1, 1, 1)]
    assert [x[0] for x in bm.bubble_sort(lines)] == ["10", "9", "B", "a", "é"]


def test_name_sort_is_stable():
    # Bubble sort only swaps when strcmp > 0, so equal names keep their order.
    lines = [("same", i, 10, 1) for i in range(5, 0, -1)]
    assert bm.bubble_sort(lines) == lines


# --- 9. missing library ---------------------------------------------------------


def test_missing_library_raises_import_error(tmp_path):
    (tmp_path / "bus_module.py").write_text(
        (ROOT / "binding" / "bus_module.py").read_text())
    code = f"import sys; sys.path.insert(0, {str(tmp_path)!r}); import bus_module"
    proc = subprocess.run([sys.executable, "-I", "-c", code],
                          capture_output=True, text=True, timeout=60)
    assert proc.returncode != 0
    assert "ImportError" in proc.stderr
    assert "make binding" in proc.stderr
