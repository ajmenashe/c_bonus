# B.6: A small quick-sort example in memory, traced by hand

- Date: 2026-11-16
- Who: Albert
- Agent: Claude Code
- Code traced: `bus_quick_sort` and `partition` in `ex2/sort_bus_lines.c` (lines 23–50), read only and not modified. The pointer meanings are explained in [B.5](b5-quicksort-mapping.md).

## Prompt

> Use a small example array of 5 BusLine objects: Dan 30, Alice 10, Charlie 40, Eve 50, Bob 20 (distance), at fake addresses starting at 0x1000 with stride sizeof(BusLine). Simulate my bus_quick_sort and partition by hand, sorting by distance. For each comparison show start, end, pivot, boundary, cur (address and index), the two keys, whether < holds, any swap, and the array after. For each call show p and which recursive calls happen. Use text-based tables only. Do not write code yet.

(Adapted from the PDF's B.2 and B.3 prompts, pp. 10–11, for B.6 on p.12. The PDF's bubble-sort example sorts by name; quick sort compares a number, so the keys were chosen to show a real swap, the `p > start` guard and the base cases.)

## The array in memory

`sizeof(BusLine)` = 36 bytes = `0x24`, so each cell starts `0x24` after the previous one. The addresses are **fake** (`0x1000 + index * 0x24`), as in B.2 and B.4. Only `name` and `distance` matter for this sort.

```
index  address  offset  name     distance
 [0]   0x1000     +0    Dan         30     <-- start
 [1]   0x1024    +36    Alice       10
 [2]   0x1048    +72    Charlie     40
 [3]   0x106C   +108    Eve         50
 [4]   0x1090   +144    Bob         20     <-- end  (inclusive: the last cell)
```

Call: `bus_quick_sort (lines, lines + 4, DISTANCE)`, so `start = 0x1000` and `end = 0x1090`.

## The recursion tree

```
call 1  [0..4]  start=0x1000 end=0x1090  -> partition, p = [1] 0x1024
 |- call 2  [0..0]  start=0x1000 end=0x1000  -> start >= end, return
 '- call 3  [2..4]  start=0x1048 end=0x1090  -> partition, p = [2] 0x1048
     |- (left call skipped: p > start is false, p == start)
     '- call 4  [3..4]  start=0x106C end=0x1090  -> partition, p = [3] 0x106C
         |- (left call skipped: p == start)
         '- call 5  [4..4]  start=0x1090 end=0x1090  -> start >= end, return
```

Five calls, three of them partition. Seven comparisons, four swaps, no self-swaps. The deepest call (call 5) is four levels down.

## Call 1: `bus_quick_sort([0]..[4])`

`start >= end`? `0x1000 >= 0x1090` is false, so `partition (0x1000, 0x1090, DISTANCE)` runs.

Set-up: `pivot = end = 0x1090` → Bob (**20**). `boundary = start = 0x1000` → [0].

| Step | `cur` | `boundary` | Compare `get_value(cur) < get_value(pivot)` | Result | Action | Array after |
|---|---|---|---|---|---|---|
| 1 | 0x1000 [0] Dan | 0x1000 [0] | 30 < 20 | false | none | [Dan 30, Alice 10, Charlie 40, Eve 50, Bob 20] |
| 2 | 0x1024 [1] Alice | 0x1000 [0] | 10 < 20 | **true** | `swap_lines(0x1000, 0x1024)`, then `boundary++` → 0x1024 [1] | [**Alice 10**, **Dan 30**, Charlie 40, Eve 50, Bob 20] |
| 3 | 0x1048 [2] Charlie | 0x1024 [1] | 40 < 20 | false | none | unchanged |
| 4 | 0x106C [3] Eve | 0x1024 [1] | 50 < 20 | false | none | unchanged |
| end | 0x1090 [4] | 0x1024 [1] | `cur < pivot`: 0x1090 < 0x1090 is false | loop ends | | |

`start` and `end` stay `0x1000` and `0x1090` for the whole call. `pivot` doesn't move either; only `cur` and `boundary` do.

**The swap in step 2:**

```
swap_lines(boundary = 0x1000, cur = 0x1024)   -- exchanges all 36 bytes of the two cells

          before                    after
0x1000 [0]  Dan     30    ->    Alice   10     <-- boundary (then boundary++ moves it to [1])
0x1024 [1]  Alice   10    ->    Dan     30     <-- cur
```

The pointers didn't move. The contents of the two cells did.

**The regions when the loop ends** (see B.5):

```
 [start, boundary) = [0]        Alice 10                    keys < 20
 [boundary, cur)   = [1]..[3]   Dan 30, Charlie 40, Eve 50  keys >= 20
 pivot             = [4]        Bob 20
```

**The final swap** puts the pivot between the two regions:

```
swap_lines(boundary = 0x1024, pivot = 0x1090)

          before                    after
0x1024 [1]  Dan     30    ->    Bob     20     <-- boundary, returned as p
0x1090 [4]  Bob     20    ->    Dan     30     <-- pivot (== end)

Array: [Alice 10, Bob 20, Charlie 40, Eve 50, Dan 30]
```

`partition` returns `boundary` = `0x1024`, so `p = [1]`. Bob(20) is now in its final place.

**Recursion:** `p - 1 = 0x1000` [0] and `p + 1 = 0x1048` [2].
- `p > start`? `0x1024 > 0x1000` is true, so **call 2** is `bus_quick_sort(0x1000, 0x1000)`.
- **Call 3** is `bus_quick_sort(0x1048, 0x1090)`, which always runs.

## Call 2: `bus_quick_sort([0]..[0])`

`start >= end`? `0x1000 >= 0x1000` is true: one element, already in place. Return.

## Call 3: `bus_quick_sort([2]..[4])`

`start = 0x1048`, `end = 0x1090`. `start >= end` is false, so `partition` runs on this slice only. Cells [0] and [1] aren't touched.

Set-up: `pivot = 0x1090` → Dan (**30**). `boundary = 0x1048` → [2].

| Step | `cur` | `boundary` | Compare | Result | Action | Array after |
|---|---|---|---|---|---|---|
| 1 | 0x1048 [2] Charlie | 0x1048 [2] | 40 < 30 | false | none | [Alice 10, Bob 20, Charlie 40, Eve 50, Dan 30] |
| 2 | 0x106C [3] Eve | 0x1048 [2] | 50 < 30 | false | none | unchanged |
| end | 0x1090 [4] | 0x1048 [2] | 0x1090 < 0x1090 is false | loop ends | | |

Nothing was smaller than the pivot, so `boundary` never moved. **Final swap:**

```
swap_lines(boundary = 0x1048, pivot = 0x1090)

0x1048 [2]  Charlie 40    ->    Dan     30     <-- boundary, returned as p
0x1090 [4]  Dan     30    ->    Charlie 40     <-- pivot

Array: [Alice 10, Bob 20, Dan 30, Eve 50, Charlie 40]
```

`p = 0x1048` [2], which is **equal to `start`**.

**Recursion:**
- `p > start`? `0x1048 > 0x1048` is false, so the left call is **skipped**. Without the guard it would compute `p - 1 = 0x1024`. Here that's still inside the array, but on a slice starting at `[0]` the same pointer would be `start - 1`, which is undefined behaviour (B.5, edge case 1).
- **Call 4** is `bus_quick_sort(p + 1 = 0x106C, 0x1090)`.

## Call 4: `bus_quick_sort([3]..[4])`

`start = 0x106C`, `end = 0x1090`. Set-up: `pivot = 0x1090` → Charlie (**40**). `boundary = 0x106C` → [3].

| Step | `cur` | `boundary` | Compare | Result | Action | Array after |
|---|---|---|---|---|---|---|
| 1 | 0x106C [3] Eve | 0x106C [3] | 50 < 40 | false | none | [Alice 10, Bob 20, Dan 30, Eve 50, Charlie 40] |
| end | 0x1090 [4] | 0x106C [3] | 0x1090 < 0x1090 is false | loop ends | | |

**Final swap:**

```
swap_lines(boundary = 0x106C, pivot = 0x1090)

0x106C [3]  Eve     50    ->    Charlie 40     <-- boundary, returned as p
0x1090 [4]  Charlie 40    ->    Eve     50     <-- pivot

Array: [Alice 10, Bob 20, Dan 30, Charlie 40, Eve 50]
```

`p = 0x106C` [3] `== start`, so the left call is skipped again. **Call 5** is `bus_quick_sort(p + 1 = 0x1090, 0x1090)`.

## Call 5: `bus_quick_sort([4]..[4])`

`start >= end`: `0x1090 >= 0x1090` is true. Return. All calls are finished.

## Result

```
[0] 0x1000  Alice    10
[1] 0x1024  Bob      20
[2] 0x1048  Dan      30
[3] 0x106C  Charlie  40
[4] 0x1090  Eve      50
```

Each partition fixed one cell for good: call 1 fixed [1] (Bob), call 3 fixed [2] (Dan), call 4 fixed [3] (Charlie). Cells [0] and [4] were left as one-element slices (calls 2 and 5).

### Summary of every pointer value

| Call | `start` | `end` = `pivot` | `boundary` values | `cur` values | `p` | Calls made |
|---|---|---|---|---|---|---|
| 1 | 0x1000 [0] | 0x1090 [4] Bob 20 | [0] → [1] | [0], [1], [2], [3] | 0x1024 [1] | left [0..0], right [2..4] |
| 2 | 0x1000 [0] | 0x1000 [0] (no partition) | — | — | — | none (`start >= end`) |
| 3 | 0x1048 [2] | 0x1090 [4] Dan 30 | [2] | [2], [3] | 0x1048 [2] | right [3..4] only |
| 4 | 0x106C [3] | 0x1090 [4] Charlie 40 | [3] | [3] | 0x106C [3] | right [4..4] only |
| 5 | 0x1090 [4] | 0x1090 [4] (no partition) | — | — | — | none (`start >= end`) |

Note that `end` is `0x1090` in every call that reaches cell [4]: the pivot is always the slice's **last** cell, and in this example the right slices all end at [4].

## Checked against the real code

`partition`'s loop can't be watched from outside `ex2/` (it has no hooks, and `get_value` and `swap_lines` are `static`). So a throwaway program (in the session scratchpad, not in the repo) called the **real** `partition()` on the same slices, in the same order as calls 1, 3 and 4 above, and printed `p` and the array after each one. It then ran the real `bus_quick_sort()` on a fresh copy:

```
$ gcc -Wall -Wextra -Werror -std=c99 -I ex2 b6_check.c ex2/sort_bus_lines.c -o b6_check && ./b6_check
sizeof(BusLine) = 36
start: [0]Dan(30) [1]Alice(10) [2]Charlie(40) [3]Eve(50) [4]Bob(20)
partition [0..4] -> p = [1], fake addr 0x1024
  array: [0]Alice(10) [1]Bob(20) [2]Charlie(40) [3]Eve(50) [4]Dan(30)
partition [2..4] -> p = [2], fake addr 0x1048
  array: [0]Alice(10) [1]Bob(20) [2]Dan(30) [3]Eve(50) [4]Charlie(40)
partition [3..4] -> p = [3], fake addr 0x106C
  array: [0]Alice(10) [1]Bob(20) [2]Dan(30) [3]Charlie(40) [4]Eve(50)
real bus_quick_sort: [0]Alice(10) [1]Bob(20) [2]Dan(30) [3]Charlie(40) [4]Eve(50)
```

- `p` and the array after each of the three partitions match the trace exactly.
- The real `bus_quick_sort` gives the same final array.
- **Not checked by the program:** the individual steps *inside* each loop (each `cur`, each `boundary` value, the swap in step 2 of call 1). They were checked by reading the code, and the end state they lead to matches. B.8's tests will check every step automatically, by comparing the visualizer's mirror with the real `partition()`.

## Where the PDF's assumptions differ from our code

Same as B.5: no `i` / `j` (ours are `boundary` and `cur`), `end` is inclusive and is the pivot, and the pivot is always the slice's last cell. This trace adds one thing for the visualizer: **cells outside the current slice are never touched**, so the visualizer should show which slice is active (here [0..4], then [2..4], then [3..4]) and not just the whole array.

## What the agent got wrong

Nothing found: the trace was predicted while planning, and the program's output matched every `p` and every array. Shortcoming: the steps inside each loop are verified by reading only, as noted above.
