# minigc Phase A: single-threaded, non-incremental, on-demand bdwgc baseline
# built from unmodified upstream sources in the parent directory.
# See docs/minigc-design.md.

cmake_minimum_required(VERSION 3.12)
project(minigc_baseline C)

set(BDWGC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# The Phase A baseline builds unmodified upstream bdwgc sources from the
# parent directory. It only exists inside a bdwgc checkout; a standalone
# minigc repository skips it (the extracted tree below is self-contained).
# It is also restricted to non-Windows hosts: it exists purely as the
# Linux-verified upstream reference; Windows validation targets the
# extracted library below.
if(EXISTS "${BDWGC_ROOT}/alloc.c" AND NOT WIN32)
  set(MINIGC_IN_BDWGC TRUE)
endif()

if(MINIGC_IN_BDWGC)

# Core collector sources (design doc section 3).
# Note: dbg_mlc.c is NOT part of the core; it is retained in Phase A only
# because upstream gctest references the debug API unconditionally.
  set(MINIGC_SRCS
    allchblk.c
    alloc.c
    blacklst.c
    dbg_mlc.c
    dyn_load.c
    finalize.c
    headers.c
    mach_dep.c
    malloc.c
    mallocx.c
    mark.c
    mark_rts.c
    misc.c
    new_hblk.c
    os_dep.c
    ptr_chck.c
    reclaim.c)
list(TRANSFORM MINIGC_SRCS PREPEND "${BDWGC_ROOT}/")

add_library(minigc STATIC ${MINIGC_SRCS} gc_ondemand.c)

target_include_directories(minigc
    PUBLIC "${BDWGC_ROOT}/include" "${CMAKE_CURRENT_SOURCE_DIR}")

# GC_THREADS deliberately NOT defined: no locking, single (main) stack only.
target_compile_definitions(minigc
    PRIVATE
        GC_DISABLE_INCREMENTAL  # no generational/incremental, no VDB
        NO_DEBUGGING            # trim diagnostic API
        DONT_USE_ATEXIT
    PUBLIC
        GC_NOT_DLL)             # static-library linkage on Windows

if(NOT MSVC)
    target_compile_options(minigc PRIVATE -Wall)
endif()

# ---------------------------------------------------------------- tests ---
enable_testing()

add_executable(gctest "${BDWGC_ROOT}/tests/gctest.c")
target_compile_definitions(gctest PRIVATE NO_TYPED_TEST NO_DEBUGGING)
target_link_libraries(gctest PRIVATE minigc)
add_test(NAME gctest COMMAND gctest)

add_executable(ondemand_test tests/ondemand_test.c)
target_link_libraries(ondemand_test PRIVATE minigc)
add_test(NAME ondemand_test COMMAND ondemand_test)
endif() # MINIGC_IN_BDWGC

# ------------------------------------------------- Phase B: extracted tree ---
# Same collector extracted into minigc/src + minigc/include (see design doc
# sections 5-6), with GC_gcollect patched to ignore GC_dont_gc.
file(GLOB MINIGC2_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")

add_library(minigc_extracted STATIC ${MINIGC2_SRCS} gc_ondemand.c)
target_include_directories(minigc_extracted
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(minigc_extracted
    PRIVATE GC_DISABLE_INCREMENTAL NO_DEBUGGING DONT_USE_ATEXIT
            MINIGC_EXTRACTED
    PUBLIC GC_NOT_DLL)
if(NOT MSVC)
    target_compile_options(minigc_extracted PRIVATE -Wall)
endif()

# The library owns no arena. compat/gc_compat.c is the optional
# caller-side legacy GC_* layer (it owns the single arena gctest uses).
add_library(minigc_compat STATIC compat/gc_compat.c)
target_compile_definitions(minigc_compat
    PRIVATE GC_DISABLE_INCREMENTAL NO_DEBUGGING DONT_USE_ATEXIT)
target_link_libraries(minigc_compat PUBLIC minigc_extracted)
if(NOT MSVC)
    target_compile_options(minigc_compat PRIVATE -Wall)
endif()

# tests/gctest.c is upstream gctest minus the debug-allocator API calls.
add_executable(gctest2 tests/gctest.c)
target_compile_definitions(gctest2 PRIVATE NO_TYPED_TEST NO_DEBUGGING)
if(WIN32)
  # gctest defines WinMain instead of main unless told otherwise; the
  # console-subsystem link then fails with an unresolved main.
  target_compile_definitions(gctest2 PRIVATE NO_WINMAIN_ENTRY)
endif()
if(MSVC)
  target_compile_definitions(gctest2 PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_definitions(minigc_extracted PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_definitions(minigc_compat PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
target_link_libraries(gctest2 PRIVATE minigc_compat)
add_test(NAME gctest2 COMMAND gctest2)

add_executable(ondemand_test2 tests/ondemand_test.c)
target_compile_definitions(ondemand_test2 PRIVATE MINIGC_EXTRACTED)
target_link_libraries(ondemand_test2 PRIVATE minigc_extracted)
add_test(NAME ondemand_test2 COMMAND ondemand_test2)

# Phase C: multiple independent arenas (see design doc section 8).
add_executable(arena_test tests/arena_test.c)
target_link_libraries(arena_test PRIVATE minigc_extracted)
add_test(NAME arena_test COMMAND arena_test)
