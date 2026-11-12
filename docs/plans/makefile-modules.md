# Plan: per-folder `module.mk` files, and keeping agents out of the top-level `Makefile`

Owner: shared (`Makefile`, `CLAUDE.md`, `.claude/` are reviewed by all three; `binding/` is Avi's, `visualizer/` is Albert's).
Branch: `makefile-modules`.
Status: **proposed, waiting for Avi and Eitan to agree.** No build files change until they do.

## Why

PR #6 (Part B) conflicted with PR #7 (Part A) in the top-level `Makefile`. Both branches rewrote the same `.PHONY` and `all:` lines to add their own targets. Git can't merge two different edits to the same lines, so the PR was blocked until someone combined them by hand.

Nobody's code was wrong: the `Makefile` is set up so that adding any part means editing those two lines. The next part (`router/`, `planner/`, ...) would hit the same conflict.

**The fix:** each folder registers its own targets in a small `module.mk`, and the top-level `Makefile` includes them all. Adding a part then means adding a file in your own folder, so two branches never edit the same lines.

## Part 1: Restructure the build

### Step 0: Agree first
`Makefile`, `CLAUDE.md` and `.claude/` are shared, and `binding/` is Avi's folder. Nothing is written until Avi and Eitan agree in the group chat.

### Step 1: Baseline
Before changing anything, save the output of `make -n all` and `make -n clean` (they print the commands without running them) so the result can be compared afterwards.

### Step 2: Slim the top-level `Makefile`
Keep only what everyone shares:
- the variables: `CC`, `CFLAGS`, `PYTHON`, `BUILD_DIR`
- the Ex2 `sort_lines` rule. It stays here because `ex2/` can't be edited, so it can't have a `module.mk`.
- `test` (pytest), `demo` (placeholder) and `clean`
- the collector:

```make
ALL_TARGETS := $(BUILD_DIR)/sort_lines
PHONY       :=
CLEAN_FILES := $(BUILD_DIR)

include $(sort $(wildcard */module.mk))

.DEFAULT_GOAL := all
.PHONY: all test demo clean $(PHONY)
all: $(ALL_TARGETS)
clean:
	$(RM) -r $(CLEAN_FILES)
```

- `include` must come before the `all:` line, because `make` reads `$(ALL_TARGETS)` at that point.
- `.DEFAULT_GOAL := all` keeps a plain `make` building everything; otherwise the first rule in an included file (e.g. `binding`) becomes the default.
- `$(sort ...)` makes the include order the same on every machine.

### Step 3: `binding/module.mk` (Avi's folder)
Gets the `libbus.so` rule and the `binding` target, plus:

```make
ALL_TARGETS += binding/libbus.so
PHONY       += binding
CLEAN_FILES += binding/libbus.so
```

Avi writes this file or approves it in the PR.

### Step 4: `visualizer/module.mk` (Albert's folder)
Gets the `visualizer` and `viz-demo` targets, which still call `$(MAKE) -C visualizer`, so `visualizer/Makefile` stays as it is and `cd visualizer && make` keeps working.

```make
ALL_TARGETS += visualizer
PHONY       += visualizer viz-demo
```

### Rules for any `module.mk`
- Paths are relative to the repo root (`visualizer/...`, not `...`), because the file is pasted into the top-level `Makefile`.
- Use `+=` on the shared lists (`ALL_TARGETS`, `PHONY`, `CLEAN_FILES`). Never use `=` or `:=` on them, because that wipes the other folders' entries.
- Prefix your own variables with the folder name (`VIZ_SRC`, `BINDING_LIB`) so they don't clash with someone else's.

### Step 5: Check it behaves exactly as before
- Compare `make -n all` and `make -n clean` with the step 1 baseline: same commands, possibly in a different order.
- Run `make clean && make all && make test && make viz-demo` and show the output.
- `binding/libbus.so` is built by `make all` and removed by `make clean`.
- Still warning-free with `-Wall -Wextra -Werror -std=c99`.
- Push only when asked. Open a PR with all three as reviewers and check that CI is green.

### Step 6: Docs
- Header comment in `Makefile`: how to add a part.
- `CLAUDE.md` Commands section.
- A line in `AI_LOG.md`.

## Part 2: Keep agents out of the top-level `Makefile`

These go in the same PR, as the **last** commit, because (b) would also block Part 1.

### (a) A rule in `CLAUDE.md` (hard rule 10)
> **Don't edit the top-level `Makefile`.** Add build rules in your folder's `module.mk` (create one if missing). If a change really needs the top-level `Makefile` (flags, `test`, `clean`), stop and ask; all three have to agree, and a person makes that edit.

### (b) A block in `.claude/settings.json`
Add `"Edit(/Makefile)"` to `deny`, next to `Edit(/ex2/**)`. The leading `/` means the file at the repo root, so it blocks only the top-level `Makefile`, not `visualizer/Makefile` or any `module.mk`. Edit rules cover all of Claude's file-editing tools. Personal settings can't override a team deny, so a future top-level change is made by a person, as the rule says.

### (c) Write down the gap
Like the `ex2/` block, this doesn't catch shell edits (`sed -i Makefile`, `echo >> Makefile`). Add that to "Known limits" in `CLAUDE.md`.

### (d) Human safety net (optional, done on GitHub)
CODEOWNERS already lists all three for `/Makefile`. Turning on branch protection for `main` with "Require review from Code Owners" means no `Makefile` change, from an agent or a person, merges without an owner's approval. A repo admin turns this on in the GitHub settings.

## Files touched

| File | Owner | Change |
|---|---|---|
| `Makefile` | shared | slimmed down, with the include collector |
| `binding/module.mk` | Avi | new |
| `visualizer/module.mk` | Albert | new |
| `CLAUDE.md` | shared | rule 10, Commands, Known limits |
| `.claude/settings.json` | shared | `Edit(/Makefile)` deny |
| `AI_LOG.md` | shared | log line |
| `docs/plans/makefile-modules.md` | shared | this plan |

`ex2/` isn't touched, and nothing needs installing.
