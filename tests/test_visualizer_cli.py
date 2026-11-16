"""B.8: the visualizer program (build/visualizer/visualize) from the outside.

- golden output: the two demos must match tests/golden/ exactly (fake
  addresses, no colour). To update after a deliberate change, rerun the demo
  commands below into tests/golden/ and review the diff before committing;
- colours only on a terminal, never with --no-color or NO_COLOR;
- every bad input file and bad argument: the right message and exit code 1;
- the menu, typed through a pseudo-terminal, including Ex2's re-prompt;
- the final order equals the real Ex2 program (build/sort_lines) for every
  valid input file and every sort.
"""
import pytest

from viz_helpers import (DATA, GOLDEN, GOOD_FILES, KEYS, SORT_LINES, VISUALIZE, ex2_order,
                         final_order, run, run_in_pty)


@pytest.fixture(autouse=True)
def _built():
    for path in (VISUALIZE, SORT_LINES):
        if not path.exists():
            pytest.fail(f"{path} is missing: run `make all` first")


# --- golden output -----------------------------------------------------------

@pytest.mark.parametrize("args, golden", [
    (["bubble", "--fake-base", "0x1000", "--no-color"], "viz_bubble_demo.txt"),
    (["quick", "distance", "--fake-base", "0x1000", "--no-color"], "viz_quick_demo.txt"),
])
def test_demo_matches_golden(args, golden):
    proc = run(args)
    assert proc.returncode == 0, proc.stderr
    expected = (GOLDEN / golden).read_text()
    assert proc.stdout == expected


# --- colours -------------------------------------------------------------------

def test_no_colour_when_piped():
    proc = run(["quick", "distance"])
    assert proc.returncode == 0
    assert "\x1b[" not in proc.stdout


def test_colour_on_a_terminal():
    code, out = run_in_pty(["quick", "distance"])
    assert code == 0
    assert "\x1b[" in out


@pytest.mark.parametrize("args, env", [
    (["quick", "distance", "--no-color"], {}),
    (["quick", "distance"], {"NO_COLOR": "1"}),
])
def test_colour_can_be_turned_off(args, env):
    code, out = run_in_pty(args, **env)
    assert code == 0
    assert "\x1b[" not in out


# --- bad input -----------------------------------------------------------------

FORMAT = "line should be in the format name,distance,duration,frequency"
DISTANCE = "distance should be an integer between 0 and 1000 (includes)"
BAD_FILES = {
    "bad_name": ":3: bus name should contain only digits and small chars",
    "bad_distance": ":3: " + DISTANCE,
    "bad_duration": ":2: duration should be an integer between 10 and 100 (includes)",
    "bad_frequency": ":2: frequency should be an integer between 1 and 50 (includes)",
    "overflow": ":2: " + DISTANCE,
    "trailing_junk": ":2: " + DISTANCE,
    "too_few_fields": ":2: " + FORMAT,
    "too_many_fields": ":2: " + FORMAT,
    "long_name": ":2: bus name should be 1 to 20 characters long",
    "too_many_lines": ":1: number of lines should be an integer between 1 and 20",
    "zero_lines": ":1: number of lines should be an integer between 1 and 20",
    "missing_lines": ": expected 3 bus lines, found only 2",
    "empty": ": empty input, expected the number of lines",
    "long_line": ":2: line is too long (at most 100 characters)",
    "nul_byte": ":2: line contains a NUL byte",
}


def test_every_data_file_is_classified():
    files = {p.stem for p in DATA.glob("*.txt")}
    assert files == set(GOOD_FILES) | set(BAD_FILES)


@pytest.mark.parametrize("stem", sorted(BAD_FILES))
@pytest.mark.parametrize("sort", [["bubble"], ["quick", "frequency"]])
def test_bad_file_stops_with_file_and_line(stem, sort):
    path = DATA / f"{stem}.txt"
    proc = run([*sort, "--file", str(path)])
    assert proc.returncode == 1
    assert proc.stdout == ""
    assert proc.stderr == f"{path}{BAD_FILES[stem]}\n"


def test_bad_stdin_is_reported_as_stdin():
    proc = run(["bubble", "--file", "-"], stdin_bytes=(DATA / "bad_name.txt").read_bytes())
    assert proc.returncode == 1
    assert proc.stderr == "stdin" + BAD_FILES["bad_name"] + "\n"


@pytest.mark.parametrize("args", [
    ["quick"], ["quick", "name"], ["quick", "speed"], ["bubble", "bubble"],
    ["bubble", "--fake-base", "nope"], ["bubble", "--fake-base", "-1"],
    ["bubble", "--fake-base"], ["--file", "x"], ["bubble", "--file"],
    ["bubble", "--file", "a", "--file", "b"], ["bubble", "--colour"],
])
def test_bad_arguments_print_usage(args):
    proc = run(args)
    assert proc.returncode == 1
    assert proc.stdout == ""
    assert "Usage: visualize" in proc.stderr


def test_missing_file():
    proc = run(["bubble", "--file", "/nonexistent/lines.txt"])
    assert proc.returncode == 1
    assert proc.stderr.startswith("Error: cannot open /nonexistent/lines.txt")


def test_fake_base_that_would_overflow():
    proc = run(["bubble", "--fake-base", "0xffffffffffffffff"])
    assert proc.returncode == 1
    assert "bad --fake-base" in proc.stderr


def test_no_sort_and_no_terminal():
    proc = run([], stdin_bytes=b"")
    assert proc.returncode == 1
    assert "stdin is not a terminal" in proc.stderr


# --- the menu ------------------------------------------------------------------

def test_menu_with_typed_lines_and_a_reprompt():
    typed = "2\n2\n4\nl42,300,40,20\nDan,10,20,5\nl7,120,25,15\nl68,250,40,15\nl19,50,10,20\n"
    code, out = run_in_pty(["--fake-base", "0x2000"], typed, NO_COLOR="1")
    assert code == 0, out
    assert "Error: bus name should contain only digits and small chars" in out
    assert "=== quick sort (mirror of ex2 bus_quick_sort) ===" in out
    assert [row[0] for row in final_order(out)] == ["l19", "l7", "l68", "l42"]


def test_menu_builtin_example():
    code, out = run_in_pty(["--fake-base", "0x1000"], "1\n1\n", NO_COLOR="1")
    assert code == 0, out
    assert [row[0] for row in final_order(out)] == ["Alice", "Charlie", "Dan"]


def test_menu_rejects_bad_choice_then_quits():
    code, out = run_in_pty([], "9\nq\n", NO_COLOR="1")
    assert code == 0
    assert "Please enter one of: 1234q" in out
    assert "Final array" not in out


def test_menu_typed_count_out_of_range_is_asked_again():
    typed = "2\n2\n21\n1\nsolo,5,10,1\n"
    code, out = run_in_pty([], typed, NO_COLOR="1")
    assert code == 0, out
    assert "Error: number of lines should be an integer between 1 and 20" in out
    assert final_order(out) == [("solo", 5, 10, 1)]


# --- against the real Ex2 program ----------------------------------------------

@pytest.mark.parametrize("stem", GOOD_FILES)
@pytest.mark.parametrize("mode", [*KEYS, "name"])
def test_final_order_matches_ex2(stem, mode):
    path = DATA / f"{stem}.txt"
    args = ["bubble"] if mode == "name" else ["quick", mode]
    proc = run([*args, "--file", str(path), "--no-color"])
    assert proc.returncode == 0, proc.stderr
    expected = ex2_order(path, mode)
    assert expected, "Ex2 printed nothing"
    assert final_order(proc.stdout) == expected
