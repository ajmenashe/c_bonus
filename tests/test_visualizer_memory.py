"""B.8: every address, pointer and region label the visualizer prints is true.

Runs with REAL addresses (no --fake-base) and checks each diagram row,
pointer-table entry, "address [i]", "one past the array" pointer and quick
sort's region labels against start + index * sizeof(BusLine) and the keys.
See viz_helpers.check_memory. The checker itself is tested on tampered output,
so a "no problems" result means something.
"""
import re

import pytest

from viz_helpers import DATA, GOOD_FILES, KEYS, VISUALIZE, check_memory, run


@pytest.fixture(autouse=True)
def _built():
    if not VISUALIZE.exists():
        pytest.fail(f"{VISUALIZE} is missing: run `make all` first")


@pytest.mark.parametrize("stem", GOOD_FILES)
@pytest.mark.parametrize("sort", ["bubble", *KEYS])
def test_real_addresses_are_consistent(stem, sort):
    args = ["bubble"] if sort == "bubble" else ["quick", sort]
    proc = run([*args, "--file", str(DATA / f"{stem}.txt"), "--no-color"])
    assert proc.returncode == 0, proc.stderr
    assert "Addresses are the REAL addresses" in proc.stdout
    problems, counts = check_memory(proc.stdout, None if sort == "bubble" else sort)
    assert problems == []
    assert counts["rows"] > 0
    if sort == "bubble":
        n = int(re.search(r"^(\d+) BusLine cells", proc.stdout, re.M)[1])
        assert counts["strides"] == n * (n - 1) // 2
    elif counts["pointers"]:
        assert counts["regions"] > 0


def test_fake_base_is_exact():
    proc = run(["quick", "distance", "--fake-base", "0x1000", "--no-color"])
    rows = re.findall(r"^  \[(\d+)\] (0x[0-9a-f]+) ", proc.stdout, re.M)
    assert rows
    for i, addr in rows:
        assert int(addr, 16) == 0x1000 + 36 * int(i)
    assert "0x10b4 (one past the array)" not in proc.stdout  # B.6 example has none
    problems, _ = check_memory(proc.stdout, "distance")
    assert problems == []


# --- the checker catches wrong output (negative controls) ----------------------

def _quick_run():
    proc = run(["quick", "distance", "--file", str(DATA / "quick6.txt"), "--no-color"])
    assert check_memory(proc.stdout, "distance")[0] == []
    return proc.stdout


def test_checker_catches_a_wrong_address():
    text = _quick_run()
    first = re.search(r"0x([0-9a-f]+) \[1\]", text)
    wrong = format(int(first[1], 16) + 4, "x")
    tampered = text.replace(first[0], f"0x{wrong} [1]", 1)
    assert check_memory(tampered, "distance")[0]


def test_checker_catches_a_wrong_region_label():
    text = _quick_run()
    tampered = text.replace("  < pivot  ", "  >= pivot ", 1)
    assert tampered != text
    assert check_memory(tampered, "distance")[0]


def test_checker_catches_a_wrong_pointer():
    text = _quick_run()
    m = re.search(r"^    boundary = (0x[0-9a-f]+) -> \[(\d+)\]", text, re.M)
    tampered = text.replace(m[0], f"    boundary = {m[1]} -> [{int(m[2]) + 1}]", 1)
    assert check_memory(tampered, "distance")[0]
