# Plan: A.14, tests for the Part A binding

Approved by Albert on 2026-11-16.

## Goal

Prove that `binding/bus_module.py` (Avi's ctypes binding to Ex2's C sorts) gives
the same result as the original Ex2 program, loses no data, keeps every promise
in `CONTRACT.md` Part A, and can't be made to pass bad memory to C.

## Files

| File | Action | Why |
|---|---|---|
| `tests/test_bus_module.py` | new | The A.14 tests |
| `docs/plans/a14-tests.md` | new | This plan (CLAUDE.md rule 2) |
| `AI_LOG.md` | one row | CLAUDE.md rule 9 |

No `conftest.py`: `tests/` already holds the Part B tests, and a conftest would
apply to them too. The test file adds `binding/` to `sys.path` itself and
reuses `SORT_LINES` and `ex2_order()` from `tests/viz_helpers.py` to run the
real `build/sort_lines`.

Not touched: `binding/`, `ex2/`, the top-level `Makefile`, `CONTRACT.md`. If a
test finds a binding bug, it is reported to Avi, not fixed here.

## Tests

1. **Same output as the original program.** For each mode (`name`, `distance`,
   `duration`, `frequency`) the binding's order equals `build/sort_lines`
   exactly: a fixed list; sorted, reversed and all-equal-key lists; seeded
   random lists of Ex2-valid lines.
2. **Properties.** Every sort result is sorted by the C checker and by an
   independent Python pairwise check, and is a permutation of the input on all
   four fields (`Counter`, because Ex2's `is_equal` compares names only). No
   `sorted()`.
3. **Contract behaviour.** Input unchanged; new list of tuples returned; any
   iterable accepted; negative numbers accepted (the binding doesn't apply
   Ex2's input rules).
4. **Edge cases.** 0, 1 and 2 lines for every function; `partition([])` raises
   `ValueError`; the pivot index is right.
5. **MAX_LINES.** 10,000 already-sorted lines sort with both sorts; 10,001
   raises `ValueError`; `partition` and `is_sorted` accept more.
6. **Input checks at their boundaries**, through every public function: name 20
   vs 21 bytes, `"é"` x10 vs x11, NUL, non-`str` name, `bool`, `float`, wrong
   tuple shape, `INT_MAX`/`INT_MAX+1`, `INT_MIN`/`INT_MIN-1`, bad keys.
7. **C checkers.** `is_sorted` is `False` on unsorted input per key; `is_equal`
   true/false cases, plus one test that documents the names-only limit.
8. **Name-sort quirks (Ex2 behaviour, documented, not endorsed):** byte order,
   so `"10" < "9" < "B" < "a" < "é"`.
9. **Missing library:** a copy of `bus_module.py` without `libbus.so` raises
   `ImportError` naming `make binding` (run in a subprocess).

## Verification

```
make all && make test
python3 -m pytest tests/test_bus_module.py -v
git diff --stat main -- ex2/ binding/ Makefile     # must be empty
```
