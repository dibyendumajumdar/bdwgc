# minigc

A minimal, single-threaded, arena-based conservative mark-and-sweep
garbage collector, extracted from [bdwgc](https://github.com/bdwgc/bdwgc)
(the Boehm-Demers-Weiser collector). MIT-style licensed; see LICENSE.

Properties:

- **Arena-based only.** The library owns no global heap: every function
  takes an explicit `mgc_arena *`. Multiple independent arenas can
  coexist; collecting one never touches another. Cross-arena pointers
  are not traced. `mgc_arena_destroy` returns all of an arena's memory
  to the OS without running a collection.
- **On-demand collection.** Arenas created via `mgc_arena_create` never
  collect during allocation (the heap grows instead); collection happens
  only when `mgc_arena_collect` is called. It scans registers, the
  stack, registered static data, and the arena's heap conservatively.
- **Single-threaded.** No locks, no stop-the-world, no incremental or
  generational machinery.
- Finalization is supported per arena (`mgc_arena_register_finalizer`).

Layout:

- `include/`, `src/` — the library (target `minigc_extracted`).
- `gc_ondemand.h/.c` — convenience layer: parameterless `mgc_*` API
  over one caller-owned arena.
- `compat/gc_compat.c` — optional legacy layer providing the classic
  parameterless bdwgc `GC_*` API over its own caller-side arena; used by
  the upstream `gctest` acceptance test. Not part of the library.
- `tests/` — `gctest.c` (upstream acceptance test), `ondemand_test.c`,
  `arena_test.c` (multi-arena isolation).
- `tools/` — the scripts (and vendored `unifdef`) that performed the
  extraction; kept for reproducibility.
- `docs/minigc-design.md` — the full design document, phase by phase,
  as executed.

Platforms: Linux/x86_64 (tested), Windows/x64 and macOS arm64/x86_64
(supported by the retained code paths; builds pending).

Build: `cmake -B build && cmake --build build && ctest --test-dir build`
