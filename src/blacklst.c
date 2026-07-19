/*
 * Copyright 1988, 1989 Hans-J. Boehm, Alan J. Demers
 * Copyright (c) 1991-1994 by Xerox Corporation.  All rights reserved.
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

#ifndef NO_BLACK_LISTING

/*
 * We maintain several hash tables of `hblk` entities that have had false
 * hits.  Each contains one bit per hash bucket.  If any page in the bucket
 * has had a false hit, we assume that all of them have.
 * See the definition of `page_hash_table` in `gc_priv.h` file.
 * False hits from the stack(s) are much more dangerous than false hits
 * from elsewhere, since the former can pin a large object that spans the
 * block, even though it does not start on the dangerous block.
 */

/*
 * Externally callable routines are:
 *   - `GC_add_to_black_list_normal`,
 *   - `GC_add_to_black_list_stack`,
 *   - `GC_promote_black_lists`.
 */

STATIC void
GC_clear_bl(struct mgc_arena *mctx, word *bl)
{
  BZERO(bl, sizeof(page_hash_table));
}

STATIC void
GC_copy_bl(struct mgc_arena *mctx, const word *old, word *dest)
{
  BCOPY(old, dest, sizeof(page_hash_table));
}

#  ifdef PRINT_BLACK_LIST
STATIC void
GC_print_blacklisted_ptr(struct mgc_arena *mctx, ptr_t p, ptr_t source, const char *kind_str)
{
  ptr_t base = (ptr_t)GC_base_ctx(mctx, source);

  if (NULL == base) {
    GC_err_printf("Black listing (%s) %p referenced from %p in %s\n", kind_str,
                  (void *)p, (void *)source,
                  NULL != source ? "root set" : "register");
  } else {
    /*
     * FIXME: We cannot call the debug variant of `GC_print_heap_obj`
     * (with `PRINT_CALL_CHAIN`) here because the allocator lock is held
     * and the world is stopped.
     */
    GC_err_printf("Black listing (%s) %p referenced from %p in"
                  " object at %p of appr. %lu bytes\n",
                  kind_str, (void *)p, (void *)source, (void *)base,
                  (unsigned long)GC_size_ctx(mctx, base));
  }
}
#  endif /* PRINT_BLACK_LIST */

GC_INNER void
GC_bl_init_no_interiors(struct mgc_arena *mctx)
{
  GC_ASSERT(I_HOLD_LOCK());
  if (NULL == mctx->_incomplete_normal_bl) {
    mctx->_old_normal_bl = (word *)GC_scratch_alloc(mctx, sizeof(page_hash_table));
    mctx->_incomplete_normal_bl
        = (word *)GC_scratch_alloc(mctx, sizeof(page_hash_table));
    if (NULL == mctx->_old_normal_bl || NULL == mctx->_incomplete_normal_bl) {
      GC_err_printf("Insufficient memory for black list\n");
      EXIT();
    }
    GC_clear_bl(mctx, mctx->_old_normal_bl);
    GC_clear_bl(mctx, mctx->_incomplete_normal_bl);
  }
}

GC_INNER void
GC_bl_init(struct mgc_arena *mctx)
{
  GC_ASSERT(I_HOLD_LOCK());
  mctx->_black_list_spacing = MINHINCR * HBLKSIZE; /*< initial guess */
  if (!GC_all_interior_pointers) {
    GC_bl_init_no_interiors(mctx);
  }
  GC_ASSERT(NULL == mctx->_old_stack_bl && NULL == mctx->_incomplete_stack_bl);
  mctx->_old_stack_bl = (word *)GC_scratch_alloc(mctx, sizeof(page_hash_table));
  mctx->_incomplete_stack_bl = (word *)GC_scratch_alloc(mctx, sizeof(page_hash_table));
  if (NULL == mctx->_old_stack_bl || NULL == mctx->_incomplete_stack_bl) {
    GC_err_printf("Insufficient memory for black list\n");
    EXIT();
  }
  GC_clear_bl(mctx, mctx->_old_stack_bl);
  GC_clear_bl(mctx, mctx->_incomplete_stack_bl);
}

static word compute_total_stack_black_listed(struct mgc_arena *mctx);

GC_INNER void
GC_promote_black_lists(struct mgc_arena *mctx)
{
  word *very_old_normal_bl = mctx->_old_normal_bl;
  word *very_old_stack_bl = mctx->_old_stack_bl;
  word total_stack_black_listed; /*< number of bytes on stack blacklist */

  GC_ASSERT(I_HOLD_LOCK());
  mctx->_old_normal_bl = mctx->_incomplete_normal_bl;
  mctx->_old_stack_bl = mctx->_incomplete_stack_bl;
  if (!GC_all_interior_pointers) {
    GC_clear_bl(mctx, very_old_normal_bl);
  }
  GC_clear_bl(mctx, very_old_stack_bl);
  mctx->_incomplete_normal_bl = very_old_normal_bl;
  mctx->_incomplete_stack_bl = very_old_stack_bl;
  total_stack_black_listed = compute_total_stack_black_listed(mctx);
  GC_VERBOSE_LOG_PRINTF(
      "%lu bytes in heap blacklisted for interior pointers\n",
      (unsigned long)total_stack_black_listed);
  if (total_stack_black_listed != 0)
    mctx->_black_list_spacing
        = HBLKSIZE * (mctx->_heapsize / total_stack_black_listed);
  if (mctx->_black_list_spacing < 3 * HBLKSIZE)
    mctx->_black_list_spacing = 3 * HBLKSIZE;
  if (mctx->_black_list_spacing > MAXHINCR * HBLKSIZE) {
    /*
     * Make it easier to allocate really huge blocks, which otherwise may
     * have problems with nonuniform blacklist distributions.
     * This way we should always succeed immediately after growing the heap.
     */
    mctx->_black_list_spacing = MAXHINCR * HBLKSIZE;
  }
}

GC_INNER void
GC_unpromote_black_lists(struct mgc_arena *mctx)
{
  if (!GC_all_interior_pointers) {
    GC_copy_bl(mctx, mctx->_old_normal_bl, mctx->_incomplete_normal_bl);
  }
  GC_copy_bl(mctx, mctx->_old_stack_bl, mctx->_incomplete_stack_bl);
}

/*
 * It is safe to set a bit in a blacklist even without synchronization,
 * the only drawback is that we might have to redo black-listing sometimes.
 */
#    define backlist_set_pht_entry_from_index(bl, index) set_pht_entry_from_index(bl, index)

#  ifdef PRINT_BLACK_LIST
GC_INNER void
GC_add_to_black_list_normal(struct mgc_arena *mctx, ptr_t p, ptr_t source)
#  else
GC_INNER void
GC_add_to_black_list_normal(struct mgc_arena *mctx, ptr_t p)
#  endif
{
  GC_ASSERT(I_HOLD_LOCK());
  if (mctx->_modws_valid_offsets[ADDR(p) & (sizeof(ptr_t) - 1)]) {
    size_t index = PHT_HASH(p);

    if (NULL == HDR(p) || get_pht_entry_from_index(mctx->_old_normal_bl, index)) {
#  ifdef PRINT_BLACK_LIST
      if (!get_pht_entry_from_index(mctx->_incomplete_normal_bl, index)) {
        GC_print_blacklisted_ptr(mctx, p, source, "normal");
      }
#  endif
      backlist_set_pht_entry_from_index(mctx->_incomplete_normal_bl, index);
    } else {
      /*
       * This is probably just an interior pointer to an allocated object,
       * and is not worth black listing.
       */
    }
  }
}

#  ifdef PRINT_BLACK_LIST
GC_INNER void
GC_add_to_black_list_stack(struct mgc_arena *mctx, ptr_t p, ptr_t source)
#  else
GC_INNER void
GC_add_to_black_list_stack(struct mgc_arena *mctx, ptr_t p)
#  endif
{
  size_t index = PHT_HASH(p);

  GC_ASSERT(I_HOLD_LOCK());
  if (NULL == HDR(p) || get_pht_entry_from_index(mctx->_old_stack_bl, index)) {
#  ifdef PRINT_BLACK_LIST
    if (!get_pht_entry_from_index(mctx->_incomplete_stack_bl, index)) {
      GC_print_blacklisted_ptr(mctx, p, source, "stack");
    }
#  endif
    backlist_set_pht_entry_from_index(mctx->_incomplete_stack_bl, index);
  }
}

#endif /* !NO_BLACK_LISTING */

GC_INNER struct GC_hblk_s *
GC_is_black_listed_ctx(struct mgc_arena *mctx, struct GC_hblk_s *h, size_t len)
{
#ifdef NO_BLACK_LISTING
  UNUSED_ARG(h);
  UNUSED_ARG(len);
#else
  size_t index = PHT_HASH(h);
  size_t i, nblocks;

  if (!GC_all_interior_pointers
      && (get_pht_entry_from_index(mctx->_old_normal_bl, index)
          || get_pht_entry_from_index(mctx->_incomplete_normal_bl, index))) {
    return h + 1;
  }

  nblocks = divHBLKSZ(len);
  for (i = 0;;) {
    if (0 == mctx->_old_stack_bl[divWORDSZ(index)]
        && 0 == mctx->_incomplete_stack_bl[divWORDSZ(index)]) {
      /* An easy case. */
      i += CPP_WORDSZ - modWORDSZ(index);
    } else {
      if (get_pht_entry_from_index(mctx->_old_stack_bl, index)
          || get_pht_entry_from_index(mctx->_incomplete_stack_bl, index)) {
        return &h[i + 1];
      }
      i++;
    }
    if (i >= nblocks)
      break;
    index = PHT_HASH(h + i);
  }
#endif
  return NULL;
}

#ifndef NO_BLACK_LISTING
/*
 * Return the number of black-listed blocks in a given range.  Used only
 * for statistical purposes.  Looks only at the `GC_incomplete_stack_bl`.
 */
STATIC word
GC_number_stack_black_listed(struct mgc_arena *mctx, struct hblk *start, struct hblk *endp1)
{
  struct hblk *h;
  word result = 0;

  for (h = start; ADDR_LT((ptr_t)h, (ptr_t)endp1); h++) {
    size_t index = PHT_HASH(h);

    if (get_pht_entry_from_index(mctx->_old_stack_bl, index))
      result++;
  }
  return result;
}

/* Return the total number of (stack) black-listed bytes. */
static word
compute_total_stack_black_listed(struct mgc_arena *mctx)
{
  size_t i;
  word total = 0;

  for (i = 0; i < mctx->_n_heap_sects; i++) {
    struct hblk *start = (struct hblk *)mctx->_heap_sects[i].hs_start;
    struct hblk *endp1 = start + divHBLKSZ(mctx->_heap_sects[i].hs_bytes);

    total += GC_number_stack_black_listed(mctx, start, endp1);
  }
  return total * HBLKSIZE;
}
#endif /* !NO_BLACK_LISTING */
