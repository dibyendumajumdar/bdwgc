/*
 * minigc Phase C: the arena (context) object.
 *
 * All mutable collector state lives in `struct mgc_arena`: the upstream
 * `GC_arrays` aggregate plus the file-scope globals that lived outside it
 * (see docs/minigc-design.md section 8).  Every internal function takes
 * `struct mgc_arena *mctx` explicitly; the macros below redirect the
 * historical global names to that parameter, so state access binds to
 * the arena being operated on.
 *
 * This header is included from the end of gc_priv.h and must not be
 * included directly.
 */
#ifndef GC_ARENA_H
#define GC_ARENA_H

/* Block-level free list bounds, moved here from allchblk.c because the
   free lists are now arena fields. */
#define UNIQUE_THRESHOLD 32 /*< sizes up to this have their own free list */
#define HUGE_THRESHOLD 256  /*< sizes of at least this share one list */
#define FL_COMPRESSION 8    /*< sizes in between map this many to a bin */
#define N_HBLK_FLS ((HUGE_THRESHOLD - UNIQUE_THRESHOLD) / FL_COMPRESSION + UNIQUE_THRESHOLD)

/* Defaults previously hard-coded in alloc.c definitions. */
#ifndef GC_RATE
#  define GC_RATE 10
#endif
#ifndef MAX_PRIOR_ATTEMPTS
#  define MAX_PRIOR_ATTEMPTS 3
#endif

/* One chunk of memory obtained from the OS; logged so that
   mgc_arena_destroy() can return everything without a collection. */
struct mgc_os_region {
  ptr_t base;
  size_t bytes;
};

struct mgc_arena {
  /* The upstream aggregate: heap sections, object/block free lists,
     mark stack, static roots, header index, blacklists, counters. */
  struct _GC_arrays arrays;

  /* --- movers from mark.c / misc.c --- */
  struct obj_kind obj_kinds[MAXOBJKINDS];
  unsigned n_kinds;
  unsigned n_mark_procs;
  int dont_gc;
  int finalize_on_demand;
  int java_finalization;
  int no_dls; /*< skip static/dynamic data segment registration */
  int run_finalizers_on_destroy;

  /* --- movers from alloc.c --- */
  word gc_no;
  GC_bool disable_automatic_collection;
  unsigned long time_limit;
  unsigned long time_lim_nsec;
  int full_freq;
  int dont_expand;
  word free_space_divisor;
  word max_retries;
  void *greatest_plausible_heap_addr;
  void *least_plausible_heap_addr;
  word non_gc_bytes;
  unsigned rate;
  word allocd_bytes_per_finalizer;
  word max_heapsize;
  size_t min_bytes_allocd_minimum;
  int max_prior_attempts;
  /* previously function-local statics in alloc.c */
  word last_fo_entries;
  word last_bytes_finalized;
  word last_gc_no;
  word last_min_bytes_allocd;

  /* --- movers from allchblk.c --- */
  struct hblk *hblkfreelist[N_HBLK_FLS + 1];
  word free_bytes[N_HBLK_FLS + 1]; /*< bytes on each free list */
  int use_entire_heap;

  /* --- movers from finalize.c --- */
  unsigned interrupt_finalizers;

  /* --- arena bookkeeping (no upstream equivalent) --- */
  GC_bool defaults_set;
  struct mgc_os_region *os_regions;
  size_t n_os_regions;
  size_t cap_os_regions;
  /* caller-registered root ranges (mgc_arena_add_roots ledger) */
  struct mgc_os_region *caller_roots;
  size_t n_caller_roots;
  size_t cap_caller_roots;
};

/* minigc owns no arena: callers create arenas (mgc_arena_create or a
   caller-defined static struct) and pass them to every function. */

/* One-time per-arena initialization of the values above (mirrors the
   deleted static initializers). */
GC_INNER void GC_arena_set_defaults(struct mgc_arena *mctx);

/* Log an OS memory chunk against the arena (for destroy). */
GC_INNER void GC_arena_note_region(struct mgc_arena *mctx, ptr_t base,
                                   size_t bytes);

/*
 * State redirection.  Object-like macros expand everywhere the old
 * global names appear; the self-named struct fields are safe because
 * a macro is not re-expanded within its own replacement, and arena.c
 * manipulates fields through these same macros (never a->field for
 * fields that share a macro name).
 */
#define GC_arrays (mctx->arrays)
#define GC_obj_kinds (mctx->obj_kinds)
#define GC_n_kinds (mctx->n_kinds)
#define GC_n_mark_procs (mctx->n_mark_procs)
#define GC_dont_gc (mctx->dont_gc)
#define GC_no_dls (mctx->no_dls)
#define GC_finalize_on_demand (mctx->finalize_on_demand)
#define GC_java_finalization (mctx->java_finalization)
#define GC_gc_no (mctx->gc_no)
#define GC_disable_automatic_collection (mctx->disable_automatic_collection)
#define GC_time_limit (mctx->time_limit)
#define GC_time_lim_nsec (mctx->time_lim_nsec)
#define GC_full_freq (mctx->full_freq)
#define GC_dont_expand (mctx->dont_expand)
#define GC_free_space_divisor (mctx->free_space_divisor)
#define GC_max_retries (mctx->max_retries)
#define GC_greatest_plausible_heap_addr (mctx->greatest_plausible_heap_addr)
#define GC_least_plausible_heap_addr (mctx->least_plausible_heap_addr)
#define GC_non_gc_bytes (mctx->non_gc_bytes)
#define GC_rate (mctx->rate)
#define GC_allocd_bytes_per_finalizer (mctx->allocd_bytes_per_finalizer)
#define GC_max_heapsize (mctx->max_heapsize)
#define min_bytes_allocd_minimum (mctx->min_bytes_allocd_minimum)
#define max_prior_attempts (mctx->max_prior_attempts)
#define last_fo_entries (mctx->last_fo_entries)
#define last_bytes_finalized (mctx->last_bytes_finalized)
#define last_gc_no (mctx->last_gc_no)
#define last_min_bytes_allocd (mctx->last_min_bytes_allocd)
#define GC_hblkfreelist (mctx->hblkfreelist)
#define GC_free_bytes (mctx->free_bytes)
#define GC_use_entire_heap (mctx->use_entire_heap)
#define GC_interrupt_finalizers (mctx->interrupt_finalizers)
#define GC_objfreelist_ptr (GC_objfreelist)
#define GC_aobjfreelist_ptr (GC_aobjfreelist)
#define GC_uobjfreelist_ptr (GC_uobjfreelist)

#endif /* GC_ARENA_H */
