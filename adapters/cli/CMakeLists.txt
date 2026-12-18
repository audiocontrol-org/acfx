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

add_executable(atype
  atype-main.cpp
  atype-command-line.cpp
  atype-encode.cpp
  atype-metadata.cpp
  atype-output-file.cpp
  atype-wav-file.cpp
)
target_link_libraries(atype PRIVATE acfx_core)
target_compile_features(atype PRIVATE cxx_std_20)
# dr_wav's header, as a system include (its own warnings are not ours).
target_include_directories(atype SYSTEM PRIVATE "${dr_libs_SOURCE_DIR}")
acfx_use_a_type_encoder_measured_flags(atype)
set_target_properties(atype PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# Build-time provenance for the metadata: git HEAD and whether the sources the CLI is built from
# differ from it, the compiler and the configuration.
set(ACFX_ATYPE_PROVENANCE "${CMAKE_CURRENT_BINARY_DIR}/generated/atype-provenance.h")
add_custom_target(atype_provenance
  COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}" "-DOUTPUT=${ACFX_ATYPE_PROVENANCE}"
          "-DCOMPILER=${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}" "-DBUILD_TYPE=$<CONFIG>"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/atype-provenance-stamp.cmake"
  BYPRODUCTS "${ACFX_ATYPE_PROVENANCE}"
  COMMENT "Stamping the atype CLI's git provenance")
add_dependencies(atype atype_provenance)
target_include_directories(atype PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
