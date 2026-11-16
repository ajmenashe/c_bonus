# A.15: Code review of Part A, old Ex2 code vs new code

- Date: 2026-11-16
- Who: Albert
- Agent: Claude Code
- What A.15 asks for (PDF p.9): a code review of all the new code, separating the old C code from the new, with special attention to security vulnerabilities.
- Nothing was changed in the repo by this review. N1 and N2 were reported to Avi (`binding/` is his folder); `ex2/` is frozen.

**Summary:** no memory-corruption vulnerability is reachable through the binding, and an AddressSanitizer + UBSan build of the old C code stayed clean. The real problems are denial of service (a crash or a hang), and one is new: the binding's 10,000-line limit doesn't prevent a crash in every case. Every finding marked *verified* was run, not just read.

| | Files | Owner |
|---|---|---|
| Old (Ex2, frozen) | `ex2/sort_bus_lines.c/.h`, `ex2/test_bus_lines.c/.h`, `ex2/main.c` | Avi |
| New | `binding/bus_module.py`, `binding/demo.py`, `binding/module.mk` | Avi |
| New | `tests/test_bus_module.py` | Albert |

## Old Ex2 code

**Done well:** every `printf` has a fixed format string (no format-string attack); `%20[^,]` can't overflow `name[21]`; `malloc` is checked and `free` is called on every path; `p - 1` is guarded and all pointer arithmetic stays inside the array; `sort_lines` built with ASan/UBSan stayed clean on every input tried.

| # | Severity | Finding |
|---|---|---|
| E1 | Medium (crash) | Quicksort recursion is as deep as the input is long on sorted or equal-key input (last element as pivot), and `sort_lines` has no limit on n. *Verified:* 20,000 equal-distance lines segfault it with a 256 KB stack (exit 139). At about 65 bytes per level, about 130,000 lines would crash the default 8 MB stack (estimate, not run). Also O(n²) time. |
| E2 | Low | An over-long input line is read as two lines (64-byte `fgets` buffer). *Verified:* one typed 71-character line with n = 2 produced two bus lines, `a,5,10,1` and `b,7,10,2`. |
| E3 | Low | Text after the numbers is accepted. *Verified:* `abc,5,10,1junk`. |
| E4 | Low | Numbers too big for an `int` are undefined behaviour in `sscanf("%d")`. glibc happened to give an out-of-range value that the range check rejected. `strtol` is the safe way. |
| E5 | Low | `malloc(n * sizeof(BusLine))` would overflow on a 32-bit system for very large n. Safe on 64-bit: *verified* that `n = 2147483647` fails cleanly (exit 1). |
| E6 | Bug | `sort_lines test` always exits 0: `run_tests` returns 1 without looking at the results. |
| E7 | Bug | `is_equal` compares names only, and duplicate names can hide a missing line. *Verified:* `is_equal([a, b], [a, a])` → `True`. Also O(n²). |
| E8 | Quality | Bubble sort has no early exit (always O(n²)); `get_value`'s `default` silently sorts by distance. |

## New code: `binding/`

**Done well:** loaded by absolute path (no `LD_LIBRARY_PATH` hijack); names capped at 20 bytes so the NUL always fits; `bool` rejected; values range-checked for a C `int`; 0 or 1 lines never reach C; `end` computed correctly; the input is never modified; the `ctypes` layout matches C (*verified*: 36 bytes, offsets `[0, 24, 28, 32]` on both sides).

| # | Severity | Finding |
|---|---|---|
| N1 | Medium (crash) | `MAX_LINES = 10,000` doesn't guarantee there's no stack overflow; it depends on the calling thread's stack. *Verified:* 10,000 equal-key lines are fine in 2 MB and 1 MB threads but crash the whole Python process with a 512 KB stack; bisecting, the crash starts at about 8,100 lines. A segfault can't be caught with `try/except`. The Linux main thread (8 MB) is safe. Possible fix: run `bus_quick_sort` in a worker thread with a fixed large stack, or document the limit. |
| N2 | Low (hang) | `is_equal` has no size limit and runs O(n·m) in C, which Ctrl-C can't interrupt. *Verified:* 5,000 lines 0.08 s, 10,000 lines 0.31 s, 20,000 lines 1.20 s (quadratic; about 2 minutes for 200,000, extrapolated). Fix: apply `MAX_LINES` to it too. |
| N3 | Info | The duplicate-name false positive (E7) passes straight through; `CONTRACT.md` only says "names only". |
| N4 | Info | A lone surrogate in a name (`"\ud800"`) raises `UnicodeEncodeError`: a `ValueError` subclass, so the contract holds, but the message is unclear. |
| N5 | Info | No load-time check that the struct layout matches C (the router has one). It matches today. |
| N6 | Info | `libbus.so` is built without `-O2` / `-D_FORTIFY_SOURCE=2`. |

## New code: `tests/test_bus_module.py`

- T1: `sys.path.insert(0, binding/)` affects the whole pytest run; a file in `binding/` could shadow a standard-library module. Loading the module by path would avoid it.
- T2: `ex2_order()` in `viz_helpers.py` ignores `sort_lines`' exit code and doesn't close its input file. Fails safe: a crash shows up as a mismatch.
- T3, missing tests: the struct layout (36 bytes), the duplicate-name `is_equal` case, N1 and N2.

## How it was checked

Commands run in the cloud container's scratchpad (nothing written to the repo):

- `gcc -std=c99 -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-sanitize-recover=all ex2/*.c` and the E1–E5 inputs piped into it.
- `ulimit -s 256` and `build/sort_lines distance` on 20,000 equal lines (E1).
- `threading.stack_size()` at 2048/1024/512/256 KB with `bm.quick_sort` on 10,000 equal-key lines, then a bisection at 512 KB (N1).
- `time.perf_counter()` around `bm.is_equal` at 5,000/10,000/20,000 lines (N2).
- A small C program printing `sizeof`/`offsetof` for `BusLine` vs `ctypes.sizeof` (N5).
