# B.3: Simulating `bus_bubble_sort` by hand

- Date: 2026-11-11
- Who: Albert
- Agent: Claude Code
- Code simulated: `bus_bubble_sort` in `ex2/sort_bus_lines.c`, read only and not modified
- No code was written for this step

## Prompt

> Simulate the bubble sort pointer movement manually on the array Dan, Alice, Charlie. For each comparison show curr, curr+1, start, end, last, the two names being compared, whether strcmp would trigger a swap. Use text-based tables only without writing any code.

(This is the PDF's B.3 prompt, p.10, adapted to our variable names. `i`, `j`, `j + 1` become `last`, `cur`, `cur + 1`.)

## Setup (from B.2)

- `sizeof(BusLine)` = 36 (0x24), measured. Fake base address 0x1000.
- `start = 0x1000`, the first element. `end = 0x1048`, the **last** element, as passed by `main.c` (`lines + n - 1`).
- Swap rule from the code: swap if `strcmp(cur->name, (cur + 1)->name) > 0`.
- `strcmp` compares character by character and decides at the first character that differs. Only the **sign** of its result is guaranteed, not the exact number.

| Address | Index | Before sorting |
|---|---|---|
| 0x1000 | [0] | Dan |
| 0x1024 | [1] | Alice |
| 0x1048 | [2] | Charlie |

## Answer: every loop check and comparison, in order

`start` = 0x1000 and `end` = 0x1048 never change. They're repeated in every row so each row can be read on its own.

| Step | Event | start | end | last | cur | cur + 1 | Compared | strcmp sign (first differing char) | Swap? | Array after this step |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | outer check: `last = end`; is `last > start`? 0x1048 > 0x1000, so yes, pass 1 starts | 0x1000 | 0x1048 | 0x1048 | – | – | – | – | – | [Dan, Alice, Charlie] |
| 2 | inner check: `cur = start`; is `cur < last`? 0x1000 < 0x1048, so yes | 0x1000 | 0x1048 | 0x1048 | 0x1000 | 0x1024 | – | – | – | [Dan, Alice, Charlie] |
| 3 | **comparison 1** | 0x1000 | 0x1048 | 0x1048 | 0x1000 [0] | 0x1024 [1] | "Dan" vs "Alice" | 'D' > 'A', so **> 0** | **YES**: `swap_lines(0x1000, 0x1024)` | [**Alice**, **Dan**, Charlie] |
| 4 | `cur++` (0x1000 + 36); is `cur < last`? 0x1024 < 0x1048, so yes | 0x1000 | 0x1048 | 0x1048 | 0x1024 | 0x1048 | – | – | – | [Alice, Dan, Charlie] |
| 5 | **comparison 2** | 0x1000 | 0x1048 | 0x1048 | 0x1024 [1] | 0x1048 [2] | "Dan" vs "Charlie" | 'D' > 'C', so **> 0** | **YES**: `swap_lines(0x1024, 0x1048)` | [Alice, **Charlie**, **Dan**] |
| 6 | `cur++`; is `cur < last`? 0x1048 < 0x1048, so **no**, pass 1 ends. "Dan" is now final at 0x1048 | 0x1000 | 0x1048 | 0x1048 | 0x1048 | (not evaluated) | – | – | – | [Alice, Charlie, **Dan**✔] |
| 7 | `last--` (0x1048 − 36); is `last > start`? 0x1024 > 0x1000, so yes, pass 2 starts | 0x1000 | 0x1048 | 0x1024 | – | – | – | – | – | [Alice, Charlie, Dan✔] |
| 8 | inner check: `cur = start`; is `cur < last`? 0x1000 < 0x1024, so yes | 0x1000 | 0x1048 | 0x1024 | 0x1000 | 0x1024 | – | – | – | [Alice, Charlie, Dan✔] |
| 9 | **comparison 3** | 0x1000 | 0x1048 | 0x1024 | 0x1000 [0] | 0x1024 [1] | "Alice" vs "Charlie" | 'A' < 'C', so **< 0** | **NO** | [Alice, Charlie, Dan✔] |
| 10 | `cur++`; is `cur < last`? 0x1024 < 0x1024, so **no**, pass 2 ends. "Charlie" is final at 0x1024 | 0x1000 | 0x1048 | 0x1024 | 0x1024 | (not evaluated) | – | – | – | [Alice, Charlie✔, Dan✔] |
| 11 | `last--`; is `last > start`? 0x1000 > 0x1000, so **no**, the outer loop ends | 0x1000 | 0x1048 | 0x1000 | – | – | – | – | – | [Alice✔, Charlie✔, Dan✔] |

**Final: [Alice, Charlie, Dan].** 3 comparisons, 2 swaps.

### Comparisons only (the table the prompt asked for)

| # | Pass | start | end | last | cur | cur + 1 | Names compared | Swap? |
|---|---|---|---|---|---|---|---|---|
| 1 | 1 | 0x1000 | 0x1048 | 0x1048 | 0x1000 | 0x1024 | Dan vs Alice | yes |
| 2 | 1 | 0x1000 | 0x1048 | 0x1048 | 0x1024 | 0x1048 | Dan vs Charlie | yes |
| 3 | 2 | 0x1000 | 0x1048 | 0x1024 | 0x1000 | 0x1024 | Alice vs Charlie | no |

### What a swap changes in memory

Comparison 1, `swap_lines(0x1000, 0x1024)`:

```
            before                         after
 0x1000 [0] │ Dan     12 15 5 │      0x1000 [0] │ Alice    7 12 3 │
 0x1024 [1] │ Alice    7 12 3 │  ->  0x1024 [1] │ Dan     12 15 5 │
 0x1048 [2] │ Charlie 20 23 8 │      0x1048 [2] │ Charlie 20 23 8 │
```

- All 36 bytes of each cell are copied: name, padding and the three ints, through the local `temp` in `swap_lines`.
- The **addresses don't move**. `cur` is still 0x1000 after the swap; only what's stored at 0x1000 changed. Dan now lives at 0x1024, and the next `cur++` lands on him again, which is why Dan "bubbles" right.

## Things to notice (checked against the code)

1. **There are n(n−1)/2 = 3 comparisons for n = 3.** Pass 1 does `last − start` = 2 comparisons; pass 2 does 1.
2. **`cur + 1` never goes past `end`.** The largest it gets is 0x1048 = `end`, in comparison 2. That's safe only because `end` is the last element, which is how Ex2 calls the function.
3. **When the inner loop stops (steps 6 and 10), `cur == last`.** `cur + 1` isn't evaluated then, so nothing is read past `last`.
4. **Pass 2 still compares even though the array was already sorted after pass 1.** Ex2's bubble sort has no "no swaps, stop early" flag. The visualizer must show this comparison too, to stay faithful to the code.
5. **Case doesn't change the result.** Ex2's real input must be lowercase (`dan`, `alice`, `charlie`), and the first-letter comparisons give the same signs.
6. **Differences from the PDF's sample (p.12):** it labels `end` as one past the last element (0x1054 in its numbering) and uses a 0x1C (28-byte) stride. Neither matches our code.
