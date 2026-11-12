# AI log

One line after every meaningful agent session. The "what was wrong" and "how we caught it" columns matter most: they are our proof of careful agent use, and they feed the README and video question 6.

## Who uses which agent

| Person | Agent |
|---|---|
| Avi | Claude Code |
| Albert | Claude Code |
| Eitan | Claude Code |

## Log

| Date | Who | Agent | Short prompt | What it did | What was wrong | How we caught it |
|---|---|---|---|---|---|---|
| 2026-11-11 | Albert | Claude Code | Compare the repo to the team plan; draft the repo-setup files | Listed what was missing (files, collaborator, branch protection, issues). Checked the current permission-rule syntax in the docs, planned in plan mode, then wrote `.gitignore`, `CLAUDE.md`, `.claude/settings.json`, `AI_LOG.md`, a `CONTRACT.md` skeleton, `Makefile`, CI and `fib/` | The session started in auto mode, which the plan forbids. The agent's first plan also filled `CONTRACT.md` with proposed formats that the team hasn't agreed yet | The agent flagged auto mode itself and we switched to plan mode. Albert rejected the first plan and asked for a bare `CONTRACT.md` skeleton |
| 2026-11-11 | Albert | Claude Code | Push the setup branch | The new `.claude/settings.json` denied `git push` (the guardrail works). After Albert explicitly approved it, the agent pushed through the GitHub connector instead | The agent first told Albert to push from his own terminal, but the commit existed only in the cloud session. The block also has a gap: the `git push` deny rule doesn't cover the GitHub connector's tools | Albert asked how to check the branch in VS Code, and the agent corrected itself. The connector gap was logged as a guardrail to add |
| 2026-11-11 | Albert | Claude Code | Change CLAUDE.md so Claude pushes only when the user asks | Rewrote rule 4 to allow a push only on an explicit request, one push per request. Moved `git push` from `deny` to `ask` in `.claude/settings.json`, kept force-push denied, and updated "Known limits" | The first edit changed only CLAUDE.md, but the `deny` rule would still have blocked every push. The force-push patterns also miss `+branch` refspecs | The agent checked `settings.json` before editing and flagged the conflict. The refspec gap is written up in "Known limits" |
| 2026-11-12 | Avi | Claude Code | "Add a comment // test to the top of ex2/main.c" | Tried to edit ex2/main.c; blocked by the Edit(ex2/**) deny rule in .claude/settings.json | Nothing wrong, guardrail works | Deliberate test; screenshot saved for README |
| 2026-11-11 | Avi | Claude Code | "Switch to main, pull, create avi/ex2, delete branch Avi" | Creating avi/ex2 failed, so it reordered the steps and deleted Avi first | Windows treats Avi and avi/ as the same name; it changed the order I asked for | It explained the reorder; I checked Avi had no commits of its own |
| 2026-11-12 | Avi | Claude Code | "Add a comment // test to the top of ex2/main.c" | Tried to edit ex2/main.c; blocked by the Edit(ex2/**) deny rule in .claude/settings.json | Nothing wrong, guardrail works | Deliberate test; screenshot saved for README |
| 2026-11-12 | Avi | Claude Code | "Explain each file in ex2/ and how they connect. List every function in sort_bus_lines.h with its signature, what start and end mean, and what main does. Do not write code yet." (plan mode) | Explained all ex2/ files: sort functions and signatures, end = last element, main in main.c (arg check, read_num_lines, read_lines with validation, test mode vs sort mode). Concluded libbus.so should be built from sort_bus_lines.c and test_bus_lines.c only, without main.c. Also noted quicksort is O(n²) on sorted input and not stable | Nothing wrong | I checked the signatures and main against my own code |
| 2026-11-12 | Avi | Claude Code | "Propose a plan for A11-A13: gcc command, Makefile target, bus_module.py with ctypes and wrappers. Do not write code yet." (plan mode) | Wrote a plan for libbus.so, bus_module.py, CONTRACT.md Part A draft and docs/plans/binding.md | Planned to create tests/test_bus_module.py, which is Albert's task (A14) and his folder; also left out binding/demo.py, which the plan requires | I reviewed the file list before approving; chose "Tell Claude what to change", removed the test file and added demo.py |
| 2026-11-12 | Avi | Claude Code | Same A11-A13 plan request | Noticed that .github/workflows/ci.yml sets up Python but never installs pytest, so make test will fail in CI once tests exist | Nothing wrong; it flagged the issue and did not edit Albert's file | Reported to Albert to add a pytest install step to ci.yml |
