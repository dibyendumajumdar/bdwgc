/* minigc on-demand wrapper (Phase A).  See gc_ondemand.h. */

#include "gc_ondemand.h"

#include "gc/gc.h"

void
mgc_init(void)
{
  GC_set_dont_precollect(1); /* no collection during GC_INIT */
  GC_INIT();
  GC_set_finalize_on_demand(1); /* finalizers run only from mgc_collect */
  /* GC_disable() sets GC_dont_gc: every allocation-triggered collection
     point falls through to heap expansion instead. */
  GC_disable();
}

void *
mgc_alloc(size_t size)
{
  return GC_MALLOC(size);
}

void *
mgc_alloc_atomic(size_t size)
{
  return GC_MALLOC_ATOMIC(size);
}

int
mgc_collect(void)
{
  /* GC_gcollect refuses to run while collection is disabled, so re-enable
     around the explicit collection (Phase B hard-codes this instead). */
  GC_enable();
  GC_gcollect();
  GC_disable();
  return GC_invoke_finalizers();
}

size_t
mgc_heap_size(void)
{
  return GC_get_heap_size();
}

size_t
mgc_free_bytes(void)
{
  return GC_get_free_bytes();
}

size_t
mgc_collection_count(void)
{
  return (size_t)GC_get_gc_no();
}
