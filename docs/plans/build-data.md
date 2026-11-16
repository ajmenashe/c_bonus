# Plan: planner/build_data.py (input CSVs to stops.csv and segments.csv)

## Context
Part C needs `data/stops.csv` and `data/segments.csv`. Avi collects the network by hand in `data/input/stops_input.csv` (`name,lat,lon`) and `data/input/lines_input.csv` (`line,direction,frequency_min,seq,stop,minute`). This plan adds a standard-library-only Python script that turns those into the two contract files, plus a `make data` target.

Branch: `avi/data-input`. The formats come from the **draft** Part C section of `CONTRACT.md` on `avi/contract` (`50b168e`, not yet agreed and not merged here; on this branch those sections still say TBD). If Albert changes the contract in review, the script changes with it.

Not touched: `data/input/` (hand-edited), the top-level `Makefile`, `ex2/`, `tests/` (Albert's), `CONTRACT.md`. `planner/` and `data/` are listed under Eitan in CODEOWNERS; Eitan has left, so the PR says Avi is taking them over.

## Files (all new)

### 1. `planner/build_data.py`
- `build_data.py [--input DIR] [--output DIR]`, defaults `data/input` and `data`, found from the script's location so it runs from any directory.
- **Reading:** UTF-8 (a leading BOM is accepted), plain split on `,` with no quoting. CRLF, a missing final newline and trailing blank lines are accepted. A wrong header, a blank line in the middle, a wrong field count or any `"` is rejected.
- **Checks on `stops_input.csv`:** name 1 to 64 bytes, printable ASCII, no `,` `"` `'`; lat/lon match `-?[0-9]+(\.[0-9]+)?` and lie in -90..90 / -180..180 (the original text is copied to the output); no duplicate names; 2 to 10,000 stops.
- **Checks on `lines_input.csv`:**
  - unknown stop name
  - `seq` not 1..n in order within a (line, direction)
  - minutes going down
  - the same stop twice in a row
  - `frequency_min` changing within a (line, direction)
  - line name outside `a-z0-9` or longer than 20 bytes
  - direction not 0/1; integers not digits only; `frequency_min` outside 1..1440
  - a hop with `distance_m` above 100,000 or `duration_s` above 7,200
  - rows of one (line, direction) not next to each other (contract contiguity)
  - a (line, direction) with fewer than 2 stops
  - total segments outside 1..100,000
- Every error is printed to stderr as `file:line: message`, all of them, not just the first. Any error means exit 1 and no file is written.
- **Building:** `stop_id` = row order (0..N-1). `duration_s` = minute difference x 60, or 30 when two consecutive stops share a minute. `distance_m` = haversine with R = 6,371,000 m, rounded half-up (`floor(x + 0.5)`, not Python's half-to-even `round`); the docstring says it is shorter than the road distance.
- **Never writing a rejected file:** the rendered output text is parsed again by a separate contract checker (headers, ranges, ids, from != to, frequency per direction, contiguity, chaining). Only if that passes are both files written to temp files in the output folder and moved into place with `os.replace`. A failure there is an internal error (exit 2).
- **Ex2 report** (stdout, per (line, direction)): total km, total minutes, frequency, and `OK` or `FLAG: <reason>`, checking the exact sums against 0..1,000,000 m, 600..6,000 s and frequency 1..50. Flags don't change the exit code.

### 2. `planner/module.mk`
```make
PHONY       += data
data:
	$(PYTHON) planner/build_data.py
```
Not added to `ALL_TARGETS`: `make all` builds C only. Not in `CLEAN_FILES` either: the two output files are committed shared data (the map, the C loader and the tests read them), so `make clean` must not delete them.

## Verification (no tests/ changes)
- `make data` on the real input: writes both files and prints the Ex2 report.
- Copies of the input in a scratch folder, run with `--input`/`--output`: one good run (output checked against the draft contract, Ex2 report shown), then one broken copy per rejection rule, each showing the error and that no file was written.
