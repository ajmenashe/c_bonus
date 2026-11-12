# Interface contract

**DRAFT, to be agreed at kickoff.** Nothing here is final until all three of us sign off.

This file defines the interfaces between our parts, so each of us can build against them at the same time. Code against this file; change it only with everyone's agreement (see the change log).

## Part A: Python binding API

**DRAFT proposed by Avi (2026-11-12), not yet agreed.** Implemented in `binding/bus_module.py`, which loads `binding/libbus.so` (`make binding`). Every sort and check runs in Ex2's C code; the binding never sorts in Python and has no Python fallback.

### `BusLine` structure

A line is a Python tuple `(name, distance, duration, frequency)`:

| Field | Python type | Limits enforced by the binding |
|---|---|---|
| `name` | `str` | UTF-8 encoded at most 20 bytes, no NUL character |
| `distance`, `duration`, `frequency` | `int` (not `bool`) | fits in a C `int` |

A line that breaks these raises `TypeError` (wrong type or shape) or `ValueError` (too long, out of range). The binding does not apply Ex2's input rules (a-z0-9 names, distance 0-1000, and so on); callers that need them check them.

Internally this maps to `ctypes` `BusLine` with fields `name: c_char * 21`, `distance`, `duration`, `frequency: c_int`, matching `struct BusLine` in `ex2/sort_bus_lines.h`.

### Functions

TBD

## Part C: data files

### `stops.csv`

TBD

### `routes.csv`

TBD

### `trips.csv`

TBD

### `footpaths.csv`

TBD

### `segments.csv`

TBD

## Part C: router C API

TBD

## Part C: query result format

TBD

## Change log

How a change gets agreed: TBD

| Date | Change | Agreed by |
|---|---|---|
