# B.1: Pointer meaning in `bus_bubble_sort`

- Date: 2026-11-11
- Who: Albert
- Agent: Claude Code
- Code explained: `ex2/sort_bus_lines.c`, read only and not modified

## Prompt

> Start B.1: explain the pointers in bus_bubble_sort. Focus only on pointer meaning and pointer arithmetic. Do not rewrite or modify the bubble sort function.

(This is the PDF's B.1 prompt, p.10, adapted. The PDF also asks about `i`, `j` and `j + 1`. Our code has no such variables; the mapping is below.)

## The code being explained (quoted, unchanged)

```c
void bus_bubble_sort (BusLine *start, BusLine *end)
{
    for (BusLine *last = end; last > start; last--)
    {
        for (BusLine *cur = start; cur < last; cur++)
        {
            if (strcmp (cur->name, (cur + 1)->name) > 0)
            {
                swap_lines (cur, cur + 1);
            }
        }
    }
}
```

Called from `ex2/main.c` as `bus_bubble_sort (lines, lines + n - 1)`.

## Answer

### The pointers

| Pointer | Points to | Moves? | PDF name |
|---|---|---|---|
| `start` | element `[0]`, the first `BusLine` | never | `start` |
| `end` | element `[n-1]`, the **last** element. It is inclusive and safe to dereference | never | `end` (but the PDF treats it as one past the last element) |
| `last` | the right edge of the part that isn't sorted yet. Everything after `last` is already in its final place | moves left one element per outer pass | `i` |
| `cur` | the left cell of the pair being compared | moves right one element per comparison | `j` |
| `cur + 1` | the right cell of the pair. Computed each time, never stored | moves with `cur` | `j + 1` |

### Pointer arithmetic

- **`cur + 1` is the next element, not the next byte.** `cur` has type `BusLine *`, so `+ 1` advances by `sizeof(BusLine)` bytes. On a typical x86-64 build that's 36 bytes: `char name[21]` + 3 bytes of padding + 3 × `int` (4 bytes each). This is to be confirmed with a real build in B.4. If `cur` is `0x1000`, then `cur + 1` is `0x1024`, not `0x1001`.
- **`cur++` and `last--`** move one element forward or back in the same way: ± `sizeof(BusLine)` bytes.
- **`last - start`** (pointer subtraction) counts *elements*, not bytes. It's exactly the number of comparisons in that pass.
- **`last > start` and `cur < last`** compare addresses. That's well-defined here because all of them point into the same array.

### Why the loop bounds keep every access in the array

- The outer loop starts at `last = end` and runs while `last > start`. That gives `n - 1` passes, with `last` taking the values `end`, `end - 1`, …, `start + 1`.
- The inner loop runs while `cur < last`, so the largest value `cur` takes is `last - 1`. Then `cur + 1 <= last <= end`, so `(cur + 1)->name` never reads past the last element. This works only because `end` is **inclusive**. If `end` were one past the last element, the same loop would read outside the array.
- Total comparisons: (n−1) + (n−2) + … + 1 = n(n−1)/2.
- With `n = 1`: `last = end = start`, so `last > start` is false and nothing runs.
- `main.c` never calls the function with `n = 0`, because `read_num_lines` only accepts `n > 0`. If it did, `end` would be `start - 1`, which is undefined behaviour in C.

### `cur->name` and what a swap changes

- `cur->name` is the same as `(*cur).name`. It's a `char[21]` that decays to a `char *` pointing at its first character. `name` is the struct's **first member**, and C guarantees there's no padding before the first member. So `cur->name` and `cur` hold the **same address**, just with different types.
- `swap_lines(cur, cur + 1)` (a `static` function in the same file) copies the whole struct contents: `temp = *a; *a = *b; *b = temp;`. **The pointers don't change. The data moves.** Cell `0x1000` stays at `0x1000`; only the bus line stored there changes.
- This is the key point for the visualizer: memory cells are fixed boxes, the pointers are arrows that move between boxes, and swaps move contents between boxes.

### What one outer pass does

During a pass, the largest name (in `strcmp` order) in `[start, last]` "bubbles" right through repeated swaps and ends up in `*last`. Then `last--` shrinks the unsorted part, because that cell is now final.

## Checked against the real code: where the PDF's assumptions differ

1. **No `i` / `j`.** The PDF's prompt and sample output use `i`, `j`, `j + 1`. Our code uses `last`, `cur`, `cur + 1`.
2. **`end` is inclusive.** The PDF's sample (p.12) marks `end` as "one-past-last (do not dereference)". In our code `end` is the last element and *is* dereferenced, when `cur + 1 == end`. A visualizer copied from the sample would put `end` in the wrong place.
3. **The swap helper is `swap_lines`, not `swap_buses`** (the B.3 prompt on p.11 says `swap_buses`). It's `static`, so code outside `sort_bus_lines.c` can't call it.
4. **The stride.** The PDF's examples use 0x40 (p.10) or 0x1C (p.12) between elements. Our struct should be 36 bytes (0x24); to be confirmed in B.4. The visualizer will use `sizeof(BusLine)` and never a hard-coded number.
5. **The swap condition** is `strcmp(...) > 0`, so equal names are never swapped.
