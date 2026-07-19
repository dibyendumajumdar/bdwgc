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
  /*
   * The former upstream `GC_arrays` aggregate: heap sections,
   * object/block free lists, mark stack, static roots, header index,
   * blacklists, counters.  Fields keep their historical underscore
   * names; all access is explicit through the arena pointer.
   */
  word _heapsize; /*< heap size in bytes (value never goes down) */

  word _requested_heapsize; /*< heap size due to explicit expansion */

#ifndef NO_WARN_HEAP_GROW_WHEN_GC_DISABLED
  word _heapsize_on_gc_disable;
#endif

  word _heapsize_at_forced_unmap; /*< accessed with the allocator lock held */

  word _last_heap_addr;

  /*
   * Total bytes contained in blocks on the free list of large objects.
   * (A large object is the one that occupies a block of at least
   * two `HBLKSIZE`.)
   */
  word _large_free_bytes;

  /* Total number of bytes in allocated large objects blocks. */
  word _large_allocd_bytes;

  /*
   * Maximum number of bytes that were ever allocated in large object blocks.
   * This is used to help decide when it is safe to split up a large block.
   */
  word _max_large_allocd_bytes;

  /* Number of bytes allocated before this collection cycle. */
  word _bytes_allocd_before_gc;

  word _our_mem_bytes;

  /* Number of bytes allocated during this collection cycle. */
  word _bytes_allocd;

  /*
   * Number of black-listed bytes dropped during GC cycle as a result
   * of repeated scanning during allocation attempts.  These are treated
   * largely as allocated, even though they are not useful to the client.
   */
  word _bytes_dropped;

  /*
   * Approximate number of bytes in objects (and headers) that became
   * ready for finalization in the last collection.
   */
  word _bytes_finalized;

  /*
   * Number of explicitly deallocated bytes of memory since last
   * collection.
   */
  word _bytes_freed;

  /*
   * Bytes of memory explicitly deallocated while finalizers were running.
   * Used to approximate size of memory explicitly deallocated by finalizers.
   */
  word _finalizer_bytes_freed;

  /*
   * Pointer to the first (lowest address) `bottom_index` entity;
   * assumes the allocator lock is held.
   */
  bottom_index *_all_bottom_indices;

  /*
   * Pointer to the last (highest address) `bottom_index` entity;
   * assumes the allocator lock is held.
   */
  bottom_index *_all_bottom_indices_end;

  ptr_t _scratch_free_ptr;

  hdr *_hdr_free_list;

  word _scratch_end_addr; /*< the end point of the current scratch area */

#if defined(USE_PROC_FOR_LIBRARIES) && !defined(LINUX) || defined(IRIX5)
#  define USE_SCRATCH_LAST_END_PTR
  /*
   * The address of the end point of the last obtained scratch area.
   * Used by `GC_register_dynamic_libraries()`.
   */
  word _scratch_last_end_addr;
#endif

#if defined(GC_ASSERTIONS) || defined(MAKE_BACK_GRAPH) || defined(INCLUDE_LINUX_THREAD_DESCR) || (defined(KEEP_BACK_PTRS) && ALIGNMENT == 1)
#  define SET_REAL_HEAP_BOUNDS

  /*
   * Similar to `GC_least_plausible_heap_addr` and
   * `GC_greatest_plausible_heap_addr` but do not include future
   * (potential) heap expansion.  Both variables are zero initially.
   */
  word _least_real_heap_addr;
  word _greatest_real_heap_addr;
#endif

  word _used_heap_size_after_full;

  /* Number of explicitly managed bytes of storage at last collection. */
  word _non_gc_bytes_at_gc;

#ifndef NO_BLACK_LISTING
  /*
   * Average number of bytes between black-listed blocks.  Approximate.
   * Counts only blocks that are "stack black-listed", i.e. that are
   * problematic in the interior of an object.
   */
  word _black_list_spacing;
#endif

#if !defined(ALWAYS_SMALL_CLEAR_STACK) && !defined(STACK_NOT_SCANNED) && !defined(THREADS)
  word _bytes_allocd_at_reset;

  /* `GC_gc_no` value when we last did this, plus one.  Zero initially. */
  word _stack_last_cleared_p1;
#endif

  /* The number of extra calls to `GC_mark_some` that we have made. */
  size_t _mark_deficit;

/* Number of attempts at finishing collection within `GC_time_limit`. */
  int _n_attempts;

  int _n_partial_gcs;

#ifndef NO_BLACK_LISTING
  /*
   * Counter of the cases when found block by `GC_allochblk_nth` is
   * black-listed completely.
   */
  unsigned _drop_blacklisted_count;

  /* Number of warnings suppressed so far. */
  long _large_alloc_warn_suppressed;

  /* Non-stack false references seen at last full collection. */
  word *_old_normal_bl;
  /* Non-stack false references seen since last full collection. */
  word *_incomplete_normal_bl;

  word *_old_stack_bl;
  word *_incomplete_stack_bl;
#endif

  /* The limits of stack for `GC_mark_some()` and friends. */
  mse *_mark_stack;
  mse *_mark_stack_limit;

  /*
   * All ranges between `GC_mark_stack` (incl.) and `GC_mark_stack_top`
   * (incl.) still need to be marked from.
   */
  mse *_mark_stack_top;

#if defined(USE_WINALLOC) && !defined(REDIRECT_MALLOC)
  struct GC_malloc_heap_list *_malloc_heap_l;
#endif




#ifdef UFFDWP_VDB
  /* The number of heap sections already registered with `userfaultfd`. */
  size_t _uffdwp_registered_sects;
#endif


#ifdef DYNAMIC_POINTER_MASK
  /*
   * Both mask and shift are zeros by default; if mask is zero, then
   * correct it to ~0 at the collector initialization.
   */
  word _pointer_mask;
  unsigned char _pointer_shift;
#endif

/*
 * The variables to minimize the level of recursion when a client
 * finalizer allocates memory.
 */
  unsigned char _finalizer_nested;
  unsigned short _finalizer_skipped;

  /* Has `GC_init()` been run? */
  GC_bool _is_initialized;

  /*
   * Do we need a larger mark stack?  May be set by client-supplied
   * mark routines.
   */
  GC_bool _mark_stack_too_small;

  /* Are there collectible marked objects in the heap? */
  GC_bool _objects_are_marked;

  GC_bool _is_full_gc;

#  define GC_incremental FALSE


  /*
   * The incremental collection is in the manual VDB mode.
   * minigc: always FALSE (there is no VDB); unconditional so that the
   * uses need no fallback macro.
   */
  GC_bool _manual_vdb;

  /* Avoid the work if unreachable finalizable objects are not used. */
  /* TODO: Turn this variable into a counter. */
  GC_bool _need_unreachable_finalization;


  /* `GC_debug_malloc()` has been called, once at least. */
  GC_bool _debugging_started;

#  ifdef AO_HAVE_store
  volatile AO_t _have_errors;
#  else
  GC_bool _have_errors;
#  endif

#ifdef AO_HAVE_load_acquire
  volatile AO_t _explicit_typing_initialized;
#else
  GC_bool _explicit_typing_initialized;
#endif

  /* Indicate whether a full collection due to heap growth is needed. */
  GC_bool _need_full_gc;

#ifndef NO_CLOCK
  /*
   * Do performance measurements if set to true (e.g., accumulation of the
   * total time of full collections).
   */
  GC_bool _measure_performance;

  /*
   * Variables for world-stop average delay time statistic computation.
   * `GC_world_stopped_total_divisor` is incremented every world stop and
   * halved when reached its maximum (or upon `GC_world_stopped_total_time`
   * overflow).  In milliseconds.
   */
  /* TODO: Store the nanosecond part. */
  unsigned _world_stopped_total_time;
  unsigned _world_stopped_total_divisor;
#endif

#ifndef NO_FIND_LEAK
  unsigned _n_leaked;
#endif
  unsigned _n_smashed;

  /* Number of bytes in the accessible composite objects. */
  word _composite_in_use;

  /* Number of bytes in the accessible atomic objects. */
  word _atomic_in_use;

  /* GC number of latest successful `GC_expand_hp_inner()` call. */
  word _last_heap_growth_gc_no;

  /*
   * Number of bytes of memory reclaimed minus the number of bytes originally
   * on free lists that we had to drop.  Protected by the allocator lock.
   */
  GC_signed_word _bytes_found;

#ifndef GC_GET_HEAP_USAGE_NOT_NEEDED
  /*
   * Number of bytes reclaimed before this collection cycle; used for
   * statistics only.
   */
  word _reclaimed_bytes_before_gc;
#endif

  /* minigc: unconditional (upstream used a 0-macro without USE_MUNMAP). */
  word _unmapped_bytes;

  GC_signed_word _num_unmapped_regions;

  bottom_index *_all_nils;

  struct hblk *_scan_ptr;


  /* Note: `NULL` value means we are not inside `GC_do_blocking()` call. */
  ptr_t _blocked_sp;


  /*
   * Points to the "frame" data held in stack by the innermost
   * `GC_call_with_gc_active()`.  `NULL` if no such "frame" active.
   */
  struct GC_traced_stack_sect_s *_traced_stack_sect;


#ifdef ENABLE_TRACE
  ptr_t _trace_ptr;
#endif

#if !defined(ALWAYS_SMALL_CLEAR_STACK) && !defined(STACK_NOT_SCANNED) && !defined(THREADS)
  /*
   * Coolest stack pointer value from which we have already cleared
   * the stack.
   */
  ptr_t _min_sp;

  /*
   * The "hottest" stack pointer value we have seen recently.
   * Degrades over time.
   */
  ptr_t _high_water;
#endif

/* minigc: the noop sinks are anti-optimization devices, not collector
   state; they are process-wide globals in mark.c. */

  /* Saved number of disappearing links for stats printing. */
  size_t _old_dl_entries;
#  ifndef GC_LONG_REFS_NOT_NEEDED
  size_t _old_ll_entries;
#  endif

  size_t _mark_stack_size;

  mark_state_t _mark_state; /*< initialized to `MS_NONE` (0) */

  size_t _capacity_heap_sects;

  size_t _n_heap_sects; /*< number of separately added heap sections */

#ifdef ANY_MSWIN
  size_t _n_heap_bases; /*< see `GC_heap_bases[]` */
#endif



#ifdef NEED_PROC_MAPS
  char *_maps_buf;
  size_t _maps_buf_sz_m1;
#endif

  size_t _fo_entries;


  word _last_finalizer_notification;
#  ifndef GC_LONG_REFS_NOT_NEEDED
  struct dl_hashtbl_s _ll_hashtbl;
#  endif
  struct dl_hashtbl_s _dl_hashtbl;
  struct fnlz_roots_s _fnlz_roots;
  unsigned _log_fo_table_size;

#  ifndef GC_TOGGLE_REFS_NOT_NEEDED
  union toggle_ref_u *_toggleref_arr;
  size_t _toggleref_array_size;
  size_t _toggleref_array_capacity;
#  endif

#ifdef TRACE_BUF
  size_t _trace_buf_pos; /*< an index in the circular buffer */
#endif


  /*
   * How many consecutive collection/expansion failures?
   * Reset by `GC_allochblk()`.
   */
  unsigned _alloc_fail_count;


#ifndef NO_CLOCK
  unsigned long _full_gc_total_time; /*< in ms, may wrap */
  unsigned long _stopped_mark_total_time;
  unsigned32 _full_gc_total_ns_frac; /*< fraction of 1 ms */
  unsigned32 _stopped_mark_total_ns_frac;
#endif

#ifdef HAS_WIN32_THREADS_DISCOVERY
  /*
   * The largest index in `dll_thread_table` that was ever used plus one;
   * zero if `GC_win32_dll_threads` is false.
   */
  volatile LONG _max_thread_index_p1;
#endif

  /* Total size of registered root sections. */
  word _root_size;

  /* `GC_static_roots[0.._n_root_sets-1]` contains the valid root sets. */
  size_t _n_root_sets;


  size_t _excl_table_entries; /*< number of entries in use */

  size_t _ed_size; /*< current size of above arrays */

  size_t _avail_descr; /*< next available slot */


  /* Points to array of extended descriptors. */
  typed_ext_descr_t *_ext_descriptors;

  /*
   * Table of user-defined mark procedures.  There is a small number
   * of these, which can be referenced by `DS_PROC` mark descriptors.
   * See `gc_mark.h` file.
   */
  GC_mark_proc _mark_procs[GC_MAX_MARK_PROCS];

  /*
   * `GC_valid_offsets[i]` implies
   * `GC_modws_valid_offsets[i % sizeof(ptr_t)]`.
   */
  char _modws_valid_offsets[sizeof(ptr_t)];


#ifdef GC_READ_ENV_FILE
  /*
   * The contents of the `.gc.env` file with CR and LF replaced to '\0'.
   * `NULL` if the file is missing or empty.  Otherwise, always ends
   * with '\0' (designating the end of the file).
   */
  char *_envfile_content;

  /* Length of `GC_envfile_content` (if non-`NULL`). */
  size_t _envfile_length;
#endif

#ifndef NO_CLOCK
  /* Time at which we stopped world.  Used only by `GC_timeout_stop_func()`. */
  CLOCK_TYPE _start_time;
#endif

#ifndef ANY_MSWIN
  /*
   * The hash table header.  Used only to check whether a range
   * is already present.
   */
  struct roots *_root_index[RT_SIZE];
#endif

#ifndef NO_FIND_LEAK
  ptr_t _leaked[MAX_LEAKED];
#endif

  /*
   * List of smashed (clobbered) locations.  We defer printing these,
   * since we cannot always print them nicely with the allocator lock held.
   * We put them here instead of in `GC_arrays`, since it may be useful to
   * be able to look at them with the debugger.
   */
  ptr_t _smashed[MAX_SMASHED];

#if defined(SAVE_CALL_CHAIN) && !defined(DONT_SAVE_TO_LAST_STACK) && (!defined(REDIRECT_MALLOC) || !defined(GC_HAVE_BUILTIN_BACKTRACE))
  /*
   * Stack at last garbage collection.  Useful for debugging mysterious
   * object disappearances.  In the multi-threaded case, we currently only
   * save the calling stack.  Not supported in case of `malloc` redirection
   * because `backtrace()` may call `malloc()`.
   */
  struct callinfo _last_stack[NFRAMES];
#  define SAVE_CALLERS_TO_LAST_STACK() GC_save_callers(mctx, mctx->_last_stack)
#else
#  define SAVE_CALLERS_TO_LAST_STACK() (void)0
#endif

  /* Free list for `NORMAL` objects. */
  void *_objfreelist[MAXOBJGRANULES + 1];

  /* Free list for atomic objects. */
  void *_aobjfreelist[MAXOBJGRANULES + 1];

  /*
   * Uncollectible but traced objects.  Objects on this and `_auobjfreelist`
   * are always marked, except during garbage collections.
   */
  void *_uobjfreelist[MAXOBJGRANULES + 1];

#ifdef GC_ATOMIC_UNCOLLECTABLE
  /* Atomic uncollectible but traced objects. */
  void *_auobjfreelist[MAXOBJGRANULES + 1];
#endif

  /*
   * Number of granules to allocate when asked for a certain number of bytes
   * (plus `EXTRA_BYTES`).  Should be accessed with the allocator lock held.
   */
  size_t _size_map[MAXOBJBYTES + 1];

#ifndef MARK_BIT_PER_OBJ
  /*
   * If the element is not `NULL`, then it points to a map of valid object
   * addresses.  `GC_obj_map[lg][i]` is `i % lg`.  This is now used purely
   * to replace a division in the marker by a table lookup.
   * `GC_obj_map[0]` is used for large objects and contains all nonzero
   * entries.  This gets us out of the marker fast path without an extra test.
   */
  hb_map_entry_t *_obj_map[MAXOBJGRANULES + 1];

#  define OBJ_MAP_LEN BYTES_TO_GRANULES(HBLKSIZE)
#endif

#define VALID_OFFSET_SZ HBLKSIZE
  /*
   * A nonzero `GC_valid_offsets[i]` means `i` is registered as
   * a displacement.
   */
  char _valid_offsets[VALID_OFFSET_SZ];



  /* Heap segments potentially containing client objects. */
  struct HeapSect *_heap_sects;


#ifdef ANY_MSWIN
  /* Start address of memory regions obtained from OS. */
  ptr_t _heap_bases[MAX_HEAP_SECTS];
#endif


  struct roots _static_roots[MAX_ROOT_SETS];

  /* Array of exclusions, ascending address order. */
  struct exclusion _excl_table[MAX_EXCLUSIONS];

  /*
   * The block header index.  Each entry points to a `bottom_index` entity.
   * On a 32-bit machine, it points to the index for a set of the high-order
   * bits equal to the index.  For longer addresses, we hash the high-order
   * bits to compute the index in `GC_top_index`, and each entry points to
   * a hash chain.  The last entry in each chain is `GC_all_nils`.
   */
  bottom_index *_top_index[TOP_SZ];

#if defined(DYNAMIC_LOADING) && !defined(ANY_MSWIN) && !defined(USE_PROC_FOR_LIBRARIES) && defined(HAVE_DL_ITERATE_PHDR)
/*
 * Instead of registering `PT_LOAD` sections directly, we keep them in
 * a temporary list, and filter them by excluding `PT_GNU_RELRO` segments.
 * Processing `PT_GNU_RELRO` sections with `GC_exclude_static_roots` instead
 * would be superficially cleaner.  But it runs into trouble if a client
 * registers an overlapping segment, which unfortunately seems quite
 * possible.
 */
  size_t _n_load_segs;
  GC_bool _load_segs_overflow_warned;
  struct load_segment_s _load_segs[MAX_LOAD_SEGS];
#endif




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

#endif /* GC_ARENA_H */
