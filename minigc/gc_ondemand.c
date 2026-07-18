/*
 * minigc on-demand wrapper.
 *
 * MINIGC_EXTRACTED (the extracted arena-only library): the library owns
 * no arena, so this file — an ordinary caller — owns one and forwards
 * the parameterless mgc_* convenience API to it.
 *
 * Otherwise (Phase A baseline over unmodified bdwgc): implemented on the
 * classic global GC_* API.
 */

#include "gc_ondemand.h"

#ifdef MINIGC_EXTRACTED

static mgc_arena *mgc_default_arena;

/* Idempotent: calling mgc_init() again is a no-op — the active heap is
   kept and nothing leaks.  There is deliberately no reinitialization
   lifecycle on the convenience layer; use mgc_arena_create/destroy for
   explicit lifetimes. */
void
mgc_init(void)
{
  if (NULL == mgc_default_arena)
    mgc_default_arena = mgc_arena_create(NULL);
}

void *
mgc_alloc(size_t size)
{
  return mgc_arena_alloc(mgc_default_arena, size);
}

void *
mgc_alloc_atomic(size_t size)
{
  return mgc_arena_alloc_atomic(mgc_default_arena, size);
}

int
mgc_collect(void)
{
  return mgc_arena_collect(mgc_default_arena);
}

int
mgc_register_finalizer(void *obj, void (*fn)(void *obj, void *client_data),
                       void *client_data)
{
  return mgc_arena_register_finalizer(mgc_default_arena, obj, fn, client_data);
}

size_t
mgc_heap_size(void)
{
  return mgc_arena_heap_size(mgc_default_arena);
}

size_t
mgc_free_bytes(void)
{
  return mgc_arena_free_bytes(mgc_default_arena);
}

size_t
mgc_collection_count(void)
{
  return mgc_arena_collection_count(mgc_default_arena);
}

#else /* Phase A: unmodified bdwgc underneath */

#  include "gc/gc.h"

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
  /* GC_gcollect refuses to run while collection is disabled, so
     re-enable around it. */
  GC_enable();
  GC_gcollect();
  GC_disable();
  return GC_invoke_finalizers();
}

int
mgc_register_finalizer(void *obj, void (*fn)(void *obj, void *client_data),
                       void *client_data)
{
  if (NULL == obj || GC_base(obj) != obj)
    return -1;
  GC_register_finalizer_no_order(obj, (GC_finalization_proc)fn, client_data,
                                 NULL, NULL);
  return 0;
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

#endif /* !MINIGC_EXTRACTED */
