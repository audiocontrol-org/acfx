# SPDX-License-Identifier: GPL-3.0-or-later
# ============================================================================
# THE acfx COMMANDMENTS (repeated by design): commit & push early/often; ZERO git
# hooks ever; descriptive names, never numeric/ordinal prefixes (datestamps OK).
# ============================================================================
#
# The atype CLI (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
# Task 8; design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10; record
# §6): a thin adapter over the A-type encoder effect (core/effects/a-type-encoder/) that encodes a
# WAV file offline, in blocks of 512, and writes its metadata as JSON. WAV I/O is dr_wav (dr_libs,
# pinned in cmake/dependencies.cmake), compiled in atype-wav-file.cpp only.
#
# Build flags: acfx_use_a_type_encoder_measured_flags (-O3 -ffp-contract=fast, the measured flags;
# design §5) on the one target that compiles the effect, so a baseline (x86-64) or x86-64-v3 build
# reads its pinned real-time ceilings, and any other flags read "unmeasured". The flags apply to
# the whole target: no source file carries options of its own (the helper refuses that).

set(ACFX_ATYPE_SOURCES
  atype-main.cpp
  atype-command-line.cpp
  atype-encode.cpp
  atype-metadata.cpp
  atype-output-file.cpp
  atype-wav-file.cpp
)

# Build-time provenance for the metadata: git HEAD and whether the sources the CLI is built from
# differ from it, the compiler and the configuration.
set(ACFX_ATYPE_PROVENANCE "${CMAKE_CURRENT_BINARY_DIR}/generated/atype-provenance.h")
add_custom_target(atype_provenance
  COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}" "-DOUTPUT=${ACFX_ATYPE_PROVENANCE}"
          "-DCOMPILER=${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}" "-DBUILD_TYPE=$<CONFIG>"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/atype-provenance-stamp.cmake"
  BYPRODUCTS "${ACFX_ATYPE_PROVENANCE}"
  COMMENT "Stamping the atype CLI's git provenance")

# One CLI executable from the sources above, with the measured flags (one helper call per target).
function(acfx_add_atype_executable target)
  add_executable(${target} ${ACFX_ATYPE_SOURCES})
  target_link_libraries(${target} PRIVATE acfx_core)
  target_compile_features(${target} PRIVATE cxx_std_20)
  # dr_wav's header, as a system include (its own warnings are not ours).
  target_include_directories(${target} SYSTEM PRIVATE "${dr_libs_SOURCE_DIR}")
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
  acfx_use_a_type_encoder_measured_flags(${target})
  acfx_map_checkout_paths(${target})
  set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  add_dependencies(${target} atype_provenance)
endfunction()

# The shipping CLI.
acfx_add_atype_executable(atype)

# Test builds only (tests/adapters/cli/atype-cli-failure-test.cpp): the same CLI with every engine
# solve capped at 1 iteration and 1 rescue (ACFX_ATYPE_TEST_FORCED_FAILURE, the cap the effect's
# own failure tests use), so the engine-failure exit path is tested through an executable. The
# shipping atype never has this definition. A target-wide definition, not a source-file option
# (the identity helper refuses those).
if(ACFX_BUILD_TESTS)
  acfx_add_atype_executable(atype_forced_failure)
  target_compile_definitions(atype_forced_failure PRIVATE ACFX_ATYPE_TEST_FORCED_FAILURE=1)
endif()
