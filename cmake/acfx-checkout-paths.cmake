# SPDX-License-Identifier: GPL-3.0-or-later
# ============================================================================
# THE acfx COMMANDMENTS (repeated by design): commit & push early/often; ZERO git
# hooks ever; descriptive names, never numeric/ordinal prefixes (datestamps OK).
# ============================================================================
#
# acfx_map_checkout_paths(<target>...): the shipped binaries (the plugins, the atype CLI) do not
# carry the checkout's absolute path (core effect plan Task 9 review, 2026-12-18). GCC and Clang
# rewrite the source and build directories in __FILE__, debug information and the like:
# -ffile-prefix-map=<source>=. and -ffile-prefix-map=<build>=build. The build identity rule
# (cmake/acfx-a-type-encoder-build.cmake) reads only the -O levels, the -ffp-* options and its
# refused options, so this option leaves the measured identity as it was.

include_guard(GLOBAL)

function(acfx_map_checkout_paths)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$")
    return()
  endif()
  foreach(_target IN LISTS ARGN)
    if(TARGET ${_target})
      target_compile_options(${_target} PRIVATE
        "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build"
        "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
    endif()
  endforeach()
endfunction()
