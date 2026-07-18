/*
 * Acceptance test for minigc on-demand semantics:
 *   1. Allocation never triggers a collection (heap grows instead).
 *   2. mgc_collect() reclaims unreachable memory.
 *   3. Reachable data (stack- and heap-referenced) survives collection.
 *   4. Finalizers run only from mgc_collect().
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gc_ondemand.h"

#if defined(_MSC_VER)
#  define NOINLINE __declspec(noinline)
#elif defined(__GNUC__)
#  define NOINLINE __attribute__((noinline))
#else
#  define NOINLINE /* empty */
#endif

#define CHECK(cond, msg)                            \
  do {                                              \
    if (!(cond)) {                                  \
      fprintf(stderr, "FAILED: %s\n", msg);         \
      exit(1);                                      \
    }                                               \
  } while (0)

struct node {
  struct node *next;
  size_t value;
  char payload[64];
};

static int finalized;

static void
on_finalize(void *obj, void *cd)
{
  (void)obj;
  (void)cd;
  finalized++;
}

/* Register a finalizer on garbage in a separate frame so no live
   reference (stack slot or callee-saved register) survives the call. */
static NOINLINE void
register_doomed(void)
{
  void *doomed = mgc_alloc(128);

  mgc_register_finalizer(doomed, on_finalize, NULL);
  doomed = NULL;
}

/* Allocate garbage in a separate frame so no live references remain. */
static NOINLINE void
make_garbage(size_t n)
{
  volatile size_t sink = 0;
  size_t i;

  for (i = 0; i < n; i++) {
    struct node *p = (struct node *)mgc_alloc(sizeof(struct node));
    p->value = i;
    sink += p->value;
    /* drop the reference */
  }
}

int
main(void)
{
  struct node *live, *p;
  size_t i, before, after;

  mgc_init();
  {
    /* mgc_init must be idempotent (review F1): same heap, no leak. */
    size_t h0 = mgc_heap_size();

    mgc_init();
    CHECK(mgc_heap_size() == h0, "second mgc_init must keep the heap");
  }

  /* --- 1. no collection during allocation --- */
  make_garbage(200000); /* ~25 MB of garbage */
  CHECK(mgc_collection_count() == 0,
        "allocation must not trigger a collection");
  printf("heap after garbage: %zu bytes, free %zu, collections %zu\n",
         mgc_heap_size(), mgc_free_bytes(), mgc_collection_count());

  /* --- build a live list that must survive --- */
  live = NULL;
  for (i = 0; i < 1000; i++) {
    p = (struct node *)mgc_alloc(sizeof(struct node));
    p->next = live;
    p->value = i;
    memset(p->payload, (int)(i & 0xff), sizeof(p->payload));
    live = p;
  }

  /* --- 4a. register a finalizer on garbage; must not run yet --- */
  register_doomed();
  make_garbage(1); /* perturb stack and registers */
  CHECK(finalized == 0, "finalizer must not run before collection");
  CHECK(mgc_register_finalizer(NULL, on_finalize, NULL) == -1,
        "NULL object must be rejected (review R2-2)");

  /* --- 2. explicit collection reclaims garbage --- */
  before = mgc_free_bytes();
  (void)mgc_collect();
  after = mgc_free_bytes();
  printf("free bytes: before collect %zu, after %zu, collections %zu, "
         "finalized %d\n",
         before, after, mgc_collection_count(), finalized);
  CHECK(mgc_collection_count() >= 1, "collection must have happened");
  CHECK(after > before, "collection must reclaim unreachable memory");
  /* Expect the bulk (>50%) of the ~25 MB of garbage back; conservative
     scanning may retain a little via stale stack/register words. */
  CHECK(after >= mgc_heap_size() / 2, "most of the heap must be free now");

  /* --- 4b. finalizer runs from mgc_collect.  A stale copy of the
     pointer may survive in dead stack frames below main (conservative
     scanning), postponing reclamation by one cycle, so allow a second
     collection — upstream bdwgc tests do the same. --- */
  if (finalized == 0)
    (void)mgc_collect();
  CHECK(finalized == 1, "finalizer must run during mgc_collect");

  /* --- 3. live data survived --- */
  i = 1000;
  for (p = live; p != NULL; p = p->next) {
    i--;
    CHECK(p->value == i, "live list corrupted (value)");
    CHECK((unsigned char)p->payload[0] == (unsigned char)(i & 0xff),
          "live list corrupted (payload)");
  }
  CHECK(i == 0, "live list truncated");

  /* --- collect again with list still live, then drop it --- */
  (void)mgc_collect();
  CHECK(live->value == 999, "live list must survive second collection");
  live = NULL;
  make_garbage(1); /* perturb stack */
  (void)mgc_collect();

  printf("final heap %zu bytes, free %zu, collections %zu\n",
         mgc_heap_size(), mgc_free_bytes(), mgc_collection_count());
  printf("PASSED\n");
  return 0;
}
