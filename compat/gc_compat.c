/*
 * minigc compatibility layer: the parameterless legacy `GC_*` API.
 *
 * The minigc LIBRARY owns no arena: every collector function takes a
 * `struct mgc_arena *` explicitly.  This optional, caller-side file
 * provides the classic bdwgc entry points for programs (such as the
 * upstream `gctest`) that expect one implicit heap; the single arena
 * they operate on is owned HERE, not by the library.
 *
 * Do not link this file if you use the `mgc_arena_*` API directly.
 */

#include "private/gc_priv.h"

/* The one arena behind the legacy API. Zero-initialized (BSS) exactly
   like the historical globals; GC_init_ctx() installs the defaults. */
static struct mgc_arena GC_the_arena;


GC_API void GC_CALL
GC_iterate_free_hblks(GC_walk_free_blk_fn fn, void *client_data)
{
  GC_iterate_free_hblks_ctx(&GC_the_arena, fn, client_data);
}


GC_API void GC_CALL
GC_gcollect(void)
{
  GC_gcollect_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_max_heap_size(GC_word n)
{
  GC_set_max_heap_size_ctx(&GC_the_arena, n);
}


GC_API struct GC_hblk_s *GC_CALL
GC_is_black_listed(struct GC_hblk_s *h, size_t len)
{
  return GC_is_black_listed_ctx(&GC_the_arena, h, len);
}


GC_API void GC_CALL
GC_push_finalizer_structures(void)
{
  GC_push_finalizer_structures_ctx(&GC_the_arena);
}


GC_API int GC_CALL
GC_general_register_disappearing_link(void **link, const void *obj)
{
  return GC_general_register_disappearing_link_ctx(&GC_the_arena, link, obj);
}


GC_API int GC_CALL
GC_should_invoke_finalizers(void)
{
  return GC_should_invoke_finalizers_ctx(&GC_the_arena);
}


GC_API int GC_CALL
GC_invoke_finalizers(void)
{
  return GC_invoke_finalizers_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_apply_to_all_blocks(GC_walk_hblk_fn fn, void *client_data)
{
  GC_apply_to_all_blocks_ctx(&GC_the_arena, fn, client_data);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_malloc_kind_global(size_t lb, int kind)
{
  return GC_malloc_kind_global_ctx(&GC_the_arena, lb, kind);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_malloc_atomic(size_t lb)
{
  return GC_malloc_atomic_ctx(&GC_the_arena, lb);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_malloc(size_t lb)
{
  return GC_malloc_ctx(&GC_the_arena, lb);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_generic_malloc_uncollectable(size_t lb, int kind)
{
  return GC_generic_malloc_uncollectable_ctx(&GC_the_arena, lb, kind);
}


GC_API void GC_CALL
GC_free(void *p)
{
  GC_free_ctx(&GC_the_arena, p);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_generic_or_special_malloc(size_t lb, int kind)
{
  return GC_generic_or_special_malloc_ctx(&GC_the_arena, lb, kind);
}


GC_API void *GC_CALL
GC_realloc(void *p, size_t lb)
{
  return GC_realloc_ctx(&GC_the_arena, p, lb);
}


GC_API void GC_CALL
GC_generic_malloc_many(size_t lb_adjusted, int kind, void **result)
{
  GC_generic_malloc_many_ctx(&GC_the_arena, lb_adjusted, kind, result);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_memalign(size_t align, size_t lb)
{
  return GC_memalign_ctx(&GC_the_arena, align, lb);
}




GC_API void GC_CALL
GC_set_mark_bit(const void *p)
{
  GC_set_mark_bit_ctx(&GC_the_arena, p);
}


GC_API void GC_CALL
GC_clear_mark_bit(const void *p)
{
  GC_clear_mark_bit_ctx(&GC_the_arena, p);
}


GC_API int GC_CALL
GC_is_marked(const void *p)
{
  return GC_is_marked_ctx(&GC_the_arena, p);
}


GC_API void GC_CALL
GC_push_all(void *bottom, void *top)
{
  GC_push_all_ctx(&GC_the_arena, bottom, top);
}


GC_API struct GC_ms_entry *GC_CALL
GC_ms_push_all(void *bottom, void *top, struct GC_ms_entry *mark_stack_top, struct GC_ms_entry *mark_stack_limit)
{
  return GC_ms_push_all_ctx(&GC_the_arena, bottom, top, mark_stack_top, mark_stack_limit);
}


GC_API struct GC_ms_entry *GC_CALL
GC_ms_push_obj_descr(void *obj, GC_word descr, struct GC_ms_entry *mark_stack_top, struct GC_ms_entry *mark_stack_limit)
{
  return GC_ms_push_obj_descr_ctx(&GC_the_arena, obj, descr, mark_stack_top, mark_stack_limit);
}


GC_API struct GC_ms_entry *GC_CALL
GC_mark_and_push(void *obj, mse *mark_stack_top, mse *mark_stack_limit, void **src)
{
  return GC_mark_and_push_ctx(&GC_the_arena, obj, mark_stack_top, mark_stack_limit, src);
}


GC_API void GC_CALL
GC_push_all_eager(void *bottom, void *top)
{
  GC_push_all_eager_ctx(&GC_the_arena, bottom, top);
}


GC_API void GC_CALL
GC_remove_roots(void *b, void *e)
{
  GC_remove_roots_ctx(&GC_the_arena, b, e);
}


GC_API void *GC_CALL
GC_clear_stack(void *arg)
{
  return GC_clear_stack_ctx(&GC_the_arena, arg);
}


GC_API void *GC_CALL
GC_base(void *p)
{
  return GC_base_ctx(&GC_the_arena, p);
}


GC_API int GC_CALL
GC_is_heap_ptr(const void *p)
{
  return GC_is_heap_ptr_ctx(&GC_the_arena, p);
}


GC_API size_t GC_CALL
GC_size(const void *p)
{
  return GC_size_ctx(&GC_the_arena, p);
}


GC_API size_t GC_CALL
GC_get_heap_size(void)
{
  return GC_get_heap_size_ctx(&GC_the_arena);
}


GC_API size_t GC_CALL
GC_get_free_bytes(void)
{
  return GC_get_free_bytes_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_init(void)
{
  GC_init_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_disable(void)
{
  GC_disable_ctx(&GC_the_arena);
}


GC_API void **GC_CALL
GC_new_free_list_inner(void)
{
  return GC_new_free_list_inner_ctx(&GC_the_arena);
}


GC_API unsigned GC_CALL
GC_new_kind_inner(void **fl, GC_word descr, int adjust, int clear)
{
  return GC_new_kind_inner_ctx(&GC_the_arena, fl, descr, adjust, clear);
}


GC_API unsigned GC_CALL
GC_new_proc_inner(GC_mark_proc proc)
{
  return GC_new_proc_inner_ctx(&GC_the_arena, proc);
}


GC_API void *GC_CALL
GC_do_blocking(GC_fn_type fn, void *client_data)
{
  return GC_do_blocking_ctx(&GC_the_arena, fn, client_data);
}


GC_API void GC_CALL
GC_set_finalize_on_demand(int value)
{
  GC_set_finalize_on_demand_ctx(&GC_the_arena, value);
}


GC_API void GC_CALL
GC_set_time_limit(unsigned long value)
{
  GC_set_time_limit_ctx(&GC_the_arena, value);
}


GC_API int GC_CALL
GC_get_stack_base(struct GC_stack_base *sb)
{
  return GC_get_stack_base_ctx(&GC_the_arena, sb);
}


GC_API void *GC_CALL
GC_same_obj(void *p, void *q)
{
  return GC_same_obj_ctx(&GC_the_arena, p, q);
}


GC_API void *GC_CALL
GC_is_valid_displacement(void *p)
{
  return GC_is_valid_displacement_ctx(&GC_the_arena, p);
}


GC_API void GC_CALL
GC_start_performance_measurement(void)
{
  GC_start_performance_measurement_ctx(&GC_the_arena);
}


GC_API unsigned long GC_CALL
GC_get_full_gc_total_time(void)
{
  return GC_get_full_gc_total_time_ctx(&GC_the_arena);
}


GC_API unsigned long GC_CALL
GC_get_full_gc_total_ns_frac(void)
{
  return GC_get_full_gc_total_ns_frac_ctx(&GC_the_arena);
}


GC_API unsigned long GC_CALL
GC_get_stopped_mark_total_time(void)
{
  return GC_get_stopped_mark_total_time_ctx(&GC_the_arena);
}


GC_API unsigned long GC_CALL
GC_get_avg_stopped_mark_time_ns(void)
{
  return GC_get_avg_stopped_mark_time_ns_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_disable_automatic_collection(int value)
{
  GC_set_disable_automatic_collection_ctx(&GC_the_arena, value);
}


GC_API int GC_CALL
GC_get_disable_automatic_collection(void)
{
  return GC_get_disable_automatic_collection_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_time_limit_tv(struct GC_timeval_s tv)
{
  GC_set_time_limit_tv_ctx(&GC_the_arena, tv);
}


GC_API struct GC_timeval_s GC_CALL
GC_get_time_limit_tv(void)
{
  return GC_get_time_limit_tv_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_min_bytes_allocd(size_t value)
{
  GC_set_min_bytes_allocd_ctx(&GC_the_arena, value);
}


GC_API size_t GC_CALL
GC_get_min_bytes_allocd(void)
{
  return GC_get_min_bytes_allocd_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_rate(int value)
{
  GC_set_rate_ctx(&GC_the_arena, value);
}


GC_API int GC_CALL
GC_get_rate(void)
{
  return GC_get_rate_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_max_prior_attempts(int value)
{
  GC_set_max_prior_attempts_ctx(&GC_the_arena, value);
}


GC_API int GC_CALL
GC_get_max_prior_attempts(void)
{
  return GC_get_max_prior_attempts_ctx(&GC_the_arena);
}


GC_API int GC_CALL
GC_collect_a_little(void)
{
  return GC_collect_a_little_ctx(&GC_the_arena);
}


GC_API int GC_CALL
GC_try_to_collect(GC_stop_func stop_func)
{
  return GC_try_to_collect_ctx(&GC_the_arena, stop_func);
}


GC_API void GC_CALL
GC_gcollect_and_unmap(void)
{
  GC_gcollect_and_unmap_ctx(&GC_the_arena);
}


GC_API int GC_CALL
GC_expand_hp(size_t bytes)
{
  return GC_expand_hp_ctx(&GC_the_arena, bytes);
}


GC_API void GC_CALL
GC_set_allocd_bytes_per_finalizer(GC_word value)
{
  GC_set_allocd_bytes_per_finalizer_ctx(&GC_the_arena, value);
}


GC_API GC_word GC_CALL
GC_get_allocd_bytes_per_finalizer(void)
{
  return GC_get_allocd_bytes_per_finalizer_ctx(&GC_the_arena);
}


GC_API int GC_CALL
GC_register_disappearing_link(void **link)
{
  return GC_register_disappearing_link_ctx(&GC_the_arena, link);
}


GC_API int GC_CALL
GC_unregister_disappearing_link(void **link)
{
  return GC_unregister_disappearing_link_ctx(&GC_the_arena, link);
}


GC_API int GC_CALL
GC_toggleref_add(void *obj, int is_strong_ref)
{
  return GC_toggleref_add_ctx(&GC_the_arena, obj, is_strong_ref);
}


GC_API int GC_CALL
GC_register_long_link(void **link, const void *obj)
{
  return GC_register_long_link_ctx(&GC_the_arena, link, obj);
}


GC_API int GC_CALL
GC_unregister_long_link(void **link)
{
  return GC_unregister_long_link_ctx(&GC_the_arena, link);
}


GC_API int GC_CALL
GC_move_disappearing_link(void **link, void **new_link)
{
  return GC_move_disappearing_link_ctx(&GC_the_arena, link, new_link);
}


GC_API int GC_CALL
GC_move_long_link(void **link, void **new_link)
{
  return GC_move_long_link_ctx(&GC_the_arena, link, new_link);
}


GC_API void GC_CALL
GC_register_finalizer(void *obj, GC_finalization_proc fn, void *cd, GC_finalization_proc *ofn, void **ocd)
{
  GC_register_finalizer_ctx(&GC_the_arena, obj, fn, cd, ofn, ocd);
}


GC_API void GC_CALL
GC_register_finalizer_ignore_self(void *obj, GC_finalization_proc fn, void *cd, GC_finalization_proc *ofn, void **ocd)
{
  GC_register_finalizer_ignore_self_ctx(&GC_the_arena, obj, fn, cd, ofn, ocd);
}


GC_API void GC_CALL
GC_register_finalizer_no_order(void *obj, GC_finalization_proc fn, void *cd, GC_finalization_proc *ofn, void **ocd)
{
  GC_register_finalizer_no_order_ctx(&GC_the_arena, obj, fn, cd, ofn, ocd);
}


GC_API void GC_CALL
GC_register_finalizer_unreachable(void *obj, GC_finalization_proc fn, void *cd, GC_finalization_proc *ofn, void **ocd)
{
  GC_register_finalizer_unreachable_ctx(&GC_the_arena, obj, fn, cd, ofn, ocd);
}


GC_API void GC_CALL
GC_finalize_all(void)
{
  GC_finalize_all_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_interrupt_finalizers(unsigned value)
{
  GC_set_interrupt_finalizers_ctx(&GC_the_arena, value);
}


GC_API unsigned GC_CALL
GC_get_interrupt_finalizers(void)
{
  return GC_get_interrupt_finalizers_ctx(&GC_the_arena);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_generic_malloc(size_t lb, int kind)
{
  return GC_generic_malloc_ctx(&GC_the_arena, lb, kind);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_malloc_uncollectable(size_t lb)
{
  return GC_malloc_uncollectable_ctx(&GC_the_arena, lb);
}


GC_API void GC_CALL
GC_freezero(void *p, size_t clear_lb)
{
  GC_freezero_ctx(&GC_the_arena, p, clear_lb);
}


GC_API int GC_CALL
GC_get_kind_and_size(const void *p, size_t *psize)
{
  return GC_get_kind_and_size_ctx(&GC_the_arena, p, psize);
}


GC_API void *GC_CALL
GC_reallocf(void *p, size_t lb)
{
  return GC_reallocf_ctx(&GC_the_arena, p, lb);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_generic_malloc_ignore_off_page(size_t lb, int kind)
{
  return GC_generic_malloc_ignore_off_page_ctx(&GC_the_arena, lb, kind);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_malloc_ignore_off_page(size_t lb)
{
  return GC_malloc_ignore_off_page_ctx(&GC_the_arena, lb);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_malloc_atomic_ignore_off_page(size_t lb)
{
  return GC_malloc_atomic_ignore_off_page_ctx(&GC_the_arena, lb);
}


void GC_CALL
GC_incr_bytes_allocd(size_t n)
{
  GC_incr_bytes_allocd_ctx(&GC_the_arena, n);
}


void GC_CALL
GC_incr_bytes_freed(size_t n)
{
  GC_incr_bytes_freed_ctx(&GC_the_arena, n);
}


GC_API size_t GC_CALL
GC_get_expl_freed_bytes_since_gc(void)
{
  return GC_get_expl_freed_bytes_since_gc_ctx(&GC_the_arena);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_malloc_many(size_t lb)
{
  return GC_malloc_many_ctx(&GC_the_arena, lb);
}


GC_API int GC_CALL
GC_posix_memalign(void **memptr, size_t align, size_t lb)
{
  return GC_posix_memalign_ctx(&GC_the_arena, memptr, align, lb);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_valloc(size_t lb)
{
  return GC_valloc_ctx(&GC_the_arena, lb);
}


GC_API GC_ATTR_MALLOC void *GC_CALL
GC_pvalloc(size_t lb)
{
  return GC_pvalloc_ctx(&GC_the_arena, lb);
}


GC_API GC_ATTR_MALLOC char *GC_CALL
GC_strdup(const char *s)
{
  return GC_strdup_ctx(&GC_the_arena, s);
}


GC_API GC_ATTR_MALLOC char *GC_CALL
GC_strndup(const char *str, size_t size)
{
  return GC_strndup_ctx(&GC_the_arena, str, size);
}


GC_API void *GC_CALL
GC_malloc_stubborn(size_t lb)
{
  return GC_malloc_stubborn_ctx(&GC_the_arena, lb);
}


GC_API void GC_CALL
GC_push_obj_descr(void *obj, GC_word descr)
{
  GC_push_obj_descr_ctx(&GC_the_arena, obj, descr);
}


GC_API void GC_CALL
GC_push_conditional(void *bottom, void *top, int all)
{
  GC_push_conditional_ctx(&GC_the_arena, bottom, top, all);
}


GC_API void GC_CALL
GC_add_roots(void *b, void *e)
{
  GC_add_roots_ctx(&GC_the_arena, b, e);
}


GC_API void GC_CALL
GC_clear_roots(void)
{
  GC_clear_roots_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_clear_exclusion_table(void)
{
  GC_clear_exclusion_table_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_exclude_static_roots(void *b, void *e)
{
  GC_exclude_static_roots_ctx(&GC_the_arena, b, e);
}


GC_API void GC_CALL
GC_custom_push_regs_and_stack(GC_custom_push_proc fn, void *client_data, const struct GC_stack_base *sb, void *cold_gc_frame)
{
  GC_custom_push_regs_and_stack_ctx(&GC_the_arena, fn, client_data, sb, cold_gc_frame);
}


GC_API size_t GC_CALL
GC_get_obtained_from_os_bytes(void)
{
  return GC_get_obtained_from_os_bytes_ctx(&GC_the_arena);
}


GC_API size_t GC_CALL
GC_get_bytes_since_gc(void)
{
  return GC_get_bytes_since_gc_ctx(&GC_the_arena);
}


GC_API size_t GC_CALL
GC_get_total_bytes(void)
{
  return GC_get_total_bytes_ctx(&GC_the_arena);
}


GC_API size_t GC_CALL
GC_get_size_map_at(int i)
{
  return GC_get_size_map_at_ctx(&GC_the_arena, i);
}


GC_API void GC_CALL
GC_get_heap_usage_safe(GC_word *p_heap_size, GC_word *p_free_bytes, GC_word *p_unmapped_bytes, GC_word *p_bytes_since_gc, GC_word *p_total_bytes)
{
  GC_get_heap_usage_safe_ctx(&GC_the_arena, p_heap_size, p_free_bytes, p_unmapped_bytes, p_bytes_since_gc, p_total_bytes);
}


GC_API size_t GC_CALL
GC_get_prof_stats(struct GC_prof_stats_s *pstats, size_t stats_sz)
{
  return GC_get_prof_stats_ctx(&GC_the_arena, pstats, stats_sz);
}


GC_API int GC_CALL
GC_is_init_called(void)
{
  return GC_is_init_called_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_enable_incremental(void)
{
  GC_enable_incremental_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_deinit(void)
{
  GC_deinit_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_finish_and_disable(void)
{
  GC_finish_and_disable_ctx(&GC_the_arena);
}


GC_API int GC_CALL
GC_is_disabled(void)
{
  return GC_is_disabled_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_enable(void)
{
  GC_enable_ctx(&GC_the_arena);
}


GC_API void **GC_CALL
GC_new_free_list(void)
{
  return GC_new_free_list_ctx(&GC_the_arena);
}


GC_API unsigned GC_CALL
GC_new_kind(void **fl, GC_word descr, int adjust, int clear)
{
  return GC_new_kind_ctx(&GC_the_arena, fl, descr, adjust, clear);
}


GC_API unsigned GC_CALL
GC_new_proc(GC_mark_proc proc)
{
  return GC_new_proc_ctx(&GC_the_arena, proc);
}


GC_API void *GC_CALL
GC_call_with_stack_base(GC_stack_base_func fn, void *arg)
{
  return GC_call_with_stack_base_ctx(&GC_the_arena, fn, arg);
}


GC_API void *GC_CALL
GC_call_with_gc_active(GC_fn_type fn, void *client_data)
{
  return GC_call_with_gc_active_ctx(&GC_the_arena, fn, client_data);
}


GC_API GC_word GC_CALL
GC_get_memory_use(void)
{
  return GC_get_memory_use_ctx(&GC_the_arena);
}


GC_API GC_word GC_CALL
GC_get_gc_no(void)
{
  return GC_get_gc_no_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_all_interior_pointers(int value)
{
  GC_set_all_interior_pointers_ctx(&GC_the_arena, value);
}


GC_API int GC_CALL
GC_get_finalize_on_demand(void)
{
  return GC_get_finalize_on_demand_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_java_finalization(int value)
{
  GC_set_java_finalization_ctx(&GC_the_arena, value);
}


GC_API int GC_CALL
GC_get_java_finalization(void)
{
  return GC_get_java_finalization_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_dont_expand(int value)
{
  GC_set_dont_expand_ctx(&GC_the_arena, value);
}


GC_API int GC_CALL
GC_get_dont_expand(void)
{
  return GC_get_dont_expand_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_non_gc_bytes(GC_word value)
{
  GC_set_non_gc_bytes_ctx(&GC_the_arena, value);
}


GC_API GC_word GC_CALL
GC_get_non_gc_bytes(void)
{
  return GC_get_non_gc_bytes_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_free_space_divisor(GC_word value)
{
  GC_set_free_space_divisor_ctx(&GC_the_arena, value);
}


GC_API GC_word GC_CALL
GC_get_free_space_divisor(void)
{
  return GC_get_free_space_divisor_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_max_retries(GC_word value)
{
  GC_set_max_retries_ctx(&GC_the_arena, value);
}


GC_API GC_word GC_CALL
GC_get_max_retries(void)
{
  return GC_get_max_retries_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_set_full_freq(int value)
{
  GC_set_full_freq_ctx(&GC_the_arena, value);
}


GC_API int GC_CALL
GC_get_full_freq(void)
{
  return GC_get_full_freq_ctx(&GC_the_arena);
}


GC_API unsigned long GC_CALL
GC_get_time_limit(void)
{
  return GC_get_time_limit_ctx(&GC_the_arena);
}


GC_API void GC_CALL
GC_register_displacement(size_t offset)
{
  GC_register_displacement_ctx(&GC_the_arena, offset);
}


GC_API void *GC_CALL
GC_is_visible(void *p)
{
  return GC_is_visible_ctx(&GC_the_arena, p);
}


GC_API void *GC_CALL
GC_pre_incr(void **p, ptrdiff_t how_much)
{
  return GC_pre_incr_ctx(&GC_the_arena, p, how_much);
}


GC_API void *GC_CALL
GC_post_incr(void **p, ptrdiff_t how_much)
{
  return GC_post_incr_ctx(&GC_the_arena, p, how_much);
}


GC_API void GC_CALL
GC_enumerate_reachable_objects_inner(GC_reachable_object_proc proc, void *client_data)
{
  GC_enumerate_reachable_objects_inner_ctx(&GC_the_arena, proc, client_data);
}

GC_API void GC_CALL
GC_set_no_dls(int value)
{
  GC_set_no_dls_ctx(&GC_the_arena, value);
}

GC_API int GC_CALL
GC_get_no_dls(void)
{
  return GC_get_no_dls_ctx(&GC_the_arena);
}

#ifdef GC_ATOMIC_UNCOLLECTABLE
GC_API GC_ATTR_MALLOC void *GC_CALL
GC_malloc_atomic_uncollectable(size_t lb)
{
  return GC_malloc_atomic_uncollectable_ctx(&GC_the_arena, lb);
}
#endif

#ifdef GC_REQUIRE_WCSDUP
GC_API GC_ATTR_MALLOC wchar_t *GC_CALL
GC_wcsdup(const wchar_t *str)
{
  return GC_wcsdup_ctx(&GC_the_arena, str);
}
#endif

#if (defined(ANY_MSWIN) || defined(MSWIN_XBOX1)) && !defined(GC_NO_DEINIT)
GC_API void GC_CALL
GC_win32_free_heap(void)
{
  GC_win32_free_heap_ctx(&GC_the_arena);
}
#endif

GC_API size_t GC_CALL
GC_get_unmapped_bytes(void)
{
  return GC_get_unmapped_bytes_ctx(&GC_the_arena);
}
