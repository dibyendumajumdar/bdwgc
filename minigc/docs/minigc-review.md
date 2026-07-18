# minigc independent design and implementation review

Date: 2026-07-18

## Scope

This review evaluates minigc on its own stated goals and design. It does not
compare the implementation with the upstream bdwgc project.

The review covered `docs/minigc-design.md`, the public on-demand and arena API,
arena lifecycle and state redirection, allocation and collection entry points,
root handling, finalization, OS-region ownership, CMake configuration, and the
three supplied tests.

## Summary

The implementation has a coherent core architecture. Mutable heap metadata is
associated with an explicit arena, internal collector calls carry that arena,
and the arena API reaches the threaded collector entry points without silently
using a library-owned default heap. The OS-region log also gives arena teardown
a simple ownership model.

The main concerns are lifecycle behavior at the public API boundary, unchecked
arena ownership during finalizer registration, and drift between the completed
design claimed by the document and the API actually delivered. The Windows
target is not currently build-verified: the user reports that configuration
succeeds but compilation fails.

## Findings

### 1. High: repeated `mgc_init()` leaks and detaches the previous heap

`gc_ondemand.c:19` unconditionally assigns a newly created arena to the static
`mgc_default_arena`. If `mgc_init()` is called more than once, the previous
arena and all of its OS regions become unreachable. Objects returned before the
second call are also detached from subsequent convenience-API collections.

The header says initialization must happen before allocation, but it does not
say that a second call is invalid, nor can the function report misuse. This is
particularly easy to trigger when two runtime components independently perform
library initialization.

Recommended resolution: make `mgc_init()` idempotent, or add an explicit
shutdown/reinitialization lifecycle and document that contract. An idempotence
test should assert that a second call neither changes the active heap nor leaks
the original arena.

### 2. High: arena destruction does not implement the design's finalizer policy

Section 8.3 of the design states that destruction runs or drops finalizers
according to `mgc_arena_options`. In `src/arena.c:140`, destruction always
releases every OS region and frees the arena without invoking finalizers. The
public header documents this actual behavior, but there is no options type or
alternative destruction path.

Dropping finalizers can leak resources outside the GC heap, such as file or OS
handles. This may be a valid policy, but it is not the configurable policy that
the design marks as complete.

Recommended resolution: either implement the promised arena option and define
the ordering and allocation rules for teardown finalizers, or revise the design
to explicitly choose unconditional finalizer dropping and explain its resource
ownership implications.

### 3. Medium: finalizer registration does not validate arena ownership

`src/arena.c:198` forwards the object directly to
`GC_register_finalizer_no_order_ctx`. The internal invariant that the object is
the base of an allocation in the selected arena is enforced only by
`GC_ASSERT`, so it disappears from ordinary release builds.

A caller can consequently register an object from arena B with arena A, or pass
an arbitrary aligned address. That inserts a foreign address into A's
finalization structures and leaves later collection to interpret it using A's
header map.

Recommended resolution: validate `GC_base_ctx(mctx, obj) == obj` in the public
arena entry point and return a status. The test suite should cover a foreign
arena object, an interior pointer, and a non-GC pointer.

### 4. Medium: the completed design and delivered arena API have diverged

The design presents:

```c
mgc_arena *mgc_arena_create(const mgc_arena_options *opts);
```

It also calls for opt-in automatic static-root registration and configurable
finalizer handling during destruction. The delivered API is
`mgc_arena_create(void)`; initialization registers process static data for each
arena, and destruction always drops finalizers.

This matters beyond documentation accuracy. Automatically scanning shared
static data means arenas do not have fully independent root namespaces: a
global pointer into any arena retains its target when that arena is collected.
That may be desirable, but it differs from the one-VM-per-arena isolation
rationale given in section 8.3.

Recommended resolution: implement the options model or update the rationale,
API examples, semantic decisions, and completion status to describe the chosen
behavior consistently.

### 5. Medium: Windows is a stated target but currently fails to compile

The design lists Windows/x64 with MSVC and MinGW as target configurations and
notes that Windows validation was pending. The user has now confirmed that
CMake configuration succeeds but compilation fails on Windows.

The available parent-project build directory identifies MSVC 19.40 and Ninja,
but it contains no minigc compiler diagnostic. An attempted isolated configure
from this review environment did not complete, so the precise compiler errors
could not be classified here.

Recommended resolution: capture the first complete MSVC error set in this
document or an issue, fix compilation before treating Phase C as complete, and
add at least MSVC x64 and one MinGW x64 build to CI. Platform builds should
compile the library and all three test executables; test execution should follow
where the runner supports it.

## Test coverage observations

`arena_test` provides useful coverage of interleaved allocation, collection
isolation at the heap-statistics level, arena destruction, and recreation. The
following cases are not presently covered:

- repeated `mgc_init()`;
- finalizers outstanding during `mgc_arena_destroy()`;
- registering a finalizer against the wrong arena;
- the documented behavior of an arena-A heap object pointing to arena B;
- pointers held in shared static data across multiple arenas;
- invalid or null arena handles;
- Windows compilation and execution.

The cross-arena tests are especially important because the existing test calls
the behavior “structural” but explicitly does not assert it.

## Build verification

No successful build was completed as part of this review. The initial local
environment did not expose a compiler on `PATH`. A Visual Studio compiler and
Ninja installation were subsequently located from the parent project's CMake
cache, but an isolated minigc configuration attempt did not complete and
produced no actionable compiler output. Separately, the user reports a Windows
CMake build that reaches compilation and fails.

## Conclusion

The explicit-arena conversion is internally plausible and well enough
structured to continue, but the project should not yet describe all target
platform and lifecycle work as complete. The highest-value next steps are to
make convenience initialization safe, settle and implement the arena teardown
contract, validate object ownership at arena API boundaries, and turn the
Windows compiler failure into a reproducible CI build.
