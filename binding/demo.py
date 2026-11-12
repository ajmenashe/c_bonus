"""Part A demo: sort a few bus lines through the C binding.

Run from the repo root after `make binding`:
    python3 binding/demo.py

Every sort and check below runs in C (libbus.so). Output lines use the same
format as Ex2's sort_lines program: name,distance,duration,frequency
"""

from bus_module import bubble_sort, is_equal, is_sorted, quick_sort

# Valid Ex2 input (a-z0-9 names, in range), with a duplicate distance (120).
LINES = [
    ("line42", 120, 35, 10),
    ("a7", 300, 20, 5),
    ("express1", 120, 60, 30),
    ("b12", 45, 90, 15),
    ("night9", 800, 15, 2),
]


def show(title, lines):
    print(f"== {title} ==")
    for line in lines:
        print("%s,%d,%d,%d" % line)


def check(result, key):
    print(f"C is_sorted_by_{key}: {is_sorted(result, key)}   "
          f"C is_equal: {is_equal(result, LINES)}")
    print()


def main():
    before = list(LINES)
    show("input", LINES)
    print()

    for key in ("distance", "duration", "frequency"):
        result = quick_sort(LINES, key)
        show(f"quick_sort by {key}", result)
        check(result, key)

    result = bubble_sort(LINES)
    show("bubble_sort by name", result)
    check(result, "name")

    print(f"input unchanged: {LINES == before}")
    print(f"quick_sort([], 'distance') -> {quick_sort([], 'distance')}")
    print(f"bubble_sort([one line]) -> {bubble_sort([LINES[0]])}")


if __name__ == "__main__":
    main()
