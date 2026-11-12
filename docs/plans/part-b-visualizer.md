# Plan: Part B, the pointer and memory visualizer

Owner: `visualizer/`, `tests/` (see `.github/CODEOWNERS`). Branch: `claude/stoic-clarke-7gss4c`.
Source: C Bonus instructions, Part B (B.1–B.11), pp. 9–13.

## Decisions (agreed 2026-11-11)

- **Mirror tracer.** `visualizer/` reimplements Ex2's two sorts line for line, with the same loop structure and variable names, and runs them on a real `BusLine` array. Tests prove the mirror matches the real `ex2/` functions. `ex2/` is never edited. Reasons: `swap_lines` and `get_value` are `static`, and `main.c`'s parser is `static` next to `main()`, so we can't hook into the real code.
- **Input:** Use CLI arguments when they're given; otherwise show an interactive menu. Read Ex2's input format from stdin or `--file`.
- **Event design now:** The mirror sends events to a sink callback. The text renderer and the test collector are sinks today. A `--json` sink is a later, optional step, and isn't part of `CONTRACT.md` unless Eitan wants to use it.
- **ANSI colours:** Only when `isatty(stdout)` is true and neither `--no-color` nor `NO_COLOR` is set.
- **Transcripts:** Save the B.1–B.3 (and B.5, B.9) exchanges in `docs/part-b/`, each with our check against the real code.
- **pytest in CI:** Add `pip install pytest` to `.github/workflows/ci.yml`. Approved by Albert.

## Facts about our Ex2 code that the PDF's examples get wrong

- `end` points **at** the last element (`main.c`: `lines + n - 1`), not one past it.
- Bubble sort has no `i`/`j`. It uses `last` (counts down from `end`) and `cur`/`cur + 1`, and swaps when `strcmp(...) > 0`.
- The swap helper is `swap_lines` (static), not `swap_buses`.
- Quick sort is a Lomuto partition: `pivot = end`, `boundary = start`, and `cur` runs from `start` up to the pivot. It returns `p`, then recurses on `[start, p-1]` (only if `p > start`) and on `[p+1, end]`.
- The element stride is `sizeof(BusLine)`, expected to be 36 bytes (`char[21]` + 3 bytes of padding + 3 ints). The PDF uses 0x1C on p.12 and 0x40 on p.10. To be checked with a real build.

## Files

### `visualizer/`
| File | Role |
|---|---|
| `viz_events.h` | Event types (`SORT_BEGIN`, `OUTER_STEP`, `COMPARE`, `SWAP`, `PARTITION_BEGIN`, `PARTITION_END`, `RECURSE`, `SORT_END`), the event struct (named pointers, comparison result, swapped cells) and the sink callback type |
| `viz_sorts.c/.h` | `viz_bubble_sort`, `viz_quick_sort`, `viz_partition`: line-by-line mirrors of Ex2 that send events. `end` inclusive |
| `viz_render.c/.h` | Text memory diagrams: index, address, byte offset, cell contents, pointer arrows, comparison, swap, array after the swap. Colours as above |
| `viz_input.c/.h` | Reads Ex2's format from stdin or `--file`, with the same validation as Ex2; the interactive menu |
| `viz_main.c` | CLI: `visualize [bubble \| quick <distance\|duration\|frequency>] [--file F] [--fake-base 0x1000] [--no-color]` |
| `Makefile` | Builds `build/visualizer/visualize` and the test binaries; `asan` target (`-fsanitize=address,undefined`) |
| `README.md` | Usage and a sample run |

Addresses: the real heap addresses by default. With `--fake-base`, show `base + index * sizeof(BusLine)`, which is deterministic for tests and docs.

### `tests/`
- `tests/c/test_viz_mirror.c`: differential tests on fixed random seeds and edge cases (n = 1, n = 2, duplicate keys and names, already sorted, reversed, every sort key).
  - The final arrays must be byte-identical to Ex2's `bus_bubble_sort` / `bus_quick_sort`, and Ex2's `is_sorted_by_*` and `is_equal` must pass.
  - At every `PARTITION_BEGIN`, call the real `partition()` on a copy of the slice and compare its pivot and resulting slice with the mirror's `PARTITION_END`.
  - Bubble sort: exactly n(n−1)/2 comparisons; a swap happens if and only if `strcmp > 0`.
- `tests/c/test_viz_addresses.c`: every pointer equals `start + index * sizeof(BusLine)`; `start` and `end` stay the same for the whole run; `(cur + 1) - cur` is `sizeof(BusLine)` bytes; with `--fake-base`, displayed addresses map one-to-one onto the real ones.
- `tests/test_visualizer_cli.py` (pytest): golden output for `Dan, Alice, Charlie` with `--fake-base 0x1000 --no-color`; no ANSI codes when piped; the menu path through stdin; bad input gives errors and the right exit codes.

### Shared files (mention in the PR)
- Top-level `Makefile`: `all` also builds the visualizer, `test` also runs the C tests, and a new `viz-demo` target is added. Each is a one-line delegation to `visualizer/Makefile`.
- `.github/workflows/ci.yml`: install pytest.
- `AI_LOG.md`: one line per session.

### `docs/part-b/`
`b1-pointers.md`, `b2-memory-layout.md`, `b3-manual-simulation.md`, `b5-quicksort-mapping.md`, `b9-code-review.md`. Each holds the prompt, the answer, and "checked against the real code: what was wrong".

## Steps
1. **B.1–B.3:** prompts, answers based on the real code, transcripts saved.
2. **B.4:** events, the bubble-sort mirror and the renderer. Check `sizeof(BusLine)`.
3. **B.5–B.6:** map out the quick-sort pointers and do a hand trace.
4. **B.7:** quick-sort mirror, input, menu, CLI. Demo one full run on real user input.
5. **B.8:** C tests, pytest CLI tests, ASan/UBSan run.
6. **B.9–B.11:** code review (security: parsing, buffer sizes, overflow in `n * sizeof`, `--fake-base` parsing), improvements with all tests re-run each time, then the walk through the project's files and tests.
7. **Later:** `--json` sink.

Commit after each step. No push without asking.

## Verification (show commands and output)
- `make all`: no warnings under `-Wall -Wextra -Werror -std=c99`.
- `make test`, then `make -C visualizer asan`.
- `git diff --stat origin/main -- ex2/` is empty.
