/*
 * minigc on-demand wrapper (Phase A).
 *
 * Establishes "collect only when asked" semantics on top of unmodified
 * bdwgc built single-threaded and non-incremental.  Allocation never
 * triggers a collection; the heap grows instead.  A collection happens
 * only inside mgc_collect().
 *
 * All functions must be called from the main (and only) thread.
 */
#ifndef GC_ONDEMAND_H
#define GC_ONDEMAND_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize the collector and disable automatic collection.
   Must be called before any allocation, from the main thread.
   Idempotent: repeated calls keep the existing heap and leak nothing. */
void mgc_init(void);

/* Allocate an object that may contain pointers; scanned conservatively. */
void *mgc_alloc(size_t size);

/* Allocate pointer-free data (never scanned; cheaper, fewer false roots). */
void *mgc_alloc_atomic(size_t size);

/* Perform a full stop-free mark-sweep collection now: spill registers,
   scan stack + static data + reachable heap, reclaim the rest, then run
   any ready finalizers.  Returns the number of finalizers invoked. */
int mgc_collect(void);

/* Heap statistics. */
size_t mgc_heap_size(void);
size_t mgc_free_bytes(void);

/* Number of completed collections since mgc_init(). */
size_t mgc_collection_count(void);

/* Register a finalizer to run (from mgc_collect) once obj is
   unreachable.  Same validity rules and result as
   mgc_arena_register_finalizer. */
int mgc_register_finalizer(void *obj,
                           void (*fn)(void *obj, void *client_data),
                           void *client_data);

/* ---- Phase C: arena API (extracted tree only) ---------------------- */

/* An independent collector instance. All memory allocated from an arena
   belongs to it; collecting one arena does not disturb another.
   Cross-arena pointers are NOT traced. Single-threaded use only. */
typedef struct mgc_arena mgc_arena;

typedef struct mgc_arena_options {
  /* Nonzero: do not register the process's static data (or loaded
     libraries' data segments) as roots for this arena; the caller
     registers any roots explicitly.  Default (0): statics are scanned,
     so a global pointer keeps an object of this arena alive. */
  int no_static_roots;
  /* Nonzero: mgc_arena_destroy runs every outstanding finalizer
     (reachable or not) before releasing the heap.  Default (0):
     finalizers are dropped; resources they manage outside the GC heap
     are the caller's responsibility. */
  int run_finalizers_on_destroy;
} mgc_arena_options;

/* Create an arena (collection disabled: on-demand only).
   opts may be NULL for defaults. Returns NULL on OOM. */
mgc_arena *mgc_arena_create(const mgc_arena_options *opts);

/* Release the arena: every OS region it obtained is returned and the
   arena itself is freed, without running a collection.  By default
   outstanding finalizers are dropped; if the arena was created with
   run_finalizers_on_destroy, they are all run first. */
void mgc_arena_destroy(mgc_arena *a);

/* Register [lo, hi) as a root range scanned (conservatively,
   word-aligned) during this arena's collections.  The memory must
   remain valid until removed or the arena is destroyed; this is the
   mechanism for callers using no_static_roots to expose long-lived
   embedding roots (e.g. a VM's global state).
   Registrations must be disjoint and non-adjacent: add returns -1 for
   an empty range or one that overlaps/touches an existing
   registration (the collector merges adjacent intervals internally,
   which would make individual removal impossible).  remove takes
   exactly a previously added range and returns -1 otherwise.
   Both return 0 on success. */
int mgc_arena_add_roots(mgc_arena *a, void *lo, void *hi);
int mgc_arena_remove_roots(mgc_arena *a, void *lo, void *hi);

void *mgc_arena_alloc(mgc_arena *a, size_t size);
void *mgc_arena_alloc_atomic(mgc_arena *a, size_t size);

/* Mark-sweep this arena now; runs its ready finalizers (returns count). */
int mgc_arena_collect(mgc_arena *a);

size_t mgc_arena_heap_size(mgc_arena *a);
size_t mgc_arena_free_bytes(mgc_arena *a);
size_t mgc_arena_collection_count(mgc_arena *a);

/* Per-arena finalizer registration (runs from mgc_arena_collect).
   obj must be the base address of an allocation owned by arena a;
   returns 0 on success, -1 if obj is NULL, an interior pointer,
   another arena's object, or not a GC address at all. */
int mgc_arena_register_finalizer(mgc_arena *a, void *obj,
                                 void (*fn)(void *obj, void *client_data),
                                 void *client_data);

#ifdef __cplusplus
}
#endif

#endif /* GC_ONDEMAND_H */
