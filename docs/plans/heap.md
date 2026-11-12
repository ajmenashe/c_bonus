# Plan: router/ binary min-heap for Dijkstra (heap.h, heap.c, test_heap.c, module.mk)

## Context
Part C needs Dijkstra in `router/` (Avi's folder per CODEOWNERS). Dijkstra needs a priority queue. This plan adds an array-based binary min-heap of `(cost, state)` items, used with **lazy deletion**: there's no decrease-key. Dijkstra pushes a new item whenever a state's cost improves, and when it pops an item whose cost is worse than the state's current best, it skips it. The heap therefore allows the same state many times. The skip check belongs to Dijkstra, not the heap.

Branch: `avi/heap` (from current `main`). Nothing in `ex2/`, the top-level `Makefile`, `tests/` or `CONTRACT.md` changes. The heap is internal to `router/`, so it isn't part of the "Part C: router C API" in `CONTRACT.md` (still TBD).

**module.mk status:** `CLAUDE.md` has no module.mk rule yet. The scheme is only proposed on `origin/makefile-modules` (`docs/plans/makefile-modules.md`). `router/module.mk` follows that proposal's rules: paths relative to the repo root, `+=` on `ALL_TARGETS` / `PHONY` / `CLEAN_FILES`, and variables prefixed `ROUTER_`. Until the collector is merged, the top-level `Makefile` won't include it, so we build it with `make -f Makefile -f router/module.mk ...` (no Makefile edit). After the merge: `git fetch` and `git merge origin/main` on `avi/heap`, then plain `make router-test` works.

## Files (all new)

### 1. `router/heap.h`
```c
typedef struct HeapItem { int cost; int state; } HeapItem;
typedef struct MinHeap MinHeap;              /* opaque */

typedef enum HeapStatus {
    HEAP_OK = 0,
    HEAP_ERR_NULL,      /* a required pointer argument was NULL */
    HEAP_ERR_NOMEM,     /* malloc/realloc failed; heap unchanged */
    HEAP_ERR_EMPTY,     /* pop on an empty heap */
    HEAP_ERR_OVERFLOW   /* capacity would overflow size_t */
} HeapStatus;

HeapStatus heap_create(size_t initial_capacity, MinHeap **out);   /* 0 -> default 16 */
void       heap_free(MinHeap *heap);                              /* NULL is a no-op */
HeapStatus heap_push(MinHeap *heap, int cost, int state);
HeapStatus heap_pop_min(MinHeap *heap, HeapItem *out);
int        heap_is_empty(const MinHeap *heap);                    /* NULL -> 1 */
size_t     heap_size(const MinHeap *heap);                        /* NULL -> 0 */
```
- The header comment explains lazy deletion and the Dijkstra skip pattern: `if (item.cost > dist[item.state]) continue;`.
- `is_empty` and `size` can't fail except on NULL, which they treat as an empty heap. This keeps `while (!heap_is_empty(h))` simple. `free` returns nothing, like `free()`.

### 2. `router/heap.c`
- `struct MinHeap { HeapItem *items; size_t size; size_t capacity; };`
- **create:** sets `*out = NULL` first; on any malloc failure frees what it got and returns `HEAP_ERR_NOMEM`. It never leaves a half-built heap.
- **push:** when `size == capacity`, grows by doubling. Before multiplying it checks `capacity > SIZE_MAX / 2 / sizeof(HeapItem)` and returns `HEAP_ERR_OVERFLOW` if so. It `realloc`s into a **temporary** pointer, so on failure the old array and the heap stay valid (`HEAP_ERR_NOMEM`). Then it appends and sifts up.
- **pop_min:** returns `HEAP_ERR_EMPTY` on an empty heap without touching `*out`. Otherwise it copies the root into `*out`, moves the last item to the root and sifts down. The array never shrinks.
- **Ordering:** `less(a, b)` = `a.cost < b.cost`, or equal cost and `a.state < b.state`. It uses only comparisons, never subtraction, so `INT_MIN`/`INT_MAX` can't overflow. The state tie-break makes pop order deterministic, so routes and tests are reproducible.
- sift up and sift down are `static` and iterative (no recursion). Indexes are `size_t`; the children of `i` are `2i+1` and `2i+2`, which can't overflow given the capacity bound.
- The heap accepts negative costs (it's a generic heap). Dijkstra rejects negative edge costs itself.
- Includes only `<stdlib.h>`, `<stdint.h>` (`SIZE_MAX`) and `<stddef.h>`. C99, no extensions.

### 3. `router/test_heap.c` (standalone; `main` returns 0 only if all checks pass)
A small `CHECK(cond)` macro prints file, line and the expression on failure and counts failures. Cases:
1. **Empty heap:** create, `is_empty == 1`, `size == 0`, `pop` returns `HEAP_ERR_EMPTY` and leaves `out` unchanged, free.
2. **Basic order:** push 5 known items, pop all, the costs come out ascending.
3. **Growth:** create with capacity 1, push 10,000 items with a fixed-seed LCG (no `rand()`, same on every machine). Pop all; costs are non-decreasing and the count is 10,000. This exercises `realloc` about 14 times.
4. **Lazy deletion:** push `(5,s1)`, `(3,s1)`, `(4,s2)`. A mini-Dijkstra loop with a `dist[]` array checks that the stale `(5,s1)` is popped last and skipped.
5. **Ties:** same cost, states 3,1,2 → popped as 1,2,3.
6. **Extremes:** `INT_MIN`, `INT_MAX`, 0 and -1 come out in order.
7. **Random against a reference:** 20,000 random push/pop operations, compared with a naive array where the minimum is found by linear scan. Every popped item must match exactly; deterministic thanks to the tie-break.
8. **NULL handling:** `heap_create(0, NULL)`, `heap_push(NULL, ...)`, `heap_pop_min(NULL, &it)` and `heap_pop_min(h, NULL)` return `HEAP_ERR_NULL`. `heap_free(NULL)` doesn't crash. `heap_size(NULL) == 0` and `heap_is_empty(NULL) == 1`.

Not covered: real `malloc`/`realloc` failure (would need an allocation hook in `heap.c`; left out to keep the code simple). The NOMEM path is only reviewed by reading the code.

### 4. `router/module.mk`
```make
# router/: heap (more engines later). Included by the top-level Makefile;
# paths are relative to the repo root.
ROUTER_BUILD     := $(BUILD_DIR)/router
ROUTER_HEAP_SRC  := router/heap.c
ROUTER_HEAP_HDR  := router/heap.h
ROUTER_TEST_HEAP := $(ROUTER_BUILD)/test_heap

ALL_TARGETS += $(ROUTER_TEST_HEAP)
PHONY       += router-test
# No CLEAN_FILES entry: everything is under build/, which clean already removes.

$(ROUTER_TEST_HEAP): router/test_heap.c $(ROUTER_HEAP_SRC) $(ROUTER_HEAP_HDR) | $(ROUTER_BUILD)
	$(CC) $(CFLAGS) router/test_heap.c $(ROUTER_HEAP_SRC) -o $@

$(ROUTER_BUILD):
	mkdir -p $@

router-test: $(ROUTER_TEST_HEAP)
	./$(ROUTER_TEST_HEAP)
```
- Uses the shared `CC` and `CFLAGS` (`-Wall -Wextra -Werror -std=c99`) from the top-level Makefile, with no private copy of the flags.
- `ALL_TARGETS +=` means CI's `make all` compiles the test warning-free once the collector is merged. **Running** it in CI needs `make test` to call `router-test`. That's the top-level Makefile/CI (shared, Albert's), so it's left as a note for Albert and not changed here.

### 5. Docs
- `docs/plans/heap.md`: this plan once it's approved (rule 2).
- `AI_LOG.md`: one line after the session (rule 9).

## Verification (in WSL, like the binding)
1. `wsl make -f Makefile -f router/module.mk router-test`: builds warning-free with `-Werror` and prints the test results. Exit code 0 means every check passed. The output is shown, not summarised.
2. `wsl make -f Makefile -f router/module.mk router-test CFLAGS="-Wall -Wextra -Werror -std=c99 -g -fsanitize=address,undefined"`: the same run with AddressSanitizer and UBSan (built into gcc, nothing to install) to catch leaks, out-of-bounds access and signed overflow.
3. `wsl make all` still works unchanged (module.mk not yet included), and `git diff main -- ex2/ Makefile` is empty.
4. Nothing is committed or pushed until you ask.
