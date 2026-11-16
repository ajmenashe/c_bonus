# Plan: top-level README.md

Approved by Avi on 2026-11-16 ("write the whole README in final form"). Branch: `avi/readme`.

## Goal

One README for judges that explains Parts A, B and C, how to build and test them, the
algorithms, how Ex2 is used, how we know it works, its limits, and how we used AI safely.

## Sourcing rules

1. **Avi's parts** (`ex2/`, `binding/`, `router/`, `planner/build_data.py`, `planner/router*.py`,
   `data/`, the Fibonacci warm-up): every fact comes from a file in the repo (code, `CONTRACT.md`,
   `docs/plans/*.md`, `AI_LOG.md`, git history, the screenshots in `docs/images/`), or stated by Avi. Nothing guessed.
2. **Albert's parts** (Part B B4–B8, the brute-force checker and networkx comparison tests,
   property checks, CI and its badge, the map in `planner/`, the C-vs-Python speed comparison):
   written as finished, per the team plan and `CONTRACT.md`, but
   - no invented numbers, results or file names: visible placeholders such as
     **TODO(Albert): CI badge** or **TODO(Albert): speed-up**;
   - every sentence about his work that no repo file backs yet ends with
     `<!-- VERIFY(Albert) -->`.
3. Things nobody has done yet (video, prompt-injection experiment) are `TODO`.

## Corrections carried over from the outline review

- Real test counts from `docs/images/tests.png` and AI_LOG: heap 10,079; graph 289; Dijkstra 5,867;
  API 589; pytest 16.
- Screenshots moved with `git mv` to `docs/images/`: `demo.png` (router demo), `tests.png`
  (`make router-test`), `guardrail-ex2.png` (ex2/ block), `guardrail-makefile.png` (Makefile block).
- Data source (stated by Avi): stops, stop order, times and coordinates read from Google Maps
  transit routes on 15 Nov 2026 with Claude in Chrome, spot-checked by Avi. Line 19's
  20-minute frequency is an estimate (Known limits).
- Team line names only Avi and Albert.
- AI catch (a): the agent invented a bus network when asked for header-only input files.
- No valgrind claim (no run is recorded). Memory evidence is ASan/UBSan/LSan and allocation-failure injection.
- `make test` and `make demo` described as they are today; Avi's tests run through the
  `router-*` targets.
- Fibonacci warm-up described as being in `fib/`.
- Ex2 report totals worked out from `data/input/lines_input.csv` (lr3: 7 min each way, under
  Ex2's 10-minute minimum); not re-run with `make data`.

## Files

| File | Change |
|---|---|
| `docs/plans/readme.md` | this plan |
| `README.md` | full rewrite (was a 3-line stub) |
| `AI_LOG.md` | one line |
| `Images/*.png` → `docs/images/*.png` | moved and renamed with `git mv` |

Not touched: `ex2/`, `Makefile`, `CONTRACT.md`, any code.

## Before submitting

`grep -nE 'VERIFY\(Albert\)|TODO|<[A-Za-z][A-Za-z0-9 ._-]*>' README.md` must come back empty: the
`<!-- -->` markers are invisible on GitHub, so an unverified claim would look final to judges.
