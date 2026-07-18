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

  A = mgc_arena_create();
  B = mgc_arena_create();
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

  /* --- destroy A; B must remain fully functional --- */
  la = NULL;
  mgc_arena_destroy(A);
  check_list(lb, 700, "B live list after destroy(A)");
  make_garbage(B, 20000);
  (void)mgc_arena_collect(B);
  check_list(lb, 700, "B live list after destroy(A)+collect(B)");

  /* --- fresh arena still works after a destroy --- */
  A = mgc_arena_create();
  CHECK(A != NULL, "arena re-creation");
  la = build_list(A, 300);
  (void)mgc_arena_collect(A);
  check_list(la, 300, "recreated arena live list");
  mgc_arena_destroy(A);
  mgc_arena_destroy(B);

  printf("PASSED\n");
  return 0;
}
