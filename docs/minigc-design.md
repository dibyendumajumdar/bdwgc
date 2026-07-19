# minigc: A Single-Threaded, On-Demand Conservative Mark-Sweep GC Extracted from bdwgc

Status: Phases A, B, and C (all four stages — the library is fully
arena-only and owns no arena at all) done, verified on Linux/x86_64;
Windows/macOS builds pending.
Author: Dibyendu Majumdar (with Claude)
Date: 2026-07-16

## 1. Goal

Produce a minimal garbage collector derived from bdwgc with exactly this
behavior:

- Conservative mark-and-sweep only. No incremental, generational, or
  concurrent collection.
- Single-threaded. The collector assumes all execution happens on one
  thread; there is no stop-the-world machinery because there is nothing
  to stop.
- Collection happens only on demand, i.e. when the user explicitly calls
  the collect function. Allocation never triggers a collection; the heap
  simply grows.
- Retained functionality: on collection, the GC scans machine registers,
  the main thread's stack, static data segments, and all live heap
  objects for anything that looks like a pointer, then reclaims all heap
  memory not reachable from those roots.
- Finalization (`GC_register_finalizer`, disappearing links) is retained,
  since a language runtime may sit on top.

Target platforms: Linux/x86_64, Windows/x64 (MSVC and MinGW), and
macOS/arm64 + x86_64.

## 2. Background: what is in the tree today

Upstream bdwgc is ~35k lines of C across ~30 source files. More than half
of it serves features outside our goal:

- Threading and world-stopping (~9k lines): `pthread_support.c`,
  `pthread_stop_world.c`, `pthread_start.c`, `win32_threads.c`,
  `darwin_stop_world.c`, `thread_local_alloc.c`, `specific.c`,
  `gc_dlopen.c`.
- Incremental/generational collection: virtual-dirty-bit (VDB)
  implementations threaded through `os_dep.c`, `alloc.c`, and `mark.c`.
- Optional subsystems: typed allocation (`typd_mlc.c`), gcj support
  (`gcj_mlc.c`), debug allocator (`dbg_mlc.c`), back-pointer graphs
  (`backgraph.c`), checksums (`checksums.c`), disclaim callbacks
  (`fnlz_mlc.c`).
- Portability to dozens of platforms: the bulk of `os_dep.c` (6.3k lines)
  and `gcconfig.h` (~5k lines).

The core single-threaded conservative mark-sweep collector is roughly 13
files. The code is already fully preprocessor-gated so that building
without `GC_THREADS` and with incremental collection disabled yields
precisely the collector we want — dead code remains in the sources but
not in the binary. This fact drives the two-phase plan.

## 3. File disposition

### Keep (core collector)

| File | Role |
|---|---|
| `alloc.c` | Collection driver: `GC_gcollect`, `GC_try_to_collect_inner`, heap expansion policy (`GC_collect_or_expand`) |
| `mark.c` | The marker: mark stack, `GC_mark_from`, conservative word scanning |
| `mark_rts.c` | Root set management: static roots, `GC_push_roots`, stack push |
| `reclaim.c` | The sweep: walks heap blocks, rebuilds free lists from unmarked objects |
| `allchblk.c` | Heap-block (hblk) level allocator |
| `new_hblk.c` | Builds object free lists inside fresh heap blocks |
| `headers.c` | Block header lookup — the "is this word a plausible object pointer?" test at the heart of conservative marking |
| `blacklst.c` | Blacklisting of false-pointer targets to reduce accidental retention |
| `malloc.c`, `mallocx.c` | Allocation entry points (`GC_malloc`, `GC_malloc_atomic`, `GC_realloc`, ...) |
| `misc.c` | `GC_init`, public API glue, environment handling (shrinks a great deal after extraction) |
| `mach_dep.c` | Spills callee-saved registers to the stack (via `setjmp`/builtins) before stack scanning |
| `os_dep.c` | OS memory acquisition (mmap/VirtualAlloc), stack-bottom discovery, static data segment discovery |
| `finalize.c` | Finalizers and disappearing links (kept per requirements) |
| `dyn_load.c` | Registers data segments of dynamic libraries as roots; needed on Windows/macOS setups where the main image is registered this way |
| `ptr_chck.c` | Optional pointer validity checks (`GC_is_visible`, ...); small, kept for now |

### Drop

| File(s) | Reason |
|---|---|
| `pthread_support.c`, `pthread_stop_world.c`, `pthread_start.c`, `win32_threads.c`, `darwin_stop_world.c` | Thread registration and stop-the-world |
| `thread_local_alloc.c`, `specific.c`, `gc_dlopen.c` | Thread-local free lists, TLS, dlopen interception |
| `typd_mlc.c`, `gcj_mlc.c` | Typed/gcj allocation |
| `dbg_mlc.c`, `backgraph.c`, `checksums.c` | Debug allocator and diagnostics |
| `fnlz_mlc.c` | Disclaim-based finalization variant (plain `finalize.c` suffices) |
| `cord/`, `extra/`, `tools/` | Unrelated extras |

## 4. Phase A — configuration-only baseline (no source edits)

Build a static library from the "keep" list above, compiled with:

- `GC_THREADS` **not** defined — locks become no-ops, stack scanning
  reduces to the single main stack (`GC_stackbottom` down to the current
  stack pointer), marking is single-threaded.
- `-DGC_DISABLE_INCREMENTAL` — removes incremental/generational
  collection and all VDB paths.
- `-DNO_DEBUGGING`, `-DDONT_USE_ATEXIT` — trims diagnostics and exit-time
  behavior.

Deliverables:

1. `minigc/CMakeLists.txt` — builds `libminigc_baseline` from the
   upstream sources in the parent directory, for all three target
   platforms.
2. `minigc/gc_ondemand.c` + `minigc/gc_ondemand.h` — a thin wrapper
   establishing on-demand-only semantics (see §6): `mgc_init()` calls
   `GC_INIT()` then `GC_disable()`; `mgc_collect()` wraps
   `GC_enable(); GC_gcollect(); GC_disable();`.
3. Test targets: upstream `tests/gctest.c` built single-threaded, plus
   `minigc/tests/ondemand_test.c` which allocates garbage, verifies the
   heap does not shrink until `mgc_collect()` is called, and verifies
   memory is reclaimed after (via `GC_get_free_bytes` /
   `GC_get_heap_size`).

Phase A produces a *verified behavioral baseline*: the exact collector we
want, built from unmodified upstream sources. Everything in Phase B is
checked against it.

## 5. Phase B — physical extraction into `minigc/src` (as executed)

A pruned source tree produced by mechanical transformation of the Phase A
file set, validated against the Phase A tests. Result: 15.7k lines of C
in `minigc/src` (from 23.4k in the same upstream files, 35k in the full
upstream tree) plus 9.3k lines of headers in `minigc/include`.

Tooling (vendored in `minigc/tools/`): `unifdef` 2.12 (Tony Finch,
BSD-licensed, single file) and `join_directives.py`, which joins
backslash-continued preprocessor directives onto one line — a semantic
no-op required because unifdef cannot evaluate multi-line directives and
bdwgc wraps long conditions. `tools/extract.sh` runs both.

Steps as executed:

1. **Copy** the Phase A sources plus required headers into
   `minigc/src` and `minigc/include`: public `gc.h`,
   `gc_config_macros.h`, `gc_version.h`, `gc_mark.h`, `gc_tiny_fl.h`,
   `gc_inline.h`, `javaxfc.h`; private `gc_priv.h`, `gc_pmark.h`,
   `gc_hdrs.h`, `gc_locks.h`, `gc_alloc_ptrs.h`, `gcconfig.h`,
   `dbg_mlc.h`.
2. **Feature `unifdef` pass** (`tools/extract.def`): threads, parallel
   mark, thread-local alloc, all VDB variants, gcj, disclaim, back
   pointers, checksums, debug headers, malloc redirection forced off;
   `GC_DISABLE_INCREMENTAL`, `NO_DEBUGGING`, `DONT_USE_ATEXIT` forced
   on. Platform selectors, `GC_ASSERTIONS`, and tuning macros left
   untouched.
3. **Platform `unifdef` pass** (`tools/platform.def`) instead of the
   originally planned handwritten `gcconfig.h`: every architecture
   except x86_64/aarch64 and every OS except Linux, Darwin, and Win32
   forced off; the selectors for the three targets stay conditional.
   `gcconfig.h` ~5000 → 1634 lines, `os_dep.c` 6291 → 2754,
   `dyn_load.c` 1634 → 1013. The mechanical approach was chosen because
   it is provable (step 5) where a rewrite is not.
4. **Semantic patch** — a single change (see §6): `GC_try_to_collect_inner`
   no longer consults `GC_dont_gc`, so explicit `GC_gcollect` works while
   automatic collection is disabled. `gc_locks.h` had already collapsed
   to no-ops via step 2; no further header surgery was needed.
5. **Verify** (Linux/x86_64): (a) `gcc -E -P` output of every extracted
   `.c` file is byte-identical to the corresponding upstream file under
   the same flags — the pruning provably removed only dead code; (b)
   `gctest` (upstream copy minus debug-allocator API calls, in
   `minigc/tests/gctest.c`) and `ondemand_test` pass against both the
   Phase A baseline and the extracted tree with identical heap numbers.
   Windows and macOS builds remain to be run on real machines; the
   `-E` equivalence check can be repeated there.

## 6. On-demand-only collection semantics

Upstream triggers a collection from the allocator when heap-growth
heuristics fire. Two mechanisms give us "collect only when asked":

- **Phase A (no source edits):** keep `GC_dont_gc` set via
  `GC_disable()`. All allocation-triggered collection paths check
  `GC_dont_gc` and fall through to heap expansion. Because
  `GC_try_to_collect_inner` *also* refuses to run while `GC_dont_gc` is
  set, an explicit collection must temporarily re-enable:
  `GC_enable(); GC_gcollect(); GC_disable();` — encapsulated in
  `mgc_collect()`.
- **Phase B (as executed — one-line source change):**
  `GC_try_to_collect_inner` no longer checks `GC_dont_gc`, so explicit
  `GC_gcollect` always collects; `mgc_collect()` needs no flag juggling.
  `GC_dont_gc` (via `GC_disable()` in `mgc_init`) remains the mechanism
  that stops allocation-triggered collection — it is upstream's purpose
  for that flag. The originally planned stronger patch (allocation can
  *never* collect, unconditionally) was tried and rejected: `gctest`
  depends on automatic collection and its heap-growth acceptance check
  fails without it. Keeping the behavior runtime-selected preserves the
  acceptance test and lets embedders choose either mode.

## 7. What is unchanged conceptually

The collection algorithm survives intact: on `mgc_collect()`, callee-saved
registers are spilled to the stack (`mach_dep.c`), the stack from
`GC_stackbottom` to the current stack pointer, all registered static data
segments, and (transitively) all marked heap objects are scanned word by
word; each word that maps to a valid heap block header and object offset
(`headers.c`) marks that object; the sweep (`reclaim.c`) then returns
every unmarked object to the free lists. Interior pointers are honored
per `GC_all_interior_pointers` (default on).

## 8. Phase C — arena contexts (explicit parameter threading)

Replace the collector's global state with an explicit arena (context)
object, so that every allocation belongs to an arena and multiple
independent GC heaps can coexist in one process (e.g. one per VM
instance):

```c
mgc_arena *mgc_arena_create(const mgc_arena_options *opts);
void      *mgc_alloc(mgc_arena *a, size_t size);
void      *mgc_alloc_atomic(mgc_arena *a, size_t size);
int        mgc_collect(mgc_arena *a);
void       mgc_arena_destroy(mgc_arena *a);
```

Phase C applies only to the Phase B tree. It is impossible under
Phase A's no-source-edit rule, and doing it before B would mean editing
35k lines instead of ~10k.

### 8.1 Chosen style: explicit parameter threading

Every internal function gains a `mgc_arena *` first parameter. No hidden
"current arena" global. This is the larger of the two options considered
(the alternative — a current-arena pointer swapped at API entry — was
rejected in favor of honest signatures and full reentrancy), estimated at
1–2 weeks of mostly mechanical work across all ~17 files of the Phase B
tree.

### 8.2 What makes this tractable

Most mutable collector state already lives in one global struct,
`GC_arrays` (`_GC_arrays` in `gc_priv.h`): heap section list, object free
lists, block free lists, mark stack, static roots, byte counters. All
accesses go through macros (`GC_heapsize` -> `GC_arrays._heapsize`, ...),
so redefining those macros to `a->_heapsize` converts hundreds of sites
mechanically once the parameter exists in scope.

The remaining work is sweeping the scattered file-level globals into the
arena struct. Known stragglers to audit: `GC_gc_no`, `GC_dont_gc`,
`GC_stackbottom`, `GC_obj_kinds[]` / `GC_n_kinds`, the header top index
and header cache (`gc_hdrs.h`), finalizer and disappearing-link hash
tables (static in `finalize.c`), blacklists (`blacklst.c`), mark-state
variables in `mark.c`, and allocation tuning knobs (`GC_free_space_divisor`,
`GC_all_interior_pointers`, ...). Immutable/process-wide values (page
size, detected platform properties) may remain global.

### 8.3 Semantic decisions

- **Cross-arena pointers are forbidden.** Collecting arena A scans only
  registers, the stack, A's registered roots, and A's own heap. A pointer
  from an object in arena A to an object in arena B is invisible when B
  is collected and B's object will be reclaimed. This matches the
  one-arena-per-VM-instance model. (Address-to-header lookup is
  per-arena, so words pointing into other arenas' heaps are simply
  ignored, exactly like non-pointers.)
- **Roots are per-arena.** Each arena scans registers + stack + its own
  root set. By default every arena registers the process's static data
  segments (so a shared global pointer keeps its target alive in
  whichever arena owns it — deliberate, since embedders commonly keep
  VM handles in globals); `mgc_arena_options.no_static_roots` opts an
  arena out, leaving root registration entirely to the caller.
- **`mgc_arena_destroy` frees everything without a collection**: each
  arena owns its OS-region log, so destruction walks it and returns all
  memory to the OS. Outstanding finalizers are dropped by default;
  `mgc_arena_options.run_finalizers_on_destroy` instead runs every
  registered finalizer (reachable or not, via `GC_finalize_all_ctx`)
  before the heap is released. Resources owned outside the GC heap are
  the caller's responsibility under the default policy.
- Single-threaded rule unchanged: all arenas are used from the one
  thread; two arenas never collect concurrently.

### 8.4 Stage 1 — state consolidation and arena API (done)

The audit (via `nm` on the built library) found the state outside
`GC_arrays` to be small: ~25 named globals plus 6 function-local statics
in `alloc.c`; everything else was already inside `GC_arrays` or is
legitimately process-wide (stack bottom, page size, logging, callbacks,
immutable platform facts).

As executed:

1. `include/private/gc_arena.h` defines `struct mgc_arena`: `GC_arrays`
   plus every audited straggler, plus an OS-region log. `src/arena.c`
   holds per-arena runtime defaults (`GC_arena_set_defaults`, mirroring
   the deleted static initializers — notably `GC_obj_kinds`, whose
   upstream initializer took addresses of `GC_arrays` fields at compile
   time) and the arena lifecycle.
2. A `GC_ctx` current-arena pointer (statically aimed at a default
   arena, so plain `GC_*` entry points and `gctest` work unchanged) with
   object-like macros redirecting each historical global name to
   `GC_ctx->field`. The macro layer converts every use site in the tree
   without textual edits; the only manual repair was `mark.c`, which
   locally `#define`/`#undef`s the plausible-heap-bounds names as a
   loop-caching trick and needed the redirection re-established after
   each `#undef`.
3. `GC_os_get_mem` logs every OS chunk against the owning arena, which
   makes `mgc_arena_destroy` a walk of that log (munmap/`VirtualFree`) —
   all memory returned without a collection, then the arena struct is
   freed.
4. Public API in `gc_ondemand.h`: `mgc_arena_create/destroy`,
   `mgc_arena_alloc[_atomic]`, `mgc_arena_collect`,
   `mgc_arena_heap_size/free_bytes`. Entry points switch `GC_ctx` and
   call the existing `GC_*` machinery. Created arenas are on-demand-only
   (`GC_disable()` at creation), and each arena registers the process's
   static data segments as its own roots (per-arena root sets, §8.3).

Verification (Linux/x86_64): `gctest` and `ondemand_test` against the
arena-fied tree behave identically to the pre-arena Phase B tree (single
default arena); new `tests/arena_test.c` exercises two interleaved
arenas — collecting one reclaims only its garbage and provably does not
touch the other's heap numbers or live data, destroy leaves the survivor
fully functional, and arenas can be recreated after destroy.

### 8.5 Stage 2 — explicit parameter threading (done)

Executed as a whole-tree mechanical sweep (`tools/thread_ctx.py`) rather
than file by file — the compiler, not the ordering, guarantees
consistency:

1. **Inventory.** The script parses every function defined in
   `minigc/src` and the private headers and classifies it: 249 internal
   functions (`GC_INNER`/`STATIC`/`GC_INLINE`/`GC_API_PRIV`) to thread;
   29 excluded because their address is taken (mark procedures, stop
   functions, fault handler, printf family, dyld callbacks) or they are
   the arena API itself; 225 `GC_API` public functions keep their
   signatures.
2. **Sweep.** Every target gains `struct mgc_arena *mctx` as first
   parameter — definitions, prototypes, and all call sites, with
   comment/string-aware classification of declaration vs call contexts.
   The `gc_arena.h` state macros were retargeted from `GC_ctx->` to
   `mctx->`, so all state access binds to the parameter.
3. **Compile-driven closure.** A fix loop parsed `gcc` errors: every
   public entry point (or excluded callback) whose body needs state got
   `struct mgc_arena *const mctx = GC_ctx;` inserted as its first
   declaration — 141 such bindings. Manual repairs found by the same
   loop: six function-aliasing macros in `gc_priv.h` whose parameter
   lists the sweep had corrupted, a handful of call sites misclassified
   as declarations (statements directly after `#endif`/comments), and
   two boundary functions un-threaded (`GC_printf` — variadic with a
   format attribute; `GC_incr_bytes_allocd/freed` — `GC_API_PRIV` called
   by external code such as `gctest`).
4. **End state.** Internal functions receive the arena explicitly;
   `GC_ctx` survives only as the *current arena of the legacy `GC_*`
   API*: its extern declaration, `arena.c` (which sets it), and the 141
   entry-point bindings. The `mgc_arena_*` API could bypass it entirely
   by calling threaded internals directly; it currently still routes
   through the public `GC_*` layer for simplicity.

Verification: the full suite (`gctest`, `ondemand_test`, `arena_test`)
passes against the threaded tree with heap numbers identical to stage 1,
compiled with `-Wall` and zero warnings.

### 8.6 Stage 3 — complete `GC_ctx` elimination (done)

The mutable current-arena global is gone; `nm` shows no `GC_ctx` symbol.
What replaced it, by call-path category:

1. **Collector-internal callbacks now carry the arena in their
   signatures.** Typedefs changed: `GC_walk_hblk_fn` /
   `GC_walk_free_blk_fn` (block walkers feeding `GC_reclaim_block` and
   friends), `finalization_mark_proc`, `GC_with_callee_saves_func`
   (stack-push and blocking callbacks), and the `GC_print_heap_obj`
   hook. The `dl_iterate_phdr` callback receives the arena through its
   client-data pointer (`struct GC_dynlib_cb_data`).
2. **Public functions that the collector itself calls were split** into
   a threaded `NAME_ctx(mctx, ...)` core plus a thin public wrapper
   `NAME(...) = NAME_ctx(&GC_default_arena, ...)` — 45 splits, found by
   two audits: internal call sites of binding-carrying public functions,
   and a transitive-closure "leak" audit that detects any threaded body
   still calling a default-arena wrapper (this caught alias-macro
   indirections such as `GC_malloc_kind` -> `GC_malloc_kind_global`, and
   `#if`-conditional signatures such as `GC_mark_and_push_stack` and
   `GC_header_cache_miss` that the stage 2 sweep had missed).
3. **Remaining public entry points bind `&GC_default_arena`**
   (99 bindings): the legacy parameterless `GC_*` API *is defined* as
   operating on the default arena. `GC_init` lazily initializes whichever
   arena calls `GC_init_ctx`; `gctest` runs entirely on the default arena
   unchanged.
4. **The logging chain (`GC_printf` family, `GC_write`, `GC_err_puts`)
   was un-threaded** — output streams are process-wide, not arena state.
5. **`mgc_arena_*` no longer routes through the legacy API**: it calls
   the threaded cores directly (`GC_malloc_ctx`, `GC_gcollect_ctx`,
   `GC_invoke_finalizers_ctx`, ...), so arena operations never touch the
   default arena. 309 internal functions take `struct mgc_arena *mctx`
   explicitly.

Residual global state after stage 3: `GC_default_arena` (the arena
behind the legacy API and OS-initiated events), process-wide facts
(stack bottom, page size), and process-wide config/hooks (logging
streams, warn/abort procs, `GC_dont_precollect`, the settable stop
function). Stage 4 removes `GC_default_arena` as well.

Verification: full suite green with `-Wall`, zero warnings; multi-arena
isolation reconfirmed; gctest timing at parity with the stage 2 tree
measured back-to-back.

### 8.7 Stage 4 — the library owns no arena (done)

Design rule (per Dibyendu): all memory is always arena-based; if an
implicit "default" arena is wanted, the *caller* maintains it, never the
library. Changes:

1. **Every remaining default-bound public function became a threaded
   library function**: the 99 wrappers that bound `&GC_default_arena`
   were mechanically converted to `NAME_ctx(mctx, ...)` cores, and the
   50 thin wrappers from stage 3 were removed from the library sources.
   `GC_default_arena` no longer exists; `nm` on the library shows no
   arena symbol of any kind.
2. **`compat/gc_compat.c`** (optional, not part of the library — CMake
   target `minigc_compat`) provides the classic parameterless `GC_*`
   API for programs like upstream `gctest`: ~140 one-line wrappers
   forwarding to the `_ctx` functions with a `static struct mgc_arena
   GC_the_arena` that this *caller-side* file owns.
3. **`gc_ondemand.c` became an ordinary caller too**: in the extracted
   build the parameterless `mgc_*` convenience API keeps its own
   `mgc_arena_create()`d arena and forwards to `mgc_arena_*`. New arena
   API: `mgc_arena_collection_count`, `mgc_arena_register_finalizer`
   (and `mgc_register_finalizer` on the convenience layer).
4. **Darwin dyld registration switched from push to pull**: the
   add/remove-image callbacks (which cannot carry an arena) are gone;
   `GC_register_dynamic_libraries` now walks `_dyld_image_count()` /
   `_dyld_get_image_header(i)` at root-push time, exactly like the
   `dl_iterate_phdr` path on Linux. (Untested until a macOS build.)
5. `GC_noop1`'s sink moved out of the arena — it is an anti-optimization
   device, not collector state.

With the wrappers out of the library, the **linker became the definitive
closure check**: any internal call still naming a wrapper fails to link.
That caught two call sites the earlier textual passes had missed (calls
on lines directly following `#endif`/`#ifdef`, which the rewriter's
context classifier skipped) — both in dead-config branches until now.

One behavioral note: `tests/ondemand_test.c` now tolerates the finalizer
firing on the second collection. The doomed pointer can survive in dead
stack frames below `main` (standard conservative-GC behavior; upstream
tests collect repeatedly for the same reason); the previous single-collect
pass depended on the legacy call path's incidental stack layout.

### 8.8 Independent review resolutions (2026-07-18)

Responses to `docs/minigc-review.md`:

- **F1 (repeated `mgc_init` leaks)** — fixed: `mgc_init` is idempotent
  (documented in the header); `ondemand_test` asserts a second call
  keeps the heap. No reinitialization lifecycle is offered on the
  convenience layer; explicit lifetimes use `mgc_arena_create/destroy`.
- **F2 (destroy finalizer policy missing)** — implemented:
  `mgc_arena_options.run_finalizers_on_destroy`; default remains
  drop-and-release, now stated explicitly in §8.3 together with its
  resource-ownership implication. `arena_test` covers both policies.
- **F3 (unvalidated finalizer registration)** — fixed:
  `mgc_arena_register_finalizer` (and `mgc_register_finalizer`) return
  `int` and reject, via `GC_base_ctx`, interior pointers, other arenas'
  objects, and non-GC addresses. `arena_test` covers all three.
- **F4 (design/API divergence)** — resolved both ways:
  `mgc_arena_create(const mgc_arena_options *)` now exists
  (`NULL` = defaults) with `no_static_roots` opt-out, and §8.3 was
  rewritten to state the actual default root semantics and its
  rationale.
- **F5 (Windows compile failure)** — root cause identified with high
  confidence: every threading pass was compile-driven on Linux, so
  functions inside `MSWIN32`/`DARWIN`-only regions never received their
  `mctx` parameters/bindings. A symbol-level audit (functions present in
  the sources but absent from the Linux objects, cross-checked for
  `mctx` use, signature mismatches, and calls to compat-owned symbols)
  found and fixed: `GC_CreateLogFile` + `getWinRTLogPath` (un-threaded —
  logging is process-wide), `GC_win32_free_heap` (now `_ctx` + compat
  wrapper), `GC_wcsdup` and `GC_malloc_atomic_uncollectable` (config-
  gated, now `_ctx` + compat wrappers), two unrewritten calls in
  `GC_check_finalizer_nested` and `GC_print_callers`, and two stale
  `GC_free` calls in `mallocx.c` that archive linking had masked (found
  by a whole-program ASan build, now part of the routine). The audit now
  reports zero issues; no Windows toolchain exists in this environment,
  so an MSVC/MinGW build run remains the outstanding confirmation.
  `uffdwp_monitor_thread` is annotated as dead code (its guard was
  outside the unifdef macro set) and is a deletion candidate.

New tests from the review's coverage list: repeated `mgc_init`,
destroy-time finalizer policy (both settings), wrong-arena / interior /
non-GC finalizer registration, cross-arena pointer non-tracing (asserted
via the target's finalizer, with explicit dead-stack scrubbing; skipped
under ASan whose fake stacks defeat the scrubbing), and static-root
retention remains implicit in gctest. Still open: Windows execution,
null/invalid arena handles (documented as undefined behavior rather than
checked).

### 8.9 Second-review resolutions (2026-07-18)

- **R2-1 (Windows: `mctx` undeclared in `GC_default_on_abort`)** —
  fixed: `GC_win32_MessageBoxA` is process-wide again (it never used its
  arena argument). The reviewer was right that "the audit reports zero
  issues" overstated closure: that audit only examined functions the
  Linux compiler skipped *entirely*, not platform-guarded regions inside
  functions it compiled — which is exactly where this bug lived. A
  second audit now also walks `#if`-guarded platform regions within
  compiled functions looking for `mctx` uses without a declaration; it
  reports only known false positives (local bindings). MSVC/MinGW build
  runs remain the acceptance criterion.
- **R2-2 (NULL passes finalizer validation)** — fixed in both
  `mgc_arena_register_finalizer` and the convenience layer
  (`NULL == obj` rejected before `GC_base` is consulted); both test
  programs assert the rejection.
- **R2-3 (explicit roots promised but not exposed)** — implemented:
  `mgc_arena_add_roots` / `mgc_arena_remove_roots` with a documented
  lifetime/alignment contract. `arena_test` now proves the full
  `no_static_roots` story: a static-data pointer does not retain an
  object in an isolated arena, an explicitly added root range does, and
  removal makes the object collectable again.
- **R2-4 (stale `mgc_arena_destroy` comment)** — fixed; the header now
  documents both destroy policies.

### 8.9a De-macroization (2026-07-19, standalone `mgc` branch)

The state-redirection macro layer was transitional scaffolding for the
mechanical threading; with everything arena-based it only obscured data
flow. It is now gone:

- `struct _GC_arrays` was flattened into `struct mgc_arena` (fields keep
  their historical underscore names, comments intact); the 128
  interleaved `#define GC_x GC_arrays._x` macros in `gc_priv.h` and all
  ~35 redirection macros in `gc_arena.h` were deleted, and ~1300 use
  sites across the tree rewritten to explicit `mctx->field` accesses
  (comment/string-aware textual expansion of the macro table).
- `mark.c`'s local-cache `#define`/`#undef` tricks (plausible-heap
  bounds and mark-stack top/limit in the hot marking loops) were
  dissolved into direct use of the existing locals; the resulting dead
  locals were removed compiler-guided. gctest timing is unchanged.
- Special cases: `beginGC_arrays`/`endGC_arrays` exclusion in `GC_init`
  became a whole-arena-object exclusion (better: it also covers the
  movers); `GC_deinit`'s `BZERO(&GC_arrays, ...)` became an
  `offsetof`-bounded zero of the flattened block; two
  conditional-fallback macros (`GC_unmapped_bytes`,
  `GC_num_unmapped_regions`, plus `GC_manual_vdb`) were replaced by
  unconditional fields since minigc has no VDB/unmap configs;
  `GC_get_unmapped_bytes` gained the standard `_ctx` + compat split.
- Remaining `#define`s in `gc_arena.h` are configuration constants
  (`GC_RATE`, free-list thresholds, `GC_incremental FALSE`), not state.

Verified: full suite + ASan green, `-Wall` clean, gctest timing at
parity.

### 8.10 Third-review + first Windows-run resolutions (2026-07-18)

- **R3-1 (root removal broken after interval merging, high)** — fixed by
  a per-arena caller-registration ledger in the `mgc` layer with the
  reviewer's suggested alternative contract: registrations must be
  disjoint and non-adjacent (`mgc_arena_add_roots` returns -1 otherwise,
  so the collector's interval merging can never make an individual range
  irremovable), and `mgc_arena_remove_roots` takes exactly a previously
  added range. Both return status codes now. The ledger contract is
  tested unconditionally; reachability effects are tested outside ASan.
- **gctest link failure on Windows (`unresolved main`)** — upstream
  gctest defines `WinMain` on `MSWIN32` unless `NO_WINMAIN_ENTRY` is
  set; the CMake `gctest2` target now sets it on WIN32 (and
  `_CRT_SECURE_NO_WARNINGS` under MSVC for the CRT deprecation noise).
- **`ondemand_test.exe`/`gctest.exe` (Phase A) failures on Windows** —
  the Phase A baseline targets are now excluded on Windows entirely:
  they exist as the *Linux-verified upstream reference* (upstream
  supports Windows through its own build system; our minimal Phase A
  CMake was never Windows-tuned and is not worth making so). Windows
  validation applies to the extracted targets (`gctest2`,
  `ondemand_test2`, `arena_test`).
- **`arena_test` `no_static_roots` failure on Windows** — not a library
  bug: MSVC `/Od` keeps the `mgc_arena_alloc` expression temporary in
  `main`'s *live* stack frame, which is legitimately scanned; no
  scrubbing can remove it. The test now performs
  allocate-register-store-to-static inside a dead helper frame so the
  pointer never enters `main`'s frame, and the tests' `noinline`
  attribute now covers MSVC (`__declspec(noinline)`) — previously it
  was GNU-only, a latent Windows-Release hazard.

## 9. Risks and notes

- `os_dep.c`/`gcconfig.h` remain the hairiest part of Phase B even for
  three platforms; the Phase A baseline exists precisely so regressions
  are detectable.
- `dyn_load.c` is retained; if the embedding application never stores GC
  pointers in shared-library globals it can later be dropped on
  Linux/macOS (Windows still wants it for main-image root registration).
- Alignment assumption: pointers are word-aligned in scanned memory
  (bdwgc default; unaligned pointers are missed by design).
- Blacklisting (`blacklst.c`) is kept: it is small and materially reduces
  false retention in a conservative collector.
- `gctest` exercises typed/gcj/debug allocation only behind ifdefs, so it
  remains usable as the single-threaded acceptance test in both phases.
- Phase C: the header cache and top-index are hot paths in the marker;
  moving them into the arena adds one indirection — measure with the
  Phase B tests before/after. Interior-pointer and alignment behavior are
  unaffected by arenas.
