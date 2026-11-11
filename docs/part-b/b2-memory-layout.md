# B.2: The example array in memory

- Date: 2026-11-11
- Who: Albert
- Agent: Claude Code
- Code explained: `ex2/sort_bus_lines.h` and `ex2/sort_bus_lines.c`, read only and not modified

## Prompt

> Use a small example array of BusLine objects with the names ["Dan", "Alice", "Charlie"]. Show how this array can be viewed as consecutive cells in memory. Use fake example addresses such as 0x1000, 0x1040, 0x1080. Explain why curr + 1 points to the next BusLine object, not necessarily to the next byte.

(This is the PDF's B.2 prompt, p.10, with `j + 1` changed to `curr + 1`. The variable in our code is `cur`.)

## Checking the struct size first

Before drawing anything, the agent compiled a small program against the real header (`build/sizeof_check.c`, `-Wall -Wextra -Werror -std=c99`, gcc 13.3, x86_64):

```
sizeof(BusLine)   = 36
offset name       = 0
offset distance   = 24
offset duration   = 28
offset frequency  = 32
&a[1] - &a[0]     = 1 elements, 36 bytes
(void*)a == (void*)a[0].name : 1
```

So one `BusLine` is **36 bytes (0x24)**, not 64 (0x40). **The prompt's example addresses (0x1000, 0x1040, 0x1080) would be wrong for our struct**, so the diagrams below use a 0x24 stride.

## Answer

### The example data

The names come from the prompt. The other fields are made-up values that pass Ex2's validation (distance 0–1000, duration 10–100, frequency 1–50).

```c
BusLine lines[3] = {
    {"dan",     12, 15, 5},
    {"alice",    7, 12, 3},
    {"charlie", 20, 23, 8},
};
BusLine *start = lines;          /* 0x1000 */
BusLine *end   = lines + 3 - 1;  /* 0x1048, the LAST element (Ex2 style) */
```

Note: Ex2's `main.c` only accepts lowercase letters and digits in names (`is_valid_name`), so real input would be `dan`, `alice`, `charlie`. The capitals in the diagrams are just for readability. `strcmp` gives the same order either way here, because all three names have the same case.

### The array as consecutive cells (fake base 0x1000)

```
 address  index  byte offset   contents                                  pointers
 ───────  ─────  ───────────   ───────────────────────────────────────   ───────────────
 0x1000   [0]    +0            Dan      dist=12  dur=15  freq=5          <-- start
 0x1024   [1]    +36           Alice    dist=7   dur=12  freq=3
 0x1048   [2]    +72           Charlie  dist=20  dur=23  freq=8          <-- end (last element)
 0x106C          +108          (not part of the array; never accessed)
```

The three cells sit back to back with no gaps between them. Arrays in C are always laid out this way.

### Inside one cell (36 bytes)

```
 0x1000                                                      0x1024
 │ name[21]                │pad│ distance │ duration │ frequency │
 │ D a n \0 . . . . . . .  │ 3 │  4 bytes │  4 bytes │  4 bytes  │
 +0                    +20  +21 +24        +28        +32         +36
```

- `name` is 21 bytes (`NAME_LEN`), at offsets 0–20.
- The compiler adds **3 bytes of padding** (21–23) so that `distance` starts at offset 24. An `int` must sit at an address that is a multiple of 4.
- 21 + 3 + 4 + 4 + 4 = **36**. That's why `sizeof(BusLine)` is 36 and not 33.
- `name` is at offset 0, so `&lines[0]` and `lines[0].name` are the same address (confirmed by the check program).

### Why `cur + 1` points to the next `BusLine`, not the next byte

In C, pointer arithmetic is **scaled by the size of the type pointed to**:

```
cur + k  ==  (address in cur) + k * sizeof(*cur)
```

- `cur` has type `BusLine *`, so `cur + 1` = address + 1 × 36. From `0x1000` that is `0x1024`, the start of `lines[1]` ("Alice").
- If you wanted the *next byte*, you'd need a `char *`: `(char *) cur + 1` = `0x1001`. That's inside Dan's name (the letter `a`), not a `BusLine` at all.
- `lines[k]` is defined as `*(lines + k)`, so indexing and pointer arithmetic are the same operation.
- Subtraction works the same way in reverse: `end - start` = (0x1048 − 0x1000) / 36 = 72 / 36 = **2 elements**, not 72.

```
            cur          cur + 1        cur + 2
             │              │              │
             ▼              ▼              ▼
 bytes:  0x1000 ...... 0x1024 ...... 0x1048 ...... 0x106C
         └── 36 B ──┘  └── 36 B ──┘  └── 36 B ──┘
         (char*)cur + 1 = 0x1001  ← next byte: in the middle of "Dan"
```

That's what the title means by "not necessarily the next byte": it's only the next byte when `sizeof(*cur)` is 1, as with a `char *`.

## Checked against the real code: what was wrong

1. **The prompt's addresses (0x1000 / 0x1040 / 0x1080) assume a 64-byte struct.** Our `BusLine` is 36 bytes, measured with a real build. Using the prompt's addresses would have drawn gaps that don't exist. The visualizer will use `sizeof(BusLine)`.
2. **The PDF's p.12 sample (stride 0x1C = 28) is wrong for our struct as well.** Its sample data also has Alice with `dur=9`, which Ex2's validation would reject (duration must be 10–100).
3. **`end` is drawn on the last element (0x1048), not one past it (0x106C)**, matching how `main.c` calls the sorts.
4. The padding (3 bytes) and the 36-byte size depend on the platform: x86_64 with gcc. That's why the visualizer must compute the stride with `sizeof`, not hard-code 36.
