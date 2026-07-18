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
the behavior ‚Äústructural‚Äù but explicitly does not assert it.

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

---

# Second review after fixes

Date: 2026-07-18

## Scope

This follow-up review examined the fixes committed in response to the original
review, the response recorded in section 8.8 of `docs/minigc-design.md`, and the
new tests. It remains an assessment of minigc on its own merits, without an
upstream comparison. The Windows sources were also syntax-checked directly
with MSVC 19.40 using the extracted library's normal definitions and includes.

## Summary

Most original findings have been addressed successfully. Convenience
initialization is idempotent, arena destruction has a configurable finalizer
policy, non-null foreign and interior finalizer targets are rejected, arena
creation accepts root and destruction options, and cross-arena non-tracing now
has direct test coverage.

Four issues remain. Windows still fails to compile, and the new finalizer
validation accidentally accepts a null object. The `no_static_roots` option
also promises explicit root registration that the public arena API does not
provide. Finally, the public destruction comment was not updated for the new
finalizer policy.

## Status of original findings

### F1: repeated `mgc_init()` leaks ó resolved

`mgc_init()` now leaves an existing convenience arena unchanged. The header
documents this behavior and `ondemand_test` verifies that a second call
preserves the heap.

### F2: destroy finalizer policy missing ó resolved, with stale documentation

`mgc_arena_options.run_finalizers_on_destroy` now selects whether outstanding
finalizers run before the arena's regions are released. `arena_test` covers
both policies. The short comment on `mgc_arena_destroy`, however, still says
that no finalizers run; see second-review finding 4.

### F3: finalizer ownership is unchecked ó mostly resolved

`mgc_arena_register_finalizer` now checks the allocation base against the
selected arena and returns a status. Tests cover a foreign-arena object, an
interior pointer, and a non-GC address. Null is still accepted because both the
object and `GC_base_ctx` result are null; see second-review finding 2.

### F4: design and arena API have diverged ó mostly resolved

`mgc_arena_create(const mgc_arena_options *)` now exists, and the design
describes its root and destruction defaults. The public API does not provide
the explicit root registration promised by `no_static_roots`; see
second-review finding 3.

### F5: Windows compile failure ó not resolved

The platform-only audit repaired several legitimate issues, but missed another
arena-parameter mismatch in `misc.c`. A direct MSVC syntax check reproduces the
failure; see second-review finding 1.

## Second-review findings

### 1. High: Windows still fails to compile

MSVC 19.40 reports:

```text
src\misc.c(1511): error C2065: 'mctx': undeclared identifier
```

`GC_default_on_abort` is a process-wide callback with the signature
`GC_default_on_abort(const char *msg)`, so its body has no arena parameter. It
calls `GC_win32_MessageBoxA(mctx, ...)`, but `mctx` is undefined. The helper
itself does not use its arena argument.

Recommended resolution: make `GC_win32_MessageBoxA` process-wide again and
remove the argument at its call site, or provide an arena through a legitimate
callback context if the helper is expected to become arena-dependent. Repeat a
full MSVC build after the fix rather than relying only on the source audit.

The design response's statement that the audit reports zero issues is therefore
too strong: the audit may be internally clean, but it did not establish Windows
compilation closure.

### 2. High: null passes the finalizer validity check

Registration currently rejects an object only when:

```c
GC_base_ctx(mctx, obj) != obj
```

For `obj == NULL`, `GC_base_ctx` also returns null, so the comparison passes and
registration enters code whose invariant requires a non-null allocation base.
The Phase A implementation of `mgc_register_finalizer` has the same defect.

Recommended resolution: reject `obj == NULL` before calling `GC_base_ctx` in
both implementations, and add null-object cases to the arena and convenience
API tests.

### 3. Medium: explicit arena roots are promised but not publicly available

The `no_static_roots` option says that callers register required roots
explicitly. The public API in `gc_ondemand.h` exposes no arena-scoped operation
for adding or removing a root range; `GC_add_roots_ctx` and related operations
are private.

Callers can therefore disable automatic static and dynamic roots but cannot
express selected native root ranges through the supported arena API. A root in
a currently scanned stack frame is not an adequate substitute for a long-lived
embedding or VM root.

Recommended resolution: expose arena-scoped add/remove-root operations with a
clear lifetime and alignment contract, or revise the option documentation and
design so they do not promise explicit root registration.

### 4. Low: `mgc_arena_destroy` has stale public documentation

The comment above `mgc_arena_destroy` still says "No finalizers run." This is
false when `run_finalizers_on_destroy` is nonzero.

Recommended resolution: document both the default drop behavior and the opt-in
run behavior at the destruction function itself.

## Test coverage after the fixes

The new tests materially improve coverage:

- repeated convenience initialization is exercised;
- both destroy-time finalizer policies are exercised;
- foreign-arena, interior, and non-GC finalizer targets are exercised;
- cross-arena heap pointers are directly shown not to retain their target,
  outside AddressSanitizer builds where fake stack frames interfere.

Still missing are:

- a null finalizer target;
- `no_static_roots` behavior and explicit selected-root retention;
- compilation and execution of the complete suite with MSVC and MinGW;
- an explicit contract and tests for finalizers which allocate or register
  further finalizers during arena destruction.

## Windows verification

The direct MSVC check compiled the extracted source set in syntax-check mode
with `GC_DISABLE_INCREMENTAL`, `NO_DEBUGGING`, `DONT_USE_ATEXIT`,
`MINIGC_EXTRACTED`, and `GC_NOT_DLL` defined. It reached all source files and
reported the undefined `mctx` error in `misc.c`. The other diagnostics were
MSVC deprecation warnings for functions such as `getenv` and `_vsnprintf`.

This was not a successful link or test run. Once the compiler error is fixed, a
normal CMake build remains necessary to detect missing compatibility wrappers,
unresolved symbols, and runtime failures.

## Second-review conclusion

The response resolves the substance of most original findings and adds useful
tests. The project is closer to its stated design, but Windows compilation is
still demonstrably broken and the new validation needs a null guard. Resolving
those two high-priority findings, exposing or redefining explicit-root support,
and correcting the destruction comment should complete the response at the API
level. Real MSVC and MinGW build-and-test runs remain the final platform
acceptance step.

---

# Third review after second-round fixes

Date: 2026-07-18

## Scope

This follow-up checked the changes made in response to the second review. It
examined the Windows callback repair, null finalizer validation, the new public
arena root API and tests, and the corrected destruction documentation. The
extracted sources, compatibility layer, and updated tests were syntax-checked
with MSVC 19.40.

## Summary

All four direct second-review findings were addressed. The Windows `mctx`
compiler error is fixed, null finalizer objects are rejected and tested,
arena-scoped root operations are now public, and the destruction comment
describes both finalizer policies.

One correctness issue remains in the new root API on Windows: root registration
merges adjacent or overlapping ranges, but removal cannot necessarily undo an
individual registration after that merge.

## Status of second-review findings

### R2-1: Windows `mctx` compilation error ó resolved

`GC_win32_MessageBoxA` is process-wide again and no longer takes an unused
arena argument. Its call from `GC_default_on_abort` now compiles without an
undeclared context.

### R2-2: null finalizer target ó resolved

Both arena and Phase A convenience implementations reject null before querying
the allocation base. `arena_test` and `ondemand_test` cover the behavior.

### R2-3: explicit roots unavailable ó implemented, with one remaining defect

`mgc_arena_add_roots` and `mgc_arena_remove_roots` expose arena-scoped root
ranges. The test suite covers static-root exclusion, explicit retention, and
collection following removal for a single range.

The Windows interval-merging behavior prevents the remove operation from
reliably undoing a prior add when registrations overlap or are adjacent. This
is recorded as the third-review finding below.

### R2-4: stale destruction documentation ó resolved

The public comment now documents both the default drop policy and the opt-in
run-finalizers policy.

## Third-review finding

### 1. High: removing an added root range can fail on Windows

`mgc_arena_add_roots` and `mgc_arena_remove_roots` directly forward to the
collector's existing root-table operations. Under `ANY_MSWIN`, addition merges
overlapping and adjacent intervals. Removal, however, deletes a stored interval
only when that entire stored interval is contained within the requested removal
range.

For example:

1. Add `[a, b)`.
2. Add adjacent `[b, c)`.
3. Windows stores the merged interval `[a, c)`.
4. Remove `[a, b)`.
5. The stored `[a, c)` is not contained in `[a, b)`, so nothing is removed.

The same problem occurs for overlapping registrations. As a result, the public
API does not guarantee that passing the original range to
`mgc_arena_remove_roots` reverses the corresponding add. A caller can retain
objects indefinitely despite unregistering the range that held their pointers.

Recommended resolution: maintain caller registrations separately from the
collector's merged scan intervals, using reference-counted or reconstructed
intervals, or explicitly forbid overlapping and adjacent registrations and
return an error when that contract would be violated. The former provides the
more conventional add/remove semantics.

Add Windows-focused tests covering two adjacent ranges and two overlapping
ranges, removing each registration independently and checking retention after
each operation.

## Verification

An MSVC 19.40 syntax check now succeeds across all extracted sources,
`compat/gc_compat.c`, `arena_test.c`, and `ondemand_test.c`. The remaining
diagnostics are pre-existing CRT deprecation warnings for functions including
`getenv` and `_vsnprintf`.

This was not a complete CMake compile, link, and test run. The Visual Studio
generator did not discover its compiler in the current shell, while a Ninja
configuration stalled during CMake's compiler checks. Missing wrappers,
unresolved symbols, and runtime behavior therefore still require a normal
Windows build.

## Third-review conclusion

The second-review response is substantially correct and restores MSVC syntax
compilation. The remaining root-interval issue should be resolved before the
new add/remove API is treated as reliable on Windows. After that, full MSVC and
MinGW build-and-test runs remain the outstanding platform acceptance work.
