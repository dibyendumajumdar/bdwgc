/*
 * minigc Phase C: the arena (context) object.
 *
 * All mutable collector state lives in `struct mgc_arena`: the upstream
 * `GC_arrays` aggregate plus the file-scope globals that lived outside it
 * (see docs/minigc-design.md section 8).  `GC_ctx` designates the arena
 * that the collector code currently operates on; the macros below redirect
 * the historical global names to the current arena, so the whole tree is
 * arena-relative without textual changes to every use site.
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
};

/* The current arena.  Statically points at the default arena, so code
   linked against plain GC_* entry points works unchanged. */
extern struct mgc_arena *GC_ctx;
extern struct mgc_arena GC_default_arena;

/* One-time per-arena initialization of the values above (mirrors the
   deleted static initializers).  Requires GC_ctx == a. */
GC_INNER void GC_arena_set_defaults(struct mgc_arena *a);

/* Log an OS memory chunk against the current arena (for destroy). */
GC_INNER void GC_arena_note_region(ptr_t base, size_t bytes);

/*
 * State redirection.  Object-like macros expand everywhere the old
 * global names appear; the self-named struct fields are safe because
 * a macro is not re-expanded within its own replacement, and arena.c
 * manipulates fields through these same macros (never a->field for
 * fields that share a macro name).
 */
#define GC_arrays (GC_ctx->arrays)
#define GC_obj_kinds (GC_ctx->obj_kinds)
#define GC_n_kinds (GC_ctx->n_kinds)
#define GC_n_mark_procs (GC_ctx->n_mark_procs)
#define GC_dont_gc (GC_ctx->dont_gc)
#define GC_finalize_on_demand (GC_ctx->finalize_on_demand)
#define GC_java_finalization (GC_ctx->java_finalization)
#define GC_gc_no (GC_ctx->gc_no)
#define GC_disable_automatic_collection (GC_ctx->disable_automatic_collection)
#define GC_time_limit (GC_ctx->time_limit)
#define GC_time_lim_nsec (GC_ctx->time_lim_nsec)
#define GC_full_freq (GC_ctx->full_freq)
#define GC_dont_expand (GC_ctx->dont_expand)
#define GC_free_space_divisor (GC_ctx->free_space_divisor)
#define GC_max_retries (GC_ctx->max_retries)
#define GC_greatest_plausible_heap_addr (GC_ctx->greatest_plausible_heap_addr)
#define GC_least_plausible_heap_addr (GC_ctx->least_plausible_heap_addr)
#define GC_non_gc_bytes (GC_ctx->non_gc_bytes)
#define GC_rate (GC_ctx->rate)
#define GC_allocd_bytes_per_finalizer (GC_ctx->allocd_bytes_per_finalizer)
#define GC_max_heapsize (GC_ctx->max_heapsize)
#define min_bytes_allocd_minimum (GC_ctx->min_bytes_allocd_minimum)
#define max_prior_attempts (GC_ctx->max_prior_attempts)
#define last_fo_entries (GC_ctx->last_fo_entries)
#define last_bytes_finalized (GC_ctx->last_bytes_finalized)
#define last_gc_no (GC_ctx->last_gc_no)
#define last_min_bytes_allocd (GC_ctx->last_min_bytes_allocd)
#define GC_hblkfreelist (GC_ctx->hblkfreelist)
#define GC_free_bytes (GC_ctx->free_bytes)
#define GC_use_entire_heap (GC_ctx->use_entire_heap)
#define GC_interrupt_finalizers (GC_ctx->interrupt_finalizers)
#define GC_objfreelist_ptr (GC_objfreelist)
#define GC_aobjfreelist_ptr (GC_aobjfreelist)
#define GC_uobjfreelist_ptr (GC_uobjfreelist)

#endif /* GC_ARENA_H */
