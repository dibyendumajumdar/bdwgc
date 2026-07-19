/*
 * minigc Phase C: arena (context) lifecycle.
 * See docs/minigc-design.md section 8 and include/private/gc_arena.h.
 */

#include "private/gc_priv.h"

#include <stdlib.h>
#include <string.h>

#ifdef ANY_MSWIN
#  include <windows.h>
#else
#  include <sys/mman.h>
#endif

#include "gc_ondemand.h"

/*
 * Mirror of the static initializers that were deleted when the globals
 * moved into the arena.  All other fields want zero, which they have
 * (BSS for the default arena, calloc for created ones).
 * Uses the redirection macros against the passed arena.
 */
GC_INNER void
GC_arena_set_defaults(struct mgc_arena *mctx)
{
  if (mctx->defaults_set)
    return;
  mctx->defaults_set = TRUE;

  /* from misc.c */
  mctx->n_mark_procs = GC_RESERVED_MARK_PROCS;
  mctx->n_kinds = GC_N_KINDS_INITIAL_VALUE;
#ifdef FINALIZE_ON_DEMAND
  mctx->finalize_on_demand = 1;
#endif

  /* from mark.c: GC_obj_kinds initializer (freelists now per-arena) */
  {
    struct obj_kind *ok = mctx->obj_kinds;

    /* PTRFREE */
    ok[PTRFREE].ok_freelist = &mctx->_aobjfreelist[0];
    ok[PTRFREE].ok_descriptor = /* 0 | */ GC_DS_LENGTH;
    ok[PTRFREE].ok_relocate_descr = FALSE;
    ok[PTRFREE].ok_init = FALSE;
    /* NORMAL */
    ok[NORMAL].ok_freelist = &mctx->_objfreelist[0];
    ok[NORMAL].ok_descriptor = /* 0 | */ GC_DS_LENGTH;
    ok[NORMAL].ok_relocate_descr = TRUE; /*< add length to descriptor */
    ok[NORMAL].ok_init = TRUE;
    /* UNCOLLECTABLE */
    ok[UNCOLLECTABLE].ok_freelist = &mctx->_uobjfreelist[0];
    ok[UNCOLLECTABLE].ok_descriptor = /* 0 | */ GC_DS_LENGTH;
    ok[UNCOLLECTABLE].ok_relocate_descr = TRUE;
    ok[UNCOLLECTABLE].ok_init = TRUE;
#ifdef GC_ATOMIC_UNCOLLECTABLE
    ok[AUNCOLLECTABLE].ok_freelist = &mctx->_auobjfreelist[0];
    ok[AUNCOLLECTABLE].ok_descriptor = /* 0 | */ GC_DS_LENGTH;
    ok[AUNCOLLECTABLE].ok_relocate_descr = FALSE;
    ok[AUNCOLLECTABLE].ok_init = FALSE;
#endif
  }

  /* from alloc.c */
#ifdef GC_FULL_FREQ
  mctx->full_freq = GC_FULL_FREQ;
#else
  mctx->full_freq = 19;
#endif
#ifdef GC_DONT_EXPAND
  mctx->dont_expand = TRUE;
#endif
#ifdef GC_FREE_SPACE_DIVISOR
  mctx->free_space_divisor = GC_FREE_SPACE_DIVISOR;
#else
  mctx->free_space_divisor = 3;
#endif
#ifdef GC_TIME_LIMIT
  mctx->time_limit = GC_TIME_LIMIT;
#else
  mctx->time_limit = 15;
#endif
  mctx->rate = GC_RATE;
  mctx->max_prior_attempts = MAX_PRIOR_ATTEMPTS;
  mctx->min_bytes_allocd_minimum = 1;
#ifdef GC_ALLOCD_BYTES_PER_FINALIZER
  mctx->allocd_bytes_per_finalizer = GC_ALLOCD_BYTES_PER_FINALIZER;
#else
  mctx->allocd_bytes_per_finalizer = 10000;
#endif
  mctx->least_plausible_heap_addr = MAKE_CPTR(GC_WORD_MAX);

  /* from allchblk.c */
#ifdef GC_USE_ENTIRE_HEAP
  mctx->use_entire_heap = TRUE;
#endif
}

GC_INNER void
GC_arena_note_region(struct mgc_arena *mctx, ptr_t base, size_t bytes)
{
  struct mgc_arena *a = mctx;

  if (a->n_os_regions == a->cap_os_regions) {
    size_t ncap = a->cap_os_regions ? a->cap_os_regions * 2 : 32;
    struct mgc_os_region *nr
        = realloc(a->os_regions, ncap * sizeof(struct mgc_os_region));

    if (NULL == nr)
      ABORT("Cannot grow arena region log");
    a->os_regions = nr;
    a->cap_os_regions = ncap;
  }
  a->os_regions[a->n_os_regions].base = base;
  a->os_regions[a->n_os_regions].bytes = bytes;
  a->n_os_regions++;
}

/* ----------------------------------------------- public arena API --- */

mgc_arena *
mgc_arena_create(const mgc_arena_options *opts)
{
  struct mgc_arena *const mctx = calloc(1, sizeof(struct mgc_arena));

  if (NULL == mctx)
    return NULL;
  GC_arena_set_defaults(mctx);
  if (opts != NULL) {
    mctx->no_dls = opts->no_static_roots;
    mctx->run_finalizers_on_destroy = opts->run_finalizers_on_destroy;
  }
  GC_set_dont_precollect(1); /*< process-wide policy */
  GC_init_ctx(mctx);
  GC_set_finalize_on_demand_ctx(mctx, 1);
  GC_disable_ctx(mctx); /*< collection happens only via mgc_arena_collect() */
  return (mgc_arena *)mctx;
}

void
mgc_arena_destroy(mgc_arena *arena)
{
  struct mgc_arena *a = (struct mgc_arena *)arena;
  size_t i;

  if (a->run_finalizers_on_destroy) {
    /* Run every outstanding finalizer (reachable or not) before the
       heap disappears; see mgc_arena_options. */
    GC_finalize_all_ctx(a);
  }
  /* Return every OS chunk this arena ever obtained; no collection. */
  for (i = 0; i < a->n_os_regions; i++) {
#ifdef ANY_MSWIN
    (void)VirtualFree(a->os_regions[i].base, 0, MEM_RELEASE);
#else
    (void)munmap(a->os_regions[i].base, a->os_regions[i].bytes);
#endif
  }
  free(a->os_regions);
  free(a->caller_roots);
  free(a);
}

void *
mgc_arena_alloc(mgc_arena *a, size_t size)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;

  return GC_malloc_ctx(mctx, size);
}

void *
mgc_arena_alloc_atomic(mgc_arena *a, size_t size)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;

  return GC_malloc_atomic_ctx(mctx, size);
}

int
mgc_arena_collect(mgc_arena *a)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;

  GC_gcollect_ctx(mctx); /*< the extracted tree ignores GC_dont_gc here */
  return GC_invoke_finalizers_ctx(mctx);
}

size_t
mgc_arena_heap_size(mgc_arena *a)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;

  return GC_get_heap_size_ctx(mctx);
}

size_t
mgc_arena_free_bytes(mgc_arena *a)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;

  return GC_get_free_bytes_ctx(mctx);
}

/*
 * Caller root ranges are tracked in a per-arena ledger.  Registrations
 * must not overlap or touch each other: the collector merges adjacent
 * intervals internally (notably on Windows), after which an individual
 * range could no longer be removed.  Keeping registrations disjoint
 * makes add/remove exact inverses.
 */
int
mgc_arena_add_roots(mgc_arena *a, void *lo, void *hi)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;
  size_t i;

  if (NULL == lo || ADDR_GE((ptr_t)lo, (ptr_t)hi))
    return -1;
  for (i = 0; i < mctx->n_caller_roots; i++) {
    /* reject overlapping or adjacent ranges */
    if (ADDR_GE(mctx->caller_roots[i].base + mctx->caller_roots[i].bytes,
                (ptr_t)lo)
        && ADDR_GE((ptr_t)hi, mctx->caller_roots[i].base))
      return -1;
  }
  if (mctx->n_caller_roots == mctx->cap_caller_roots) {
    size_t ncap = mctx->cap_caller_roots ? mctx->cap_caller_roots * 2 : 8;
    struct mgc_os_region *nr
        = realloc(mctx->caller_roots, ncap * sizeof(struct mgc_os_region));

    if (NULL == nr)
      return -1;
    mctx->caller_roots = nr;
    mctx->cap_caller_roots = ncap;
  }
  mctx->caller_roots[mctx->n_caller_roots].base = (ptr_t)lo;
  mctx->caller_roots[mctx->n_caller_roots].bytes
      = (size_t)((ptr_t)hi - (ptr_t)lo);
  mctx->n_caller_roots++;
  GC_add_roots_ctx(mctx, lo, hi);
  return 0;
}

int
mgc_arena_remove_roots(mgc_arena *a, void *lo, void *hi)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;
  size_t i;

  for (i = 0; i < mctx->n_caller_roots; i++) {
    if (mctx->caller_roots[i].base == (ptr_t)lo
        && mctx->caller_roots[i].bytes == (size_t)((ptr_t)hi - (ptr_t)lo)) {
      mctx->caller_roots[i] = mctx->caller_roots[mctx->n_caller_roots - 1];
      mctx->n_caller_roots--;
      GC_remove_roots_ctx(mctx, lo, hi);
      return 0;
    }
  }
  return -1; /*< not a previously added range */
}

size_t
mgc_arena_collection_count(mgc_arena *a)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;

  return (size_t)GC_get_gc_no_ctx(mctx);
}

int
mgc_arena_register_finalizer(mgc_arena *a, void *obj,
                             void (*fn)(void *obj, void *client_data),
                             void *client_data)
{
  struct mgc_arena *const mctx = (struct mgc_arena *)a;

  /* The object must be the base address of an allocation owned by THIS
     arena: NULL, interior pointers, foreign arenas' objects, and non-GC
     addresses are rejected (upstream enforced this only by assertion). */
  if (NULL == obj || GC_base_ctx(mctx, obj) != obj)
    return -1;
  GC_register_finalizer_no_order_ctx(mctx, obj, (GC_finalization_proc)fn,
                                     client_data, NULL, NULL);
  return 0;
}
