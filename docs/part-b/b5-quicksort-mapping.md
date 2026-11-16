# B.5: Mapping the pointers in `bus_quick_sort` and `partition`

- Date: 2026-11-16
- Who: Albert
- Agent: Claude Code
- Code explained: `ex2/sort_bus_lines.c` (lines 23–50), read only and not modified

## Prompt

> Locate bus_quick_sort and partition in my project files. Before writing any visualization code, explain what start, end, pivot, boundary, cur and p represent in memory, how they relate to start and end, and how they move during the loop and the recursion. Do not modify the code.

(The PDF gives no exact prompt for B.5, p.12. It asks us to map the existing code with the agent: what each pointer means in memory, how it relates to `start` and `end`, and which pointers change along the loops, without asking for visual code yet. The PDF's example names are "pivot, start/end or i/j"; the mapping to our names is below.)

## The code being explained (quoted, unchanged)

```c
BusLine *partition (BusLine *start, BusLine *end, SortType sort_type)
{
    BusLine *pivot = end;
    BusLine *boundary = start;
    for (BusLine *cur = start; cur < pivot; cur++)
    {
        if (get_value (cur, sort_type) < get_value (pivot, sort_type))
        {
            swap_lines (boundary, cur);
            boundary++;
        }
    }
    swap_lines (boundary, pivot);
    return boundary;
}
void bus_quick_sort (BusLine *start, BusLine *end, SortType sort_type)
{
    if (start >= end)
    {
        return;
    }
    BusLine *p = partition (start, end, sort_type);
    if (p > start)
    {
        bus_quick_sort (start, p - 1, sort_type);
    }
    bus_quick_sort (p + 1, end, sort_type);
}
```

Called from `ex2/main.c` as `bus_quick_sort (lines, lines + n - 1, sort_type)`. `get_value` (also `static`) returns `distance`, `duration` or `frequency`, depending on `sort_type`.

## Answer

### The pointers

| Pointer | Function | Points to | Moves? | PDF / textbook name |
|---|---|---|---|---|
| `start` | both | the first cell of **this call's** slice | fixed within a call; each recursive call gets its own | `start` |
| `end` | both | the **last** cell of this call's slice (inclusive, safe to dereference) | fixed within a call | `end` (the PDF treats it as one past the last element) |
| `pivot` | `partition` | always `end`. The pivot's *key* is read through it on every comparison | never moves during the loop | `pivot` |
| `boundary` | `partition` | the first cell of the "≥ pivot" region. It's the cell the next smaller element is swapped into | moves right by one only after a swap | textbook Lomuto `i` is `boundary - 1` |
| `cur` | `partition` | the cell being compared with the pivot | moves right by one every iteration, from `start` to `pivot - 1` | `j` |
| `p` | `bus_quick_sort` | the pivot's **final** position (the value `partition` returns, which is the final `boundary`) | set once per call | — |
| `p - 1` | `bus_quick_sort` | `end` of the left recursive call | computed, never stored | — |
| `p + 1` | `bus_quick_sort` | `start` of the right recursive call | computed, never stored | — |

### The three regions during `partition`

At the top of every loop iteration, the slice `[start, end]` is split by `boundary` and `cur` into:

```
start          boundary          cur               pivot == end
  |  key < pivot  |  key >= pivot  |   not checked yet  | pivot |
  [start, boundary)  [boundary, cur)   [cur, pivot)        *pivot
```

- When `*cur` is smaller than the pivot, `swap_lines(boundary, cur)` moves it to the end of the "<" region, and `boundary++` grows that region by one cell.
- Otherwise only `cur++` happens, and the "≥" region grows by one cell.
- When `cur == pivot`, the loop stops: every cell before the pivot has been checked. `swap_lines(boundary, pivot)` then exchanges the first "≥" cell with the pivot. The pivot is now at `boundary`, every cell to its left is smaller, and every cell to its right is ≥. That's its final sorted position, so `partition` returns `boundary` and `bus_quick_sort` calls it `p`.

### Pointer arithmetic

- `boundary++`, `cur++`, `p - 1` and `p + 1` each move by **one element**, which is `sizeof(BusLine)` = **36 bytes** (confirmed below, and in B.4).
- `boundary - start` (pointer subtraction) counts *elements*: it's how many keys were smaller than the pivot. `p - start` is the size of the left recursive call's slice.
- `cur < pivot`, `p > start` and `start >= end` compare addresses. That's well defined because every pointer here stays inside the same array, or at most one past its end (see below).
- `get_value` takes a `const BusLine *` and returns an `int` copy of the key; it reads through the pointer, it doesn't move it.
- `swap_lines` copies whole 36-byte structs. **No pointer changes in a swap; the contents of two cells change.** The same rule as bubble sort (B.1).

### Edge cases the code handles

1. **`if (p > start)` protects `p - 1`.** When the pivot ends up first (`p == start`), `p - 1` would be `start - 1`, one *before* the array. Even computing that pointer is undefined behaviour in C, so the guard is needed, not just tidy.
2. **`p + 1` when `p == end`** is one past the slice. C allows computing (not dereferencing) a pointer one past the last element of an array. The right call then has `start > end`, and `start >= end` returns before anything is read. If the slice is the whole array, `p + 1` is exactly one past the array, which is still legal.
3. **Self-swaps.** When every element so far was smaller than the pivot, `boundary == cur`, and `swap_lines(boundary, cur)` swaps a cell with itself. The same happens with `swap_lines(boundary, pivot)` when the pivot is the largest key. Harmless, but the visualizer should show it as "swap with itself" and not as a real move.
4. **Slices of size 0 or 1** return immediately because `start >= end`.

### Equal keys, sorted input and recursion depth

- The comparison is strict `<`. Keys **equal** to the pivot stay in the "≥" region, to the right of `boundary`.
- If all keys are equal, no swap happens in the loop, `boundary` stays at `start`, and the pivot is swapped to the front: `p == start`. The left call is skipped and the right call has n − 1 elements.
- If the input is already sorted, every key is smaller than the pivot (the maximum), `boundary` reaches `end`, and `p == end`: the left call has n − 1 elements.
- In both cases the recursion goes about **n levels deep**, and the total work is O(n²). That's why Part A caps `quick_sort` at 10,000 lines.
- Quick sort isn't **stable**: with equal keys, the final swap can move the first element to the back (see the all-equal run below).

### The mapping to the PDF's names

The PDF's B.5–B.8 text says "pivot, start/end or i/j". Our code has `pivot`, `start`, `end`, plus `boundary` and `cur`, and no `i` or `j`. In textbook Lomuto, `i` is the last cell of the "<" region, which is `boundary - 1` here, and `j` is `cur`. The visualizer will use our names, as in B.4.

## Checked against the real code

A throwaway program (in the session scratchpad, not in the repo) called the **real** `partition()` and `bus_quick_sort()` from `ex2/sort_bus_lines.c`, sorting by `DISTANCE`, and printed `p - start`:

```
$ gcc -Wall -Wextra -Werror -std=c99 -I ex2 b5_check.c ex2/sort_bus_lines.c -o b5_check && ./b5_check
sizeof(BusLine) = 36
== mixed, pivot D(20) ==
  before: A(30) B(10) C(40) D(20)
  after : B(10) D(20) C(40) A(30)
  p - start = 1 elements = 36 bytes
== all equal keys ==
  before: A(5) B(5) C(5) D(5)
  after : D(5) B(5) C(5) A(5)
  p - start = 0 elements = 0 bytes
== already sorted (pivot is max) ==
  before: A(1) B(2) C(3) D(4)
  after : A(1) B(2) C(3) D(4)
  p - start = 3 elements = 108 bytes
== pivot is min ==
  before: A(4) B(3) C(2) D(1)
  after : D(1) B(3) C(2) A(4)
  p - start = 0 elements = 0 bytes
full bus_quick_sort: B(10) D(20) A(30) C(40)
```

What this confirms:

- **Mixed:** only `B(10)` is smaller than the pivot `D(20)`, so it's swapped into `[0]` and `boundary` moves to `[1]`. The final swap puts `D` at `[1]` and sends `A` to the old pivot cell `[3]`. `p - start = 1`.
- **All equal:** no swap in the loop, `p == start`. `A` ended up last, so the sort is unstable on equal keys.
- **Already sorted:** every swap is a self-swap, `p == end` (3 elements = 108 bytes = 3 × 36).
- **Pivot is minimum:** `p == start`, so the `p > start` guard skips the left call.
- `sizeof(BusLine)` is 36, as predicted in B.1 and measured in B.4.

## Where the PDF's assumptions differ from our code

1. **No `i` / `j`.** The PDF's names are a textbook convention. Ours are `boundary` (`i + 1`) and `cur` (`j`).
2. **`end` is inclusive** here too, and the pivot *is* `end`. A visualizer that draws `end` as "one past the last element" would put the pivot outside the array.
3. **The pivot is always the last element** of the current slice, not chosen at random or as a median.
4. **Recursion is part of the picture.** Each call has its own `start` and `end`, so the visualizer has to show which slice is active, not just the whole array.

## What the agent got wrong

Nothing found in this step: every prediction in the plan (the regions, `p == start` on equal keys, `p == end` on sorted input, the stride) matched the real code's output. The check was done *before* writing the explanation, instead of leaving a "to be confirmed" note as in B.1.
