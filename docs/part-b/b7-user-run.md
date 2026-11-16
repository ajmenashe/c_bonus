# B.7: The quick-sort visualizer, run on user input

- Date: 2026-11-16
- Who: Albert
- Agent: Claude Code
- Plan: [docs/plans/b7-quicksort-visualizer.md](../plans/b7-quicksort-visualizer.md)
- Code: `visualizer/` (`viz_sorts.c` quick-sort mirror, `viz_render.c`, `viz_input.c`, `viz_main.c`). `ex2/` is not modified.

## What B.7 asks for (PDF p.12)

A separate C file that visualizes quick sort without changing the original code, showing how `pivot`, `start`/`end` and the other pointers move and which addresses they point to at each step, with at least one full run on user input.

## How to run it

```bash
make visualizer
```

```bash
./build/visualizer/visualize
```

With no arguments on a terminal, a menu asks for the sort (bubble by name, or quick by distance, duration or frequency), then for the built-in example or lines typed in Ex2's format. Without the menu:

```bash
./build/visualizer/visualize quick distance --fake-base 0x1000
```

```bash
./build/visualizer/visualize quick frequency --file my_lines.txt
```

`--file -` reads stdin. `--fake-base ADDR` shows `ADDR + index * sizeof(BusLine)` instead of real addresses, so a run is the same every time. `make viz-demo-quick` runs B.6's example, and its output matches the B.6 hand trace step for step.

Input rules are Ex2's: at most 20 lines (the visualizer's own limit), names of 1–20 lowercase letters and digits, distance 0–1000, duration 10–100, frequency 1–50. A bad line in a file stops the run with `file:line: message` and exit code 1; a bad typed line is rejected and asked again, as in Ex2.

## What each step shows

- **Each call** of `bus_quick_sort`: its number, its depth, `start` and `end` as address and index, and the `start >= end` check.
- **Each comparison** in `partition`: the memory diagram with a region column (`< pivot`, `>= pivot`, `unchecked`, `pivot key`, and `(outside)` for cells this call never touches), arrows for `start`, `end`, `pivot`, `boundary` and `cur`, a pointer table, and `get_value(cur) < get_value(pivot)` with both keys.
- **Each swap**: which cells, their addresses, the contents before and after, and `boundary++`. A swap of a cell with itself is named as such.
- **The final swap**, with a note that the pointer `pivot` stays on the slice's last cell while the pivot's value moves to `p`.
- **The recursion**: `p`, whether `p > start` allows the left call, and the right call. A `p + 1` that points one past the array is printed as "(one past the array)" and never read.

## A full run on user input

Run through the menu on 2026-11-16: quick sort by distance, four lines typed in Ex2's format, with fake addresses from `0x2000`. One line was typed with a capital letter on purpose (`Dan,10,20,5`), to show Ex2's name rule and the re-prompt.

**How it was run.** The menu only starts when stdin is a terminal. For this record the agent typed the answers through a pseudo-terminal (`script -q -c "./build/visualizer/visualize --fake-base 0x2000" /dev/null`, with `NO_COLOR=1`). The output below is unedited. Albert should repeat the run by hand for the video.

**Checked against Ex2.** The same four lines through the real program, `build/sort_lines distance`, print `l19,50,10,20`, `l7,120,25,15`, `l68,250,40,15`, `l42,300,40,20`: the same order as the visualizer's final array.

This one run covers every branch of the code: a skipped left call (call 1, `p == start`), left calls that run (calls 2 and 3), a one-element slice (call 4), an empty slice (call 5), a right call whose `start` is one past the array (call 6), and five swaps of a cell with itself.

### The menu and the typed lines

```
=== Ex2 sort visualizer ===
Choose a sort:
  1) bubble sort by name
  2) quick sort by distance
  3) quick sort by duration
  4) quick sort by frequency
  q) quit
> 2
Input:
  1) the built-in example
  2) type my own lines (Ex2's format)
> 2
Enter number of lines. Then enter
4
Enter line info. Then enter
l42,300,40,20
Enter line info. Then enter
Dan,10,20,5
Error: bus name should contain only digits and small chars
Enter line info. Then enter
l7,120,25,15
Enter line info. Then enter
l68,250,40,15
Enter line info. Then enter
l19,50,10,20

=== quick sort (mirror of ex2 bus_quick_sort) ===
4 BusLine cells, sizeof(BusLine) = 36 bytes (0x24).
Addresses are FAKE: base + index * sizeof(BusLine).
Sort key: distance (get_value reads line->distance). The pivot is always the last cell of the slice.
As in Ex2, `end` points AT the last element (not one past it).

Memory before sorting:
  [0] 0x2000 (+  0)  l42   dist= 300 dur= 40 freq=20  <-- start
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15
  [3] 0x206c (+108)  l19   dist=  50 dur= 10 freq=20  <-- end
  end - start = 3 elements = 108 bytes
Array: [l42, l7, l68, l19]

```

### The visualization (full, unedited)

```
=== Call 1 (depth 1): bus_quick_sort(start = 0x2000 [0], end = 0x206c [3]) ===
  Slice: [0]..[3], 4 elements.
  Check start >= end: 0x2000 >= 0x206c is false, so partition(start, end) runs.
  pivot = end = 0x206c [3] "l19" (distance 50)
  boundary = start = 0x2000 [0]
  [0] 0x2000 (+  0)  l42   dist= 300 dur= 40 freq=20  unchecked  <-- start, boundary
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  unchecked
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  unchecked
  [3] 0x206c (+108)  l19   dist=  50 dur= 10 freq=20  pivot key  <-- end, pivot

--- Step 1 (call 1, depth 1): compare cur with the pivot ---
  [0] 0x2000 (+  0)  l42   dist= 300 dur= 40 freq=20  unchecked  <-- start, boundary, cur
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  unchecked
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  unchecked
  [3] 0x206c (+108)  l19   dist=  50 dur= 10 freq=20  pivot key  <-- end, pivot
  Pointers:
    start    = 0x2000 -> [0] "l42"
    end      = 0x206c -> [3] "l19"
    pivot    = 0x206c -> [3] "l19"
    boundary = 0x2000 -> [0] "l42"
    cur      = 0x2000 -> [0] "l42"
  get_value(cur) < get_value(pivot): 300 < 50 (distance)  ->  false: only cur++

--- Step 2 (call 1, depth 1): compare cur with the pivot ---
  [0] 0x2000 (+  0)  l42   dist= 300 dur= 40 freq=20  >= pivot   <-- start, boundary
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  unchecked  <-- cur
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  unchecked
  [3] 0x206c (+108)  l19   dist=  50 dur= 10 freq=20  pivot key  <-- end, pivot
  Pointers:
    start    = 0x2000 -> [0] "l42"
    end      = 0x206c -> [3] "l19"
    pivot    = 0x206c -> [3] "l19"
    boundary = 0x2000 -> [0] "l42"
    cur      = 0x2024 -> [1] "l7"
  get_value(cur) < get_value(pivot): 120 < 50 (distance)  ->  false: only cur++

--- Step 3 (call 1, depth 1): compare cur with the pivot ---
  [0] 0x2000 (+  0)  l42   dist= 300 dur= 40 freq=20  >= pivot   <-- start, boundary
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  >= pivot 
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  unchecked  <-- cur
  [3] 0x206c (+108)  l19   dist=  50 dur= 10 freq=20  pivot key  <-- end, pivot
  Pointers:
    start    = 0x2000 -> [0] "l42"
    end      = 0x206c -> [3] "l19"
    pivot    = 0x206c -> [3] "l19"
    boundary = 0x2000 -> [0] "l42"
    cur      = 0x2048 -> [2] "l68"
  get_value(cur) < get_value(pivot): 250 < 50 (distance)  ->  false: only cur++

  cur reached pivot (0x206c), so cur < pivot is false: the loop ends.
  Final swap: swap_lines(boundary = 0x2000, pivot = 0x206c) moves the pivot's contents between the two regions.
  The pointers did not move; the contents did:
    0x2000 [0]: l42  -> l19
    0x206c [3]: l19  -> l42
  Note: the pointer `pivot` still points at the slice's last cell; the pivot's VALUE moved.
  Memory after the final swap:
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  pivot key  <-- start, boundary
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  >= pivot 
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  >= pivot 
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  >= pivot   <-- end, pivot
  Array: [l19 50, l7 120, l68 250, l42 300]
  partition returns p = boundary = 0x2000 [0].
  [0] "l19" is now in its final place.
  Check p > start: 0x2000 > 0x2000 is false (p == start), so there is NO left call:
  p - 1 would point before this slice.

  [back in call 1, depth 1] Right call, always made: bus_quick_sort(p + 1 = 0x2024 [1], end = 0x206c [3]).

=== Call 2 (depth 2): bus_quick_sort(start = 0x2024 [1], end = 0x206c [3]) ===
  Slice: [1]..[3], 3 elements.
  Check start >= end: 0x2024 >= 0x206c is false, so partition(start, end) runs.
  pivot = end = 0x206c [3] "l42" (distance 300)
  boundary = start = 0x2024 [1]
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  unchecked  <-- start, boundary
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  unchecked
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  pivot key  <-- end, pivot

--- Step 4 (call 2, depth 2): compare cur with the pivot ---
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  unchecked  <-- start, boundary, cur
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  unchecked
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  pivot key  <-- end, pivot
  Pointers:
    start    = 0x2024 -> [1] "l7"
    end      = 0x206c -> [3] "l42"
    pivot    = 0x206c -> [3] "l42"
    boundary = 0x2024 -> [1] "l7"
    cur      = 0x2024 -> [1] "l7"
  get_value(cur) < get_value(pivot): 120 < 300 (distance)  ->  true: swap_lines(boundary, cur), then boundary++
  swap_lines(boundary, cur) with boundary == cur == 0x2024: the cell is swapped with itself, nothing changes.
  boundary++ -> 0x2048 [2]
  Memory after this step:
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  < pivot    <-- start, boundary, cur
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  unchecked
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  pivot key  <-- end, pivot
  Array: [l19 50, l7 120, l68 250, l42 300]

--- Step 5 (call 2, depth 2): compare cur with the pivot ---
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  < pivot    <-- start
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  unchecked  <-- boundary, cur
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  pivot key  <-- end, pivot
  Pointers:
    start    = 0x2024 -> [1] "l7"
    end      = 0x206c -> [3] "l42"
    pivot    = 0x206c -> [3] "l42"
    boundary = 0x2048 -> [2] "l68"
    cur      = 0x2048 -> [2] "l68"
  get_value(cur) < get_value(pivot): 250 < 300 (distance)  ->  true: swap_lines(boundary, cur), then boundary++
  swap_lines(boundary, cur) with boundary == cur == 0x2048: the cell is swapped with itself, nothing changes.
  boundary++ -> 0x206c [3]
  Memory after this step:
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  < pivot    <-- start
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  < pivot    <-- boundary, cur
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  pivot key  <-- end, pivot
  Array: [l19 50, l7 120, l68 250, l42 300]

  cur reached pivot (0x206c), so cur < pivot is false: the loop ends.
  Final swap: swap_lines(boundary, pivot) with boundary == pivot == 0x206c:
  every key was smaller, so the pivot is already in place (swapped with itself).
  Memory after the final swap:
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  < pivot    <-- start
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  < pivot  
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  pivot key  <-- end, pivot, boundary
  Array: [l19 50, l7 120, l68 250, l42 300]
  partition returns p = boundary = 0x206c [3].
  [3] "l42" is now in its final place.
  Check p > start: 0x206c > 0x2024 is true, so the left call runs: bus_quick_sort(start = 0x2024, p - 1 = 0x2048).

=== Call 3 (depth 3): bus_quick_sort(start = 0x2024 [1], end = 0x2048 [2]) ===
  Slice: [1]..[2], 2 elements.
  Check start >= end: 0x2024 >= 0x2048 is false, so partition(start, end) runs.
  pivot = end = 0x2048 [2] "l68" (distance 250)
  boundary = start = 0x2024 [1]
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  unchecked  <-- start, boundary
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  pivot key  <-- end, pivot
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  (outside) [final]

--- Step 6 (call 3, depth 3): compare cur with the pivot ---
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  unchecked  <-- start, boundary, cur
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  pivot key  <-- end, pivot
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  (outside) [final]
  Pointers:
    start    = 0x2024 -> [1] "l7"
    end      = 0x2048 -> [2] "l68"
    pivot    = 0x2048 -> [2] "l68"
    boundary = 0x2024 -> [1] "l7"
    cur      = 0x2024 -> [1] "l7"
  get_value(cur) < get_value(pivot): 120 < 250 (distance)  ->  true: swap_lines(boundary, cur), then boundary++
  swap_lines(boundary, cur) with boundary == cur == 0x2024: the cell is swapped with itself, nothing changes.
  boundary++ -> 0x2048 [2]
  Memory after this step:
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  < pivot    <-- start, boundary, cur
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  pivot key  <-- end, pivot
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  (outside) [final]
  Array: [l19 50, l7 120, l68 250, l42 300]

  cur reached pivot (0x2048), so cur < pivot is false: the loop ends.
  Final swap: swap_lines(boundary, pivot) with boundary == pivot == 0x2048:
  every key was smaller, so the pivot is already in place (swapped with itself).
  Memory after the final swap:
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20  (outside) [final]
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15  < pivot    <-- start
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15  pivot key  <-- end, pivot, boundary
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20  (outside) [final]
  Array: [l19 50, l7 120, l68 250, l42 300]
  partition returns p = boundary = 0x2048 [2].
  [2] "l68" is now in its final place.
  Check p > start: 0x2048 > 0x2024 is true, so the left call runs: bus_quick_sort(start = 0x2024, p - 1 = 0x2024).

=== Call 4 (depth 4): bus_quick_sort(start = 0x2024 [1], end = 0x2024 [1]) ===
  Slice: [1]..[1], 1 element.
  Check start >= end: 0x2024 >= 0x2024 is true: one element, already in place. Return.
  [1] "l7" is in its final place.

  [back in call 3, depth 3] Right call, always made: bus_quick_sort(p + 1 = 0x206c [3], end = 0x2048 [2]).

=== Call 5 (depth 4): bus_quick_sort(start = 0x206c [3], end = 0x2048 [2]) ===
  Slice: empty (start is after end).
  Check start >= end: 0x206c >= 0x2048 is true: empty slice, nothing to sort. Return.

  [back in call 2, depth 2] Right call, always made: bus_quick_sort(p + 1 = 0x2090 (one past the array), end = 0x206c [3]).

=== Call 6 (depth 3): bus_quick_sort(start = 0x2090 (one past the array), end = 0x206c [3]) ===
  Slice: empty (start is after end).
  Check start >= end: 0x2090 >= 0x206c is true: empty slice, nothing to sort. Return.

  All calls have returned: the sort ends.

=== Final array ===
  [0] 0x2000 (+  0)  l19   dist=  50 dur= 10 freq=20 [final]  <-- start
  [1] 0x2024 (+ 36)  l7    dist= 120 dur= 25 freq=15 [final]
  [2] 0x2048 (+ 72)  l68   dist= 250 dur= 40 freq=15 [final]
  [3] 0x206c (+108)  l42   dist= 300 dur= 40 freq=20 [final]  <-- end
[l19 50, l7 120, l68 250, l42 300]
Comparisons: 6, swaps: 6 (of which with itself: 5), calls: 6, deepest call: depth 4
```

## Other checks run for B.7

All run on 2026-11-16 with `-Wall -Wextra -Werror -std=c99`.

| Check | Result |
|---|---|
| `make visualizer` and `make all` | Built with no warnings |
| Bubble sort unchanged | `visualize bubble --fake-base 0x1000 --no-color` before and after B.7: `diff` empty |
| Quick sort against the B.6 hand trace | `make viz-demo-quick`: the same `p` in every call ([1], [2], [3]), the same 4 swaps and arrays, 7 comparisons, 5 calls, deepest call at depth 4 |
| Final order against the real Ex2 | 6 input files (mixed, all-equal keys, sorted, reversed, 20 lines, 1 line) × 4 keys (distance, duration, frequency, name): the visualizer's final array equals `build/sort_lines` in **24 of 24** runs. The all-equal file shows Ex2's instability (`d, a, b, c`) in both |
| Bad input | Bad name, each number out of range, a 20-digit number, `10abc`, 3 or 5 fields, a 21-character name, 0 or 21 lines, missing lines, empty file, a 200-character line, a NUL byte: each gives `file:line: message` and exit 1. A Windows `\r\n` file is accepted |
| Bad arguments | `quick` with no key, `quick name`, a bad or overflowing `--fake-base`, `--file` without a sort, a missing file, no sort with stdin not a terminal: each prints an error or usage and exits 1 |

**Not checked yet (B.8):** step-by-step comparison of the mirror with the real `partition()`, the address tests, and runs under AddressSanitizer and UBSan.
