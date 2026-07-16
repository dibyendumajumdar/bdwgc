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

#ifdef __cplusplus
}
#endif

#endif /* GC_ONDEMAND_H */
