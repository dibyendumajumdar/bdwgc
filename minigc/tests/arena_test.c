/*
 * minigc Phase C acceptance test: multiple independent arenas.
 *   1. Two arenas allocate interleaved; each keeps its own live list.
 *   2. Collecting arena A reclaims A's garbage, leaves B untouched
 *      (B's heap numbers unchanged, B's data intact).
 *   3. Destroying A returns its memory; B remains fully functional.
 *   4. Cross-arena isolation is structural: pointers into another
 *      arena's heap are ignored by the marker (not asserted here;
 *      documented behavior).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gc_ondemand.h"

#define CHECK(cond, msg)                    \
  do {                                      \
    if (!(cond)) {                          \
      fprintf(stderr, "FAILED: %s\n", msg); \
      exit(1);                              \
    }                                       \
  } while (0)

struct node {
  struct node *next;
  size_t value;
  char pad[40];
};

static struct node *
build_list(mgc_arena *a, size_t n)
{
  struct node *head = NULL, *p;
  size_t i;

  for (i = 0; i < n; i++) {
    p = (struct node *)mgc_arena_alloc(a, sizeof(struct node));
    CHECK(p != NULL, "allocation failed");
    p->next = head;
    p->value = i;
    head = p;
  }
  return head;
}

static void
check_list(struct node *head, size_t n, const char *what)
{
  size_t i = n;
  struct node *p;

  for (p = head; p != NULL; p = p->next) {
    i--;
    CHECK(p->value == i, what);
  }
  CHECK(i == 0, what);
}

static int xfin;

static void
count_xfin(void *o, void *c)
{
  (void)o;
  (void)c;
  xfin++;
}

static void
dummy_fin(void *o, void *c)
{
  (void)o;
  (void)c;
}

/* Overwrite dead stack frames above the collector's scan point, so a
   stale copy of a dropped pointer cannot linger there (conservative
   scanning would otherwise treat it as a root indefinitely). */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void
scrub_stack(void)
{
  volatile char buf[8192];
  size_t i;

  for (i = 0; i < sizeof(buf); i++)
    buf[i] = 0;
}

/* Build A-object -> B-object reference in a separate frame; register the
   B object's finalizer in B; drop all direct references to it. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void
make_cross_ref(struct node *holder, mgc_arena *b)
{
  struct node *target = (struct node *)mgc_arena_alloc(b, sizeof(*target));

  target->value = 7;
  holder->next = target; /*< the only reference lives in arena A */
  holder->value = 42;
  (void)mgc_arena_register_finalizer(b, target, count_xfin, NULL);
}

static void
make_garbage(mgc_arena *a, size_t n)
{
  size_t i;

  for (i = 0; i < n; i++)
    (void)mgc_arena_alloc(a, sizeof(struct node));
}

int
main(void)
{
  mgc_arena *A, *B;
  struct node *la, *lb;
  size_t b_heap_before, b_free_before, a_free_before, a_free_after;

  A = mgc_arena_create(NULL);
  B = mgc_arena_create(NULL);
  CHECK(A != NULL && B != NULL, "arena creation");

  /* interleaved allocation, one live list per arena */
  la = build_list(A, 500);
  lb = build_list(B, 700);
  make_garbage(A, 100000);
  make_garbage(B, 50000);
  la = la; /* keep */

  printf("A: heap %zu free %zu | B: heap %zu free %zu\n",
         mgc_arena_heap_size(A), mgc_arena_free_bytes(A),
         mgc_arena_heap_size(B), mgc_arena_free_bytes(B));

  /* --- collect A only --- */
  b_heap_before = mgc_arena_heap_size(B);
  b_free_before = mgc_arena_free_bytes(B);
  a_free_before = mgc_arena_free_bytes(A);
  (void)mgc_arena_collect(A);
  a_free_after = mgc_arena_free_bytes(A);
  printf("after collect(A): A free %zu -> %zu | B heap %zu free %zu\n",
         a_free_before, a_free_after, mgc_arena_heap_size(B),
         mgc_arena_free_bytes(B));
  CHECK(a_free_after > a_free_before, "collect(A) must reclaim A garbage");
  CHECK(mgc_arena_heap_size(B) == b_heap_before,
        "collect(A) must not change B heap size");
  CHECK(mgc_arena_free_bytes(B) == b_free_before,
        "collect(A) must not sweep B");
  check_list(la, 500, "A live list after collect(A)");
  check_list(lb, 700, "B live list after collect(A)");

  /* --- collect B, both live lists must survive --- */
  (void)mgc_arena_collect(B);
  check_list(la, 500, "A live list after collect(B)");
  check_list(lb, 700, "B live list after collect(B)");

  /* --- finalizer registration validates ownership (review F3) --- */
  {
    static char not_gc[32];
    void *objA = mgc_arena_alloc(A, 64);
    void *objB = mgc_arena_alloc(B, 64);

    CHECK(mgc_arena_register_finalizer(B, objA, dummy_fin, NULL) == -1,
          "foreign arena object must be rejected");
    CHECK(mgc_arena_register_finalizer(A, (char *)objA + 8, dummy_fin, NULL)
              == -1,
          "interior pointer must be rejected");
    CHECK(mgc_arena_register_finalizer(A, not_gc, dummy_fin, NULL) == -1,
          "non-GC address must be rejected");
    CHECK(mgc_arena_register_finalizer(A, NULL, dummy_fin, NULL) == -1,
          "NULL object must be rejected");
    CHECK(mgc_arena_register_finalizer(A, objA, dummy_fin, NULL) == 0,
          "valid registration must succeed");
    CHECK(mgc_arena_register_finalizer(B, objB, dummy_fin, NULL) == 0,
          "valid registration must succeed (B)");
  }

#if defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define MINIGC_ASAN 1
#  endif
#elif defined(__SANITIZE_ADDRESS__)
#  define MINIGC_ASAN 1
#endif
#ifndef MINIGC_ASAN
  /* --- cross-arena pointers are not traced (documented behavior):
     an arena-A object pointing at an arena-B object does not keep the
     B object alive; its finalizer runs when B is collected. --- */
  {
    struct node *holder = (struct node *)mgc_arena_alloc(A, sizeof(*holder));

    xfin = 0;
    make_cross_ref(holder, B);
    scrub_stack();
    (void)mgc_arena_collect(B);
    if (xfin == 0) { /* conservative stack may retain one cycle */
      scrub_stack();
      (void)mgc_arena_collect(B);
    }
    CHECK(xfin == 1,
          "A->B pointer must not keep the B object alive across collect(B)");
    CHECK(holder->value == 42, "holder must survive (it is A's live data)");
  }
#endif /* !MINIGC_ASAN: fake stack frames defeat the scrubbing */

  /* --- no_static_roots + explicit per-arena roots (review R2-3) --- */
  {
    static void *static_slot; /*< in the process's static data */
    mgc_arena_options iso;
    mgc_arena *C;

    memset(&iso, 0, sizeof(iso));
    iso.no_static_roots = 1;
    C = mgc_arena_create(&iso);

    /* A pointer held only in static data does NOT retain the object,
       since this arena never scans static segments... */
    xfin = 0;
    static_slot = mgc_arena_alloc(C, 64);
    CHECK(mgc_arena_register_finalizer(C, static_slot, count_xfin, NULL) == 0,
          "registration (iso arena)");
    scrub_stack();
    (void)mgc_arena_collect(C);
    if (xfin == 0) {
      scrub_stack();
      (void)mgc_arena_collect(C);
    }
    CHECK(xfin == 1, "no_static_roots: static pointer must not retain");
    static_slot = NULL;

    /* ...but an explicitly registered root range does. */
    xfin = 0;
    static_slot = mgc_arena_alloc(C, 64);
    CHECK(mgc_arena_register_finalizer(C, static_slot, count_xfin, NULL) == 0,
          "registration (rooted)");
    mgc_arena_add_roots(C, &static_slot, (char *)&static_slot + sizeof(void *));
    scrub_stack();
    (void)mgc_arena_collect(C);
    (void)mgc_arena_collect(C);
    CHECK(xfin == 0, "explicit root must retain the object");
    mgc_arena_remove_roots(C, &static_slot, (char *)&static_slot + sizeof(void *));
    static_slot = NULL;
    scrub_stack();
    (void)mgc_arena_collect(C);
    if (xfin == 0) {
      scrub_stack();
      (void)mgc_arena_collect(C);
    }
    CHECK(xfin == 1, "after root removal the object must be reclaimed");
    mgc_arena_destroy(C);
  }

  /* --- destroy-time finalizer policy (review F2) --- */
  {
    mgc_arena_options run_opts;
    mgc_arena *C;
    void *obj;

    memset(&run_opts, 0, sizeof(run_opts));
    run_opts.run_finalizers_on_destroy = 1;

    /* default: finalizers are dropped at destroy */
    C = mgc_arena_create(NULL);
    obj = mgc_arena_alloc(C, 64);
    xfin = 0;
    CHECK(mgc_arena_register_finalizer(C, obj, count_xfin, NULL) == 0,
          "registration");
    mgc_arena_destroy(C);
    CHECK(xfin == 0, "default destroy must drop finalizers");

    /* opt-in: outstanding finalizers run at destroy */
    C = mgc_arena_create(&run_opts);
    obj = mgc_arena_alloc(C, 64);
    xfin = 0;
    CHECK(mgc_arena_register_finalizer(C, obj, count_xfin, NULL) == 0,
          "registration");
    mgc_arena_destroy(C);
    CHECK(xfin == 1, "run_finalizers_on_destroy must run them");
  }


  /* --- destroy A; B must remain fully functional --- */
  la = NULL;
  mgc_arena_destroy(A);
  check_list(lb, 700, "B live list after destroy(A)");
  make_garbage(B, 20000);
  (void)mgc_arena_collect(B);
  check_list(lb, 700, "B live list after destroy(A)+collect(B)");

  /* --- fresh arena still works after a destroy --- */
  A = mgc_arena_create(NULL);
  CHECK(A != NULL, "arena re-creation");
  la = build_list(A, 300);
  (void)mgc_arena_collect(A);
  check_list(la, 300, "recreated arena live list");
  mgc_arena_destroy(A);
  mgc_arena_destroy(B);

  printf("PASSED\n");
  return 0;
}
