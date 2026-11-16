# Plan: B.7, the quick-sort visualizer, user input and menu

Owner: Albert (`visualizer/`). Branch: `claude/determined-archimedes-uex45y`. Approved 2026-11-16.
Source: C Bonus instructions, Part B, B.7 (p.12). Builds on [part-b-visualizer.md](part-b-visualizer.md), B.4's code and the B.5/B.6 docs.

## Goal

Extend the visualizer, in separate C files and without changing `ex2/`, to quick sort: show how `start`, `end`, `pivot`, `boundary`, `cur` and `p` move, which addresses they point to at each step, and run it at least once on user input.

## Decisions (approved by Albert)

1. **Name rules for user input are Ex2's:** 1–20 characters, lowercase letters and digits only. The built-in examples keep their capitalised names, since they aren't user input. Any accepted input file also works with `build/sort_lines`.
2. **A bad line in a file or pipe stops the run** with `file:line: message` and exit code 1. Typing lines in the menu re-prompts like Ex2.
3. **At most 20 lines** (`VIZ_MAX_LINES`): more makes the diagrams unreadable, and it keeps the recursion shallow.

## Files (all in `visualizer/`)

| File | Change |
|---|---|
| `viz_events.h` | New events `CALL_BEGIN`, `CALL_BASE`, `PARTITION_BEGIN`, `PARTITION_END`, `RECURSE`, `SKIP_LEFT`; new fields `algo`, `depth`, `key_a`, `key_b`, `key_name`, `swap_kind`. `COMPARE` and `SWAP` are reused |
| `viz_sorts.c/.h` | `viz_partition` and `viz_quick_sort`: line-by-line mirrors of Ex2 (same names, strict `<`, `p > start` guard, recursion), plus a mirror of the static `get_value`. Bubble sort unchanged |
| `viz_render.c/.h` | Quick-sort diagrams: call headers with depth, a region column (`< pivot`, `>= pivot`, `unchecked`, `pivot`, `(outside)`), the key comparison, swaps before/after, self-swaps, `p` marked final. A pointer one past the array is never dereferenced |
| `viz_input.c/.h` | New. Ex2's input format from a file or stdin; byte-by-byte line reader (length cap, NUL check); `strtol` with range checks instead of `sscanf("%d")`; the interactive menu |
| `viz_main.c` | `visualize [bubble \| quick <distance\|duration\|frequency>] [--file PATH \| --file -] [--fake-base ADDR] [--no-color]`. No input flag: built-in example (B.4's array for bubble, B.6's for quick). No sort given on a terminal: menu |
| `Makefile` | Add `viz_input.c` |
| `module.mk` | Add `viz-demo-quick` |

`ex2/` and the top-level `Makefile` aren't touched.

## Checks

1. `make visualizer`: no warnings under `-Wall -Wextra -Werror -std=c99`.
2. Bubble regression: `viz-demo` output before and after is identical (`diff`).
3. `visualize quick distance --fake-base 0x1000` matches the B.6 hand trace.
4. Same input file through `build/sort_lines` and the visualizer gives the same final order, for every key.
5. One full run on typed user input through the menu, saved in `docs/part-b/b7-user-run.md`.
6. Bad input (bad name, out of range, too many lines, missing file, overlong line) gives a clear error and exit 1, no crash.

Differential tests, address tests and ASan/UBSan are B.8 and not claimed here.

## Commits (local; no push without asking)

1. Events and quick-sort mirror. 2. Renderer. 3. Input, menu, CLI, make targets. 4. User-run doc and `AI_LOG.md`.
