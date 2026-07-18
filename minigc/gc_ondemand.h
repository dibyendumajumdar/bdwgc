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
   Must be called before any allocation, from the main thread. */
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

/* Register a finalizer to run (from mgc_collect) once obj is unreachable. */
void mgc_register_finalizer(void *obj,
                            void (*fn)(void *obj, void *client_data),
                            void *client_data);

/* ---- Phase C: arena API (extracted tree only) ---------------------- */

/* An independent collector instance. All memory allocated from an arena
   belongs to it; collecting one arena does not disturb another.
   Cross-arena pointers are NOT traced. Single-threaded use only. */
typedef struct mgc_arena mgc_arena;

/* Create an arena (collection disabled: on-demand only). NULL on OOM. */
mgc_arena *mgc_arena_create(void);

/* Return all the arena's memory to the OS without collecting, and free
   the arena itself. No finalizers run. */
void mgc_arena_destroy(mgc_arena *a);

void *mgc_arena_alloc(mgc_arena *a, size_t size);
void *mgc_arena_alloc_atomic(mgc_arena *a, size_t size);

/* Mark-sweep this arena now; runs its ready finalizers (returns count). */
int mgc_arena_collect(mgc_arena *a);

size_t mgc_arena_heap_size(mgc_arena *a);
size_t mgc_arena_free_bytes(mgc_arena *a);
size_t mgc_arena_collection_count(mgc_arena *a);

/* Per-arena finalizer registration (runs from mgc_arena_collect). */
void mgc_arena_register_finalizer(mgc_arena *a, void *obj,
                                  void (*fn)(void *obj, void *client_data),
                                  void *client_data);

#ifdef __cplusplus
}
#endif

#endif /* GC_ONDEMAND_H */
