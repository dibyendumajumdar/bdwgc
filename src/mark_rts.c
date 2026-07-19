/*
 * Copyright 1988, 1989 Hans-J. Boehm, Alan J. Demers
 * Copyright (c) 1991-1994 by Xerox Corporation.  All rights reserved.
 * Copyright (c) 2009-2025 Ivan Maidanski
 *
 * THIS MATERIAL IS PROVIDED AS IS, WITH ABSOLUTELY NO WARRANTY EXPRESSED
 * OR IMPLIED.  ANY USE IS AT YOUR OWN RISK.
 *
 * Permission is hereby granted to use or copy this program
 * for any purpose, provided the above notices are retained on all copies.
 * Permission to modify the code and to distribute modified code is granted,
 * provided the above notices are retained, and a notice that the code was
 * modified is included with the above copyright notice.
 */

#include "private/gc_priv.h"


/*
 * Data structure for list of root sets.
 * We keep a hash table, so that we can filter out duplicate additions.
 * Under Win32, we need to do a better job of filtering overlaps, so
 * we resort to sequential search, and pay the price.
 */

/* Register dynamic library data segments. */
/* minigc: GC_no_dls moved into mgc_arena (per-arena root policy). */

#if !defined(NO_DEBUGGING) || defined(GC_ASSERTIONS)
GC_INNER word
GC_compute_root_size(struct mgc_arena *mctx)
{
  size_t i;
  word size = 0;

  for (i = 0; i < mctx->_n_root_sets; i++) {
    size += (word)(mctx->_static_roots[i].r_end - mctx->_static_roots[i].r_start);
  }
  return size;
}
#endif /* !NO_DEBUGGING || GC_ASSERTIONS */


#ifndef ANY_MSWIN
GC_INLINE size_t
rt_hash(struct mgc_arena *mctx, ptr_t addr)
{
  word val = ADDR(addr);

#  if CPP_WORDSZ > 4 * LOG_RT_SIZE
#    if CPP_WORDSZ > 8 * LOG_RT_SIZE
  val ^= val >> (8 * LOG_RT_SIZE);
#    endif
  val ^= val >> (4 * LOG_RT_SIZE);
#  endif
  val ^= val >> (2 * LOG_RT_SIZE);
  return (size_t)((val >> LOG_RT_SIZE) ^ val) & (RT_SIZE - 1);
}

GC_INNER void *
GC_roots_present(struct mgc_arena *mctx, ptr_t b)
{
  size_t h;
  struct roots *p;

  GC_ASSERT(I_HOLD_READER_LOCK());
  h = rt_hash(mctx, b);
  for (p = mctx->_root_index[h]; p != NULL; p = p->r_next) {
    if (p->r_start == (ptr_t)b)
      break;
  }
  return p;
}

/* Add the given root structure to the index. */
GC_INLINE void
add_roots_to_index(struct mgc_arena *mctx, struct roots *p)
{
  size_t h = rt_hash(mctx, p->r_start);

  p->r_next = mctx->_root_index[h];
  mctx->_root_index[h] = p;
}
#endif /* !ANY_MSWIN */

GC_INNER void
GC_add_roots_ctx(struct mgc_arena *mctx, void *b, void *e)
{
  if (UNLIKELY(!mctx->_is_initialized))
    GC_init_ctx(mctx);
  LOCK();
  GC_add_roots_inner(mctx, (ptr_t)b, (ptr_t)e, FALSE);
  UNLOCK();
}

GC_INNER void
GC_add_roots_inner(struct mgc_arena *mctx, ptr_t b, ptr_t e, GC_bool tmp)
{
  GC_ASSERT(I_HOLD_LOCK());
  GC_ASSERT(b != NULL && ADDR_GE(e, b));
  b = PTR_ALIGN_UP(b, ALIGNMENT);
  e = PTR_ALIGN_DOWN(e, ALIGNMENT);
  if (ADDR_GE(b, e)) {
    /* Nothing to do. */
    return;
  }

#ifdef ANY_MSWIN
  /*
   * Spend the time to ensure that there are no overlapping or adjacent
   * intervals.  This could be done faster with e.g. a balanced tree.
   * But the execution time here is virtually guaranteed to be dominated
   * by the time it takes to scan the roots.
   */
  {
    size_t i;
    struct roots *old = NULL; /*< initialized to prevent warning */

    for (i = 0; i < mctx->_n_root_sets; i++) {
      old = mctx->_static_roots + i;
      if (ADDR_GE(old->r_end, b) && ADDR_GE(e, old->r_start)) {
        if (ADDR_LT(b, old->r_start)) {
          mctx->_root_size += (word)(old->r_start - b);
          old->r_start = b;
        }
        if (ADDR_LT(old->r_end, e)) {
          mctx->_root_size += (word)(e - old->r_end);
          old->r_end = e;
        }
        old->r_tmp &= tmp;
        break;
      }
    }
    if (i < mctx->_n_root_sets) {
      /* Merge other overlapping intervals. */
      struct roots *other;

      for (i++; i < mctx->_n_root_sets; i++) {
        other = mctx->_static_roots + i;
        b = other->r_start;
        e = other->r_end;
        if (ADDR_GE(old->r_end, b) && ADDR_GE(e, old->r_start)) {
          if (ADDR_LT(b, old->r_start)) {
            mctx->_root_size += (word)(old->r_start - b);
            old->r_start = b;
          }
          if (ADDR_LT(old->r_end, e)) {
            mctx->_root_size += (word)(e - old->r_end);
            old->r_end = e;
          }
          old->r_tmp &= other->r_tmp;
          /* Delete this entry. */
          mctx->_root_size -= (word)(other->r_end - other->r_start);
          other->r_start = mctx->_static_roots[mctx->_n_root_sets - 1].r_start;
          other->r_end = mctx->_static_roots[mctx->_n_root_sets - 1].r_end;
          mctx->_n_root_sets--;
        }
      }
      return;
    }
  }
#else
  {
    struct roots *old = (struct roots *)GC_roots_present(mctx, b);

    if (old != NULL) {
      if (ADDR_GE(old->r_end, e)) {
        old->r_tmp &= tmp;
        /* Already there. */
        return;
      }
      if (old->r_tmp == tmp || !tmp) {
        /* Extend the existing root. */
        mctx->_root_size += (word)(e - old->r_end);
        old->r_end = e;
        old->r_tmp = tmp;
        return;
      }
      b = old->r_end;
    }
  }
#endif
  if (mctx->_n_root_sets == MAX_ROOT_SETS) {
    ABORT("Too many root sets");
  }

#ifdef DEBUG_ADD_DEL_ROOTS
  GC_log_printf("Adding data root section %u: %p .. %p%s\n",
                (unsigned)mctx->_n_root_sets, (void *)b, (void *)e,
                tmp ? " (temporary)" : "");
#endif
  mctx->_static_roots[mctx->_n_root_sets].r_start = (ptr_t)b;
  mctx->_static_roots[mctx->_n_root_sets].r_end = (ptr_t)e;
  mctx->_static_roots[mctx->_n_root_sets].r_tmp = tmp;
#ifndef ANY_MSWIN
  mctx->_static_roots[mctx->_n_root_sets].r_next = NULL;
  add_roots_to_index(mctx, mctx->_static_roots + mctx->_n_root_sets);
#endif
  mctx->_root_size += (word)(e - b);
  mctx->_n_root_sets++;
}

GC_INNER void
GC_clear_roots_ctx(struct mgc_arena *mctx)
{
  if (UNLIKELY(!mctx->_is_initialized))
    GC_init_ctx(mctx);
  LOCK();
  mctx->_n_root_sets = 0;
  mctx->_root_size = 0;
#ifndef ANY_MSWIN
  BZERO(mctx->_root_index, sizeof(mctx->_root_index));
#endif
#ifdef DEBUG_ADD_DEL_ROOTS
  GC_log_printf("Clear all data root sections\n");
#endif
  UNLOCK();
}

STATIC
void
GC_remove_root_at_pos(struct mgc_arena *mctx, size_t i)
{
  GC_ASSERT(I_HOLD_LOCK());
  GC_ASSERT(i < mctx->_n_root_sets);
#ifdef DEBUG_ADD_DEL_ROOTS
  GC_log_printf("Remove data root section at %u: %p .. %p%s\n", (unsigned)i,
                (void *)mctx->_static_roots[i].r_start,
                (void *)mctx->_static_roots[i].r_end,
                mctx->_static_roots[i].r_tmp ? " (temporary)" : "");
#endif
  mctx->_root_size
      -= (word)(mctx->_static_roots[i].r_end - mctx->_static_roots[i].r_start);
  mctx->_static_roots[i].r_start = mctx->_static_roots[mctx->_n_root_sets - 1].r_start;
  mctx->_static_roots[i].r_end = mctx->_static_roots[mctx->_n_root_sets - 1].r_end;
  mctx->_static_roots[i].r_tmp = mctx->_static_roots[mctx->_n_root_sets - 1].r_tmp;
  mctx->_n_root_sets--;
}

#ifndef ANY_MSWIN
STATIC void
GC_rebuild_root_index(struct mgc_arena *mctx)
{
  size_t i;

  BZERO(mctx->_root_index, sizeof(mctx->_root_index));
  for (i = 0; i < mctx->_n_root_sets; i++)
    add_roots_to_index(mctx, mctx->_static_roots + i);
}
#endif /* !ANY_MSWIN */

#if defined(ANY_MSWIN) || defined(DYNAMIC_LOADING)
STATIC void
GC_remove_tmp_roots(struct mgc_arena *mctx)
{
  size_t i;
#  ifndef ANY_MSWIN
  size_t old_n_roots = mctx->_n_root_sets;
#  endif

  GC_ASSERT(I_HOLD_LOCK());
  for (i = 0; i < mctx->_n_root_sets;) {
    if (mctx->_static_roots[i].r_tmp) {
      GC_remove_root_at_pos(mctx, i);
    } else {
      i++;
    }
  }
#  ifndef ANY_MSWIN
  if (mctx->_n_root_sets < old_n_roots)
    GC_rebuild_root_index(mctx);
#  endif
}
#endif /* ANY_MSWIN || DYNAMIC_LOADING */

STATIC void GC_remove_roots_inner(struct mgc_arena *mctx, ptr_t b, ptr_t e);

GC_INNER void
GC_remove_roots_ctx(struct mgc_arena *mctx, void *b, void *e)
{
  /* A quick check whether has nothing to do. */
  if (ADDR_GE(PTR_ALIGN_UP((ptr_t)b, ALIGNMENT),
              PTR_ALIGN_DOWN((ptr_t)e, ALIGNMENT)))
    return;

  LOCK();
  GC_remove_roots_inner(mctx, (ptr_t)b, (ptr_t)e);
  UNLOCK();
}

STATIC void
GC_remove_roots_inner(struct mgc_arena *mctx, ptr_t b, ptr_t e)
{
  size_t i;
#ifndef ANY_MSWIN
  size_t old_n_roots = mctx->_n_root_sets;
#endif

  GC_ASSERT(I_HOLD_LOCK());
  for (i = 0; i < mctx->_n_root_sets;) {
    if (ADDR_GE(mctx->_static_roots[i].r_start, b)
        && ADDR_GE(e, mctx->_static_roots[i].r_end)) {
      GC_remove_root_at_pos(mctx, i);
    } else {
      i++;
    }
  }
#ifndef ANY_MSWIN
  if (mctx->_n_root_sets < old_n_roots)
    GC_rebuild_root_index(mctx);
#endif
}



GC_INNER ptr_t
GC_approx_sp(struct mgc_arena *mctx)
{
  volatile ptr_t sp;

  /*
   * This also forces stack to grow if necessary.  Otherwise the later
   * accesses might cause the kernel to think we are doing something wrong.
   */
  STORE_APPROX_SP_TO(sp);
  return (/* no volatile */ ptr_t)sp;
}

GC_INNER void
GC_clear_exclusion_table_ctx(struct mgc_arena *mctx)
{
#ifdef DEBUG_ADD_DEL_ROOTS
  GC_log_printf("Clear static root exclusions (%u elements)\n",
                (unsigned)mctx->_excl_table_entries);
#endif
  mctx->_excl_table_entries = 0;
}

/*
 * Return the first exclusion range that includes an address not lower
 * than `start_addr`.
 */
STATIC struct exclusion *
GC_next_exclusion(struct mgc_arena *mctx, ptr_t start_addr)
{
  size_t low = 0;
  size_t high;

  if (UNLIKELY(0 == mctx->_excl_table_entries))
    return NULL;
  high = mctx->_excl_table_entries - 1;
  while (high > low) {
    size_t mid = (low + high) >> 1;

    /* `low` <= `mid` < `high`. */
    if (ADDR_GE(start_addr, mctx->_excl_table[mid].e_end)) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  if (ADDR_GE(start_addr, mctx->_excl_table[low].e_end))
    return NULL;

  return mctx->_excl_table + low;
}

GC_INNER void
GC_exclude_static_roots_inner(struct mgc_arena *mctx, ptr_t start, ptr_t finish)
{
  struct exclusion *next;
  size_t next_index;

  GC_ASSERT(I_HOLD_LOCK());
  GC_ASSERT(start != NULL && ADDR_LT(start, finish));
  ASSERT_ALIGNMENT(start);

  next = GC_next_exclusion(mctx, start);
  if (next != NULL) {
    if (ADDR_LT(next->e_start, finish)) {
      /* Incomplete error check. */
      ABORT("Exclusion ranges overlap");
    }
    if (ADDR(next->e_start) == ADDR(finish)) {
      /* Extend old range backwards. */
      next->e_start = start;
#ifdef DEBUG_ADD_DEL_ROOTS
      GC_log_printf("Updating static root exclusion to %p .. %p\n",
                    (void *)start, (void *)next->e_end);
#endif
      return;
    }
  }

  next_index = mctx->_excl_table_entries;
  if (next_index >= MAX_EXCLUSIONS)
    ABORT("Too many exclusions");
  if (next != NULL) {
    size_t i;

    next_index = (size_t)(next - mctx->_excl_table);
    for (i = mctx->_excl_table_entries; i > next_index; --i) {
      mctx->_excl_table[i] = mctx->_excl_table[i - 1];
    }
  }
#ifdef DEBUG_ADD_DEL_ROOTS
  GC_log_printf("Adding static root exclusion at %u: %p .. %p\n",
                (unsigned)next_index, (void *)start, (void *)finish);
#endif
  mctx->_excl_table[next_index].e_start = start;
  mctx->_excl_table[next_index].e_end = finish;
  ++mctx->_excl_table_entries;
}

GC_INNER void
GC_exclude_static_roots_ctx(struct mgc_arena *mctx, void *b, void *e)
{
  if (b == e) {
    /* Nothing to exclude. */
    return;
  }

  /* Round boundaries in direction reverse to that of `GC_add_roots`. */
#if ALIGNMENT > 1
  b = PTR_ALIGN_DOWN((ptr_t)b, ALIGNMENT);
  e = UNLIKELY(ADDR(e) > ~(word)(ALIGNMENT - 1))
          ? PTR_ALIGN_DOWN((ptr_t)e, ALIGNMENT) /*< overflow */
          : PTR_ALIGN_UP((ptr_t)e, ALIGNMENT);
#endif

  LOCK();
  GC_exclude_static_roots_inner(mctx, (ptr_t)b, (ptr_t)e);
  UNLOCK();
}

#  define GC_PUSH_CONDITIONAL(b, t, all) GC_push_conditional_static(mctx, b, t, all)

/* Invoke `GC_push_conditional` on ranges that are not excluded. */
STATIC void
GC_push_conditional_with_exclusions(struct mgc_arena *mctx, ptr_t bottom, ptr_t top, GC_bool all)
{
  while (ADDR_LT(bottom, top)) {
    struct exclusion *next = GC_next_exclusion(mctx, bottom);
    ptr_t excl_start = top;

    if (next != NULL) {
      if (ADDR_GE(next->e_start, top)) {
        next = NULL;
      } else {
        excl_start = next->e_start;
      }
    }
    if (ADDR_LT(bottom, excl_start))
      GC_PUSH_CONDITIONAL(bottom, excl_start, all);
    if (NULL == next)
      break;
    bottom = next->e_end;
  }
}



#ifndef STACK_NOT_SCANNED

/*
 * Similar to `GC_push_all_eager`, but only the part hotter than
 * `cold_gc_frame` is scanned immediately.  Needed to ensure that
 * callee-save registers are not missed.  Treats all interior pointers
 * as valid and scans part of the area immediately, to make sure that
 * saved register values are not lost.  `cold_gc_frame` delimits the
 * stack section that must be scanned eagerly; a `NULL` value indicates
 * that no eager scanning is needed.  We do not need to worry about
 * the manual VDB case here, since this is only called in the
 * single-threaded case.  We assume that we cannot collect between
 * an assignment and the corresponding `GC_dirty()` call.
 */
STATIC void
GC_push_all_stack_partially_eager(struct mgc_arena *mctx, ptr_t bottom, ptr_t top, ptr_t cold_gc_frame)
{
#    if (!defined(NEED_FIXUP_POINTER) || defined(DYNAMIC_POINTER_MASK)) && !defined(NO_ALL_INTERIOR_POINTERS)
  if (GC_all_interior_pointers
#      ifdef DYNAMIC_POINTER_MASK
      && mctx->_pointer_mask == GC_WORD_MAX && 0 == mctx->_pointer_shift
#      endif
  ) {
    /*
     * Push the hot end of the stack eagerly, so that register values saved
     * inside GC frames are marked before they disappear.  The rest of the
     * marking can be deferred until later.
     */
    if (NULL == cold_gc_frame) {
      GC_push_all_stack(mctx, bottom, top);
      return;
    }
    GC_ASSERT(ADDR_GE(cold_gc_frame, bottom) && ADDR_GE(top, cold_gc_frame));
#      ifdef STACK_GROWS_UP
    GC_push_all_ctx(mctx, bottom, cold_gc_frame + sizeof(ptr_t));
    GC_push_all_eager_ctx(mctx, cold_gc_frame, top);
#      else
    GC_push_all_ctx(mctx, cold_gc_frame - sizeof(ptr_t), top);
    GC_push_all_eager_ctx(mctx, bottom, cold_gc_frame);
#      endif
  } else
#    endif
  /* else */ {
    GC_push_all_eager_ctx(mctx, bottom, top);
    UNUSED_ARG(cold_gc_frame);
  }
#    ifdef TRACE_BUF
  GC_add_trace_entry(mctx, "GC_push_all_stack", bottom, top);
#    endif
}

/* Similar to `GC_push_all_stack_sections()` but also uses `cold_gc_frame`. */
STATIC void
GC_push_all_stack_part_eager_sections(struct mgc_arena *mctx, 
    ptr_t lo /* top */, ptr_t hi /* bottom */, ptr_t cold_gc_frame,
    struct GC_traced_stack_sect_s *traced_stack_sect)
{
  GC_ASSERT(traced_stack_sect == NULL || cold_gc_frame == NULL
            || HOTTER_THAN(cold_gc_frame, (ptr_t)traced_stack_sect));

  while (traced_stack_sect != NULL) {
    GC_ASSERT(HOTTER_THAN(lo, (ptr_t)traced_stack_sect));
#    ifdef STACK_GROWS_UP
    GC_push_all_stack_partially_eager(mctx, (ptr_t)traced_stack_sect, lo,
                                      cold_gc_frame);
#    else
    GC_push_all_stack_partially_eager(mctx, lo, (ptr_t)traced_stack_sect,
                                      cold_gc_frame);
#    endif
    lo = traced_stack_sect->saved_stack_ptr;
    GC_ASSERT(lo != NULL);
    traced_stack_sect = traced_stack_sect->prev;
    /* Note: use at most once. */
    cold_gc_frame = NULL;
  }

  GC_ASSERT(!HOTTER_THAN(hi, lo));
#    ifdef STACK_GROWS_UP
  /* We got them backwards! */
  GC_push_all_stack_partially_eager(mctx, hi, lo, cold_gc_frame);
#    else
  GC_push_all_stack_partially_eager(mctx, lo, hi, cold_gc_frame);
#    endif
}

/*
 * Push enough of the current stack eagerly to ensure that callee-save
 * registers saved in GC frames are scanned.  In the single-threaded case,
 * schedule the entire stack for scanning.  The 2nd argument (`context`)
 * is a pointer to the (possibly `NULL`) thread context, for (currently
 * hypothetical) more precise stack scanning.  In the presence of threads,
 * push enough of the current stack to ensure that callee-save registers
 * saved in collector frames have been seen.
 */
/* TODO: Merge it with per-thread stuff. */
STATIC void
GC_push_current_stack(struct mgc_arena *mctx, ptr_t cold_gc_frame,
                      void *context)
{
  UNUSED_ARG(context);
  GC_ASSERT(I_HOLD_LOCK());
  GC_push_all_stack_part_eager_sections(mctx, GC_approx_sp(mctx), GC_stackbottom,
                                        cold_gc_frame, mctx->_traced_stack_sect);
}

struct custom_push_data {
  GC_custom_push_proc push_all;
  void *cd;
  const struct GC_stack_base *sb;
};


static void
custom_push_current_stack(struct mgc_arena *mctx, ptr_t arg, void *context)
{
  ptr_t lo = GC_approx_sp(mctx);
  const struct custom_push_data *pdata = (const struct custom_push_data *)arg;
  const struct GC_stack_base *sb = pdata->sb;
  ptr_t hi = (ptr_t)sb->mem_base;

  UNUSED_ARG(context);
  /* TODO: Handle `GC_all_interior_pointers`. */

  GC_ASSERT((ADDR(lo) & (ALIGNMENT - 1)) == 0);
  /* TODO: `hi` should be already aligned too. */
#  ifdef STACK_GROWS_UP
  pdata->push_all((void **)PTR_ALIGN_UP(hi, ALIGNMENT), (void **)lo, pdata->cd,
                  GC_CUSTOM_PUSH_HINT_EAGER);
#  else
  pdata->push_all((void **)lo, (void **)PTR_ALIGN_DOWN(hi, ALIGNMENT),
                  pdata->cd, GC_CUSTOM_PUSH_HINT_EAGER);
#  endif

}

STATIC void
GC_push_regs_and_stack(struct mgc_arena *mctx, ptr_t cold_gc_frame)
{
  GC_ASSERT(I_HOLD_LOCK());
  GC_with_callee_saves_pushed(mctx, GC_push_current_stack, cold_gc_frame);
}

#endif /* !STACK_NOT_SCANNED */

GC_INNER void
GC_custom_push_regs_and_stack_ctx(struct mgc_arena *mctx, GC_custom_push_proc fn, void *client_data, const struct GC_stack_base *sb, void *cold_gc_frame)
{
#ifndef STACK_NOT_SCANNED
  struct custom_push_data data;

  GC_ASSERT(sb->mem_base != NULL);
  data.push_all = fn;
  data.cd = client_data;
  data.sb = sb;
  GC_with_callee_saves_pushed(mctx, custom_push_current_stack, (ptr_t)(&data));
#else
  UNUSED_ARG(fn);
  UNUSED_ARG(client_data);
  UNUSED_ARG(sb);
#endif
  UNUSED_ARG(cold_gc_frame);
}

GC_INNER void (*GC_push_typed_structures)(void) = 0;

GC_INNER void
GC_cond_register_dynamic_libraries(struct mgc_arena *mctx)
{
  GC_ASSERT(I_HOLD_LOCK());
#if defined(DYNAMIC_LOADING) && !defined(MSWIN_XBOX1) || defined(ANY_MSWIN)
  GC_remove_tmp_roots(mctx);
  if (!mctx->no_dls)
    GC_register_dynamic_libraries(mctx);
#else
  mctx->no_dls = TRUE;
#endif
}

GC_INNER void
GC_push_roots(struct mgc_arena *mctx, GC_bool all, ptr_t cold_gc_frame)
{
  size_t i;
  unsigned kind;

  GC_ASSERT(I_HOLD_LOCK());

  /* The initialization is needed for `GC_push_all_stacks`. */
  GC_ASSERT(mctx->_is_initialized);

  /*
   * Next push static data.  This must happen early on, since it is not
   * robust against mark stack overflow.  Re-register dynamic libraries,
   * in case one got added.  There is some argument for doing this as late
   * as possible, especially on Win32, where it can change asynchronously.
   * In those cases, we do it here.  But on other platforms, it is not safe
   * with the world stopped, so we do it earlier.
   */
#if !defined(REGISTER_LIBRARIES_EARLY)
  GC_cond_register_dynamic_libraries(mctx);
#endif

  /* Mark everything in static data areas. */
  for (i = 0; i < mctx->_n_root_sets; i++) {
    GC_push_conditional_with_exclusions(mctx, mctx->_static_roots[i].r_start,
                                        mctx->_static_roots[i].r_end, all);
  }

  /*
   * Mark all free-list header blocks, if those were allocated from
   * the garbage-collected heap.  This makes sure they do not disappear
   * if we are not marking from static data.  It also saves us the trouble
   * of scanning them, and possibly that of marking the free lists.
   */
  for (kind = 0; kind < mctx->n_kinds; kind++) {
    const void *base = GC_base_ctx(mctx, mctx->obj_kinds[kind].ok_freelist);

    if (base != NULL) {
      GC_set_mark_bit_ctx(mctx, base);
    }
  }

  /*
   * Mark from the collector internal roots if those might otherwise
   * have been excluded.
   */
  GC_push_reclaim_structures(mctx);
  GC_push_finalizer_structures_ctx(mctx);
  if (GC_push_typed_structures) {
    GC_push_typed_structures();
  }


  /*
   * Now traverse stacks, and mark from register contents.
   * These must be done last, since they can legitimately overflow
   * the mark stack.  This is usually done by saving the current
   * context on the stack, and then just tracing from the stack.
   */
#ifdef STACK_NOT_SCANNED
  UNUSED_ARG(cold_gc_frame);
#else
  GC_push_regs_and_stack(mctx, cold_gc_frame);
#endif

  if (GC_push_other_roots != 0) {
    /*
     * In the multi-threaded case, this also pushes thread stacks.
     * Note that without the interior pointers recognition lots of stuff
     * may have already been pushed, and this should be careful about
     * mark stack overflows.
     */
    (*GC_push_other_roots)();
  }
}
