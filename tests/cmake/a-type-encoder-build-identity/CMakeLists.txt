# SPDX-License-Identifier: GPL-3.0-or-later
# ============================================================================
# THE acfx COMMANDMENTS (repeated by design): commit & push early/often; ZERO git
# hooks ever; descriptive names, never numeric/ordinal prefixes (datestamps OK).
# ============================================================================
#
# The build identity probe project (cmake/acfx-a-type-encoder-build.cmake and
# core/primitives/a-type-encoder/a-type-encoder-build-identity.h; operator decisions "detect and
# use" and "only the measured flags", 2026-12-17). check-build-identity.cmake configures it per
# configuration and builds each case alone: one object library per case, compiling probe.cpp,
# which fails unless the derived identity is the case's expectation. Debug never has an identity.
# Needs a Linux x86-64 GCC or Clang host (the cases use x86 -march options).
cmake_minimum_required(VERSION 3.21)
project(acfx_a_type_encoder_build_identity_probe LANGUAGES CXX)

if(NOT DEFINED ACFX_SOURCE_DIR)
  message(FATAL_ERROR "ACFX_SOURCE_DIR (the acfx checkout) is required")
endif()
include("${ACFX_SOURCE_DIR}/cmake/acfx-a-type-encoder-build.cmake")

# ACFX_PROBE_DOUBLE_CALL: the helper called twice on one target, with an interface -O2 or
# contraction off linked after (whose options the second call's evaluation would miss); the
# configure must fail. use_then_set, use_twice, set_twice.
if(ACFX_PROBE_DOUBLE_CALL)
  add_library(double_call OBJECT "${CMAKE_CURRENT_LIST_DIR}/probe.cpp")
  add_library(interface_o2_contraction_off INTERFACE)
  target_compile_options(interface_o2_contraction_off INTERFACE -O2 -ffp-contract=off)
  if(ACFX_PROBE_DOUBLE_CALL STREQUAL "use_then_set")
    acfx_use_a_type_encoder_measured_flags(double_call)
    acfx_set_a_type_encoder_build(double_call)
  elseif(ACFX_PROBE_DOUBLE_CALL STREQUAL "use_twice")
    acfx_use_a_type_encoder_measured_flags(double_call)
    acfx_use_a_type_encoder_measured_flags(double_call)
  else()
    target_compile_options(double_call PRIVATE -O3 -ffp-contract=fast)
    acfx_set_a_type_encoder_build(double_call)
    acfx_set_a_type_encoder_build(double_call)
  endif()
  target_link_libraries(double_call PRIVATE interface_o2_contraction_off)
  return()
endif()

# probe(<case> <expected outside Debug: x86_64, x86_64_v3, none or rejected> [compile options...])
# Gives the case the measured flags and its identity, then its own options (added after the
# helper's call, so a late option is the ordinary case here).
# ACFX_PROBE_SOURCE, when set, names another copy of probe.cpp to compile (for source-file
# properties, which every target compiling the same file would share).
function(probe case expected)
  set(_source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/probe.cpp")
  if(ACFX_PROBE_SOURCE)
    set(_source "${ACFX_PROBE_SOURCE}")
  endif()
  add_library(${case} OBJECT "${_source}")
  target_include_directories(${case} PRIVATE "${ACFX_SOURCE_DIR}/core")
  set_property(TARGET ${case} PROPERTY CXX_STANDARD 20)
  set_property(GLOBAL APPEND PROPERTY ACFX_PROBE_CASES "${case}=${expected}")
  if(NOT expected STREQUAL "rejected")
    target_compile_definitions(${case} PRIVATE
      "ACFX_PROBE_CASE=${case}" "ACFX_PROBE_EXPECTED=\"$<IF:$<CONFIG:Debug>,none,${expected}>\"")
  endif()
  if(ARGN)
    target_compile_options(${case} PRIVATE ${ARGN})
  endif()
endfunction()

# probe_bare(<case> <expected>): the case alone, no flags and no helper call; the caller adds
# its options and calls the helper (cases whose options are not the measured flags).
function(probe_bare case expected)
  add_library(${case} OBJECT "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/probe.cpp")
  target_include_directories(${case} PRIVATE "${ACFX_SOURCE_DIR}/core")
  set_property(TARGET ${case} PROPERTY CXX_STANDARD 20)
  set_property(GLOBAL APPEND PROPERTY ACFX_PROBE_CASES "${case}=${expected}")
  target_compile_definitions(${case} PRIVATE
    "ACFX_PROBE_CASE=${case}" "ACFX_PROBE_EXPECTED=\"$<IF:$<CONFIG:Debug>,none,${expected}>\"")
endfunction()

# The measured builds.
probe(plain x86_64)
acfx_use_a_type_encoder_measured_flags(plain)
probe(v3 x86_64_v3 -march=x86-64-v3)
acfx_use_a_type_encoder_measured_flags(v3)

# Instruction sets that are not exactly a measured one.
foreach(_case IN ITEMS
    "v2|-march=x86-64-v2" "sandybridge|-march=sandybridge" "avx|-mavx" "v4|-march=x86-64-v4"
    "native|-march=native" "avx2|-mavx2" "haswell|-march=haswell" "v3_aes|-march=x86-64-v3;-maes"
    "v3_without_fma|-march=x86-64-v3;-mno-fma" "sse3|-msse3" "popcnt|-mpopcnt"
    "m32|-m32" "mx32|-mx32")
  string(REPLACE "|" ";" _parts "${_case}")
  list(POP_FRONT _parts _name)
  probe(${_name} none ${_parts})
  acfx_use_a_type_encoder_measured_flags(${_name})
endforeach()

# Options from a dependency's interface, and options added after the helper's call.
add_library(interface_avx2 INTERFACE)
target_compile_options(interface_avx2 INTERFACE -mavx2)
probe(interface_avx2_dependency none)
acfx_use_a_type_encoder_measured_flags(interface_avx2_dependency)
target_link_libraries(interface_avx2_dependency PRIVATE interface_avx2)

add_library(interface_v3 INTERFACE)
target_compile_options(interface_v3 INTERFACE -march=x86-64-v3)
probe(interface_v3_dependency x86_64_v3)
acfx_use_a_type_encoder_measured_flags(interface_v3_dependency)
target_link_libraries(interface_v3_dependency PRIVATE interface_v3)

add_library(interface_o2 INTERFACE)
target_compile_options(interface_o2 INTERFACE -O2)
probe(interface_o2_dependency none)
acfx_use_a_type_encoder_measured_flags(interface_o2_dependency)
target_link_libraries(interface_o2_dependency PRIVATE interface_o2)

probe(late_v3 x86_64_v3)
acfx_use_a_type_encoder_measured_flags(late_v3)
target_compile_options(late_v3 PRIVATE -march=x86-64-v3)

probe(late_avx2 none)
acfx_use_a_type_encoder_measured_flags(late_avx2)
target_compile_options(late_avx2 PRIVATE -mavx2)

probe(late_o2 none)
acfx_use_a_type_encoder_measured_flags(late_o2)
target_compile_options(late_o2 PRIVATE -O2)

probe(late_contraction_off none)
acfx_use_a_type_encoder_measured_flags(late_contraction_off)
target_compile_options(late_contraction_off PRIVATE -ffp-contract=off)

# A configuration-dependent option: v3 in Release only.
probe(release_only_v3 "$<IF:$<CONFIG:Release>,x86_64_v3,x86_64>" "$<$<CONFIG:Release>:-march=x86-64-v3>")
acfx_use_a_type_encoder_measured_flags(release_only_v3)

# Optimisation and contraction other than the measured flags (helper only, own options).
foreach(_case IN ITEMS
    "o2|-O2;-ffp-contract=fast" "o0|-O0;-ffp-contract=fast" "og|-Og;-ffp-contract=fast"
    "os|-Os;-ffp-contract=fast" "o3_contraction_off|-O3;-ffp-contract=off"
    "o3_contraction_on|-O3;-ffp-contract=on" "o3_contraction_unset|-O3"
    "contraction_fast_unoptimised|-ffp-contract=fast" "o3_fast_math|-O3;-ffp-contract=fast;-ffast-math"
    "ofast|-O3;-ffp-contract=fast;-Ofast" "o3_no_signed_zeros|-O3;-ffp-contract=fast;-fno-signed-zeros"
    "o3_x87_math|-O3;-ffp-contract=fast;-mfpmath=387"
    "regular_tests|-ffp-contract=off")
  string(REPLACE "|" ";" _parts "${_case}")
  list(POP_FRONT _parts _name)
  probe_bare(${_name} none)
  target_compile_options(${_name} PRIVATE ${_parts})
  acfx_set_a_type_encoder_build(${_name})
endforeach()

# The measured flags given twice, and in the other order: still the measured flags.
probe_bare(measured_flags_repeated x86_64)
target_compile_options(measured_flags_repeated PRIVATE -ffp-contract=fast -O3 -O3)
acfx_set_a_type_encoder_build(measured_flags_repeated)

# The old-style COMPILE_FLAGS string.
probe(compile_flags_string none)
acfx_use_a_type_encoder_measured_flags(compile_flags_string)
set_property(TARGET compile_flags_string PROPERTY COMPILE_FLAGS "-O2")

# Options in a directory's or configuration's global flags (CMAKE_CXX_FLAGS, as
# CMAKE_CXX_FLAGS_INIT, a toolchain file or CXXFLAGS would set them, and CMAKE_CXX_FLAGS_<CONFIG>).
function(probe_flags_directory case variable flags expected)
  set(ACFX_PROBE_FLAGS_CASE ${case})
  set(ACFX_PROBE_FLAGS_VARIABLE ${variable})
  set(ACFX_PROBE_FLAGS "${flags}")
  set(ACFX_PROBE_FLAGS_EXPECTED "${expected}")
  add_subdirectory(flags-directory ${case})
endfunction()
probe_flags_directory(directory_fast_math CMAKE_CXX_FLAGS "-ffast-math" none)
probe_flags_directory(directory_sanitize_address CMAKE_CXX_FLAGS "-fsanitize=address" none)
probe_flags_directory(directory_unsafe_math CMAKE_CXX_FLAGS "-funsafe-math-optimizations" none)
probe_flags_directory(directory_no_inline_profiling CMAKE_CXX_FLAGS "-fno-inline -fno-tree-vectorize -pg" none)
probe_flags_directory(directory_march_k8 CMAKE_CXX_FLAGS "-march=k8" none)
probe_flags_directory(directory_lto CMAKE_CXX_FLAGS "-flto" none)
probe_flags_directory(release_flags_inexact_math CMAKE_CXX_FLAGS_RELEASE "-fno-signed-zeros -fassociative-math -fno-trapping-math"
                      "$<IF:$<CONFIG:Release>,none,x86_64>")
# The global -O level and contraction come before the target's options on the command line, so
# the target's -O3 -ffp-contract=fast are the ones in force: still the measured build.
probe_flags_directory(directory_o2_contraction_off CMAKE_CXX_FLAGS "-O2 -ffp-contract=off" x86_64)

# A source file's own options (they follow the target's on the command line).
configure_file("${CMAKE_CURRENT_LIST_DIR}/probe.cpp" "${CMAKE_BINARY_DIR}/source-options/probe.cpp" COPYONLY)
set(ACFX_PROBE_SOURCE "${CMAKE_BINARY_DIR}/source-options/probe.cpp")
probe(source_file_options none)
acfx_use_a_type_encoder_measured_flags(source_file_options)
set_source_files_properties("${ACFX_PROBE_SOURCE}" PROPERTIES COMPILE_OPTIONS "-O2;-ffp-contract=off")
configure_file("${CMAKE_CURRENT_LIST_DIR}/probe.cpp" "${CMAKE_BINARY_DIR}/source-flags/probe.cpp" COPYONLY)
set(ACFX_PROBE_SOURCE "${CMAKE_BINARY_DIR}/source-flags/probe.cpp")
probe(source_file_flags none)
acfx_use_a_type_encoder_measured_flags(source_file_flags)
set_source_files_properties("${ACFX_PROBE_SOURCE}" PROPERTIES COMPILE_FLAGS "-fno-inline")
unset(ACFX_PROBE_SOURCE)

# Instrumentation, inlining, vectorisation and inexact math on the target.
foreach(_case IN ITEMS
    "target_sanitize_address|-fsanitize=address" "target_sanitize_undefined|-fsanitize=undefined"
    "target_no_inline|-fno-inline" "target_no_inline_small|-fno-inline-small-functions"
    "target_no_tree_vectorize|-fno-tree-vectorize" "target_profiling|-pg" "target_coverage|--coverage"
    "target_profile_generate|-fprofile-generate" "target_instrument_functions|-finstrument-functions"
    "target_associative_math|-fassociative-math" "target_no_trapping_math|-fno-trapping-math"
    "march_k8|-march=k8" "march_x86_64_then_k8|-march=x86-64;-march=k8" "mtune_native|-mtune=native"
    "mtune_haswell|-mtune=haswell")
  string(REPLACE "|" ";" _parts "${_case}")
  list(POP_FRONT _parts _name)
  probe(${_name} none ${_parts})
  acfx_use_a_type_encoder_measured_flags(${_name})
endforeach()
# Link-time optimisation (Task 7 final review): the code is then compiled again at link time, under
# flags this check never sees, so an LTO build is never the measured build. As an option on the
# target, in the directory's flags, and through CMake's own INTERPROCEDURAL_OPTIMIZATION (on the
# target, per configuration, and initialised from CMAKE_INTERPROCEDURAL_OPTIMIZATION).
foreach(_case IN ITEMS "target_lto|-flto" "target_lto_auto|-flto=auto" "target_lto_thin|-flto=4")
  string(REPLACE "|" ";" _parts "${_case}")
  list(POP_FRONT _parts _name)
  probe(${_name} none ${_parts})
  acfx_use_a_type_encoder_measured_flags(${_name})
endforeach()
probe(ipo_property none)
acfx_use_a_type_encoder_measured_flags(ipo_property)
set_property(TARGET ipo_property PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
probe(ipo_release_property "$<IF:$<CONFIG:Release>,none,x86_64>")
acfx_use_a_type_encoder_measured_flags(ipo_release_property)
set_property(TARGET ipo_release_property PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
probe(ipo_variable none)
unset(CMAKE_INTERPROCEDURAL_OPTIMIZATION)
acfx_use_a_type_encoder_measured_flags(ipo_variable)

# A generator-expression source (Task 7 final review): its own options cannot be checked.
probe(generator_expression_source none)
acfx_use_a_type_encoder_measured_flags(generator_expression_source)
target_sources(generator_expression_source PRIVATE "$<$<BOOL:1>:${CMAKE_CURRENT_LIST_DIR}/extra-source.cpp>")
# A dependency's INTERFACE_SOURCES (as JUCE's modules add theirs, Task 8 re-review I-1): they compile
# under the consuming target's own options, already checked, so they keep its identity, directly
# or transitively, unless one of them carries its own options or is a generator expression.
add_library(interface_with_sources INTERFACE)
target_sources(interface_with_sources INTERFACE "${CMAKE_CURRENT_LIST_DIR}/extra-source.cpp")
add_library(interface_through_sources INTERFACE)
target_link_libraries(interface_through_sources INTERFACE interface_with_sources)
probe(interface_sources_dependency x86_64)
acfx_use_a_type_encoder_measured_flags(interface_sources_dependency)
target_link_libraries(interface_sources_dependency PRIVATE interface_with_sources)
probe(interface_sources_transitive x86_64)
acfx_use_a_type_encoder_measured_flags(interface_sources_transitive)
target_link_libraries(interface_sources_transitive PRIVATE interface_through_sources)
foreach(_case IN ITEMS "interface_source_options|COMPILE_OPTIONS|-O2" "interface_source_flags|COMPILE_FLAGS|-fno-inline")
  string(REPLACE "|" ";" _parts "${_case}")
  list(GET _parts 0 _name)
  list(GET _parts 1 _property)
  list(GET _parts 2 _value)
  configure_file("${CMAKE_CURRENT_LIST_DIR}/extra-source.cpp" "${CMAKE_BINARY_DIR}/${_name}/extra-source.cpp" COPYONLY)
  add_library(${_name}_library INTERFACE)
  target_sources(${_name}_library INTERFACE "${CMAKE_BINARY_DIR}/${_name}/extra-source.cpp")
  set_source_files_properties("${CMAKE_BINARY_DIR}/${_name}/extra-source.cpp" PROPERTIES ${_property} "${_value}")
  probe(${_name} none)
  acfx_use_a_type_encoder_measured_flags(${_name})
  target_link_libraries(${_name} PRIVATE ${_name}_library)
endforeach()
add_library(interface_generator_expression_library INTERFACE)
target_sources(interface_generator_expression_library INTERFACE "$<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/extra-source.cpp>")
probe(interface_generator_expression_source none)
acfx_use_a_type_encoder_measured_flags(interface_generator_expression_source)
target_link_libraries(interface_generator_expression_source PRIVATE interface_generator_expression_library)
# A dependency without sources of its own: still the measured build.
add_library(interface_plain INTERFACE)
target_compile_definitions(interface_plain INTERFACE ACFX_PROBE_INTERFACE_PLAIN=1)
probe(interface_plain_dependency x86_64)
acfx_use_a_type_encoder_measured_flags(interface_plain_dependency)
target_link_libraries(interface_plain_dependency PRIVATE interface_plain)

# The measured -march and -mtune spelled out: still the measured builds.
probe(march_x86_64 x86_64 -march=x86-64)
acfx_use_a_type_encoder_measured_flags(march_x86_64)
probe(march_x86_64_v3_mtune_generic x86_64_v3 -march=x86-64-v3 -mtune=generic)
acfx_use_a_type_encoder_measured_flags(march_x86_64_v3_mtune_generic)

# Another reader of the target's options: a generated file, and a definition of the target's
# own, each evaluating its transitive COMPILE_OPTIONS (an interface -O2 linked).
add_library(interface_o2_for_readers INTERFACE)
target_compile_options(interface_o2_for_readers INTERFACE -O2)
probe(options_read_by_generated_file none)
acfx_use_a_type_encoder_measured_flags(options_read_by_generated_file)
target_link_libraries(options_read_by_generated_file PRIVATE interface_o2_for_readers)
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/options-read-$<CONFIG>.txt"
     CONTENT "$<TARGET_PROPERTY:options_read_by_generated_file,COMPILE_OPTIONS>")
probe(options_read_by_own_definition none)
acfx_use_a_type_encoder_measured_flags(options_read_by_own_definition)
target_link_libraries(options_read_by_own_definition PRIVATE interface_o2_for_readers)
target_compile_definitions(options_read_by_own_definition PRIVATE
  "ACFX_PROBE_OPTIONS=$<JOIN:$<TARGET_PROPERTY:options_read_by_own_definition,COMPILE_OPTIONS>,_>")

# A second helper call on one target is a configure error (check-build-identity.cmake configures
# these alone, ACFX_PROBE_DOUBLE_CALL); see the top of this file.

# The macro hand-set on an unoptimised compile: the compiler's own macros still refuse it.
probe_bare(hand_set_measured_unoptimised none)
target_compile_definitions(hand_set_measured_unoptimised PRIVATE ACFX_A_TYPE_ENCODER_MEASURED_FLAGS=1)
target_compile_options(hand_set_measured_unoptimised PRIVATE -O0)

# The identity itself set by hand: refused at compile time.
probe(hand_set_identity rejected)
target_compile_definitions(hand_set_identity PRIVATE "ACFX_A_TYPE_ENCODER_BUILD=\"x86_64\"")

get_property(_cases GLOBAL PROPERTY ACFX_PROBE_CASES)
file(WRITE "${CMAKE_BINARY_DIR}/probe-cases.txt" "${_cases}")
