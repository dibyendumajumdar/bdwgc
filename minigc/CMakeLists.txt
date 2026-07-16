# minigc Phase A: single-threaded, non-incremental, on-demand bdwgc baseline
# built from unmodified upstream sources in the parent directory.
# See docs/minigc-design.md.

cmake_minimum_required(VERSION 3.12)
project(minigc_baseline C)

set(BDWGC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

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
