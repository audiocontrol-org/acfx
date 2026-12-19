cmake_minimum_required(VERSION 3.21)

# acfx — cross-platform audio DSP platform.
# One platform-independent core, four thin target adapters. Dependencies point
# only inward (adapters -> core; core -> nothing platform-specific).
project(acfx VERSION 0.1.0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Build-surface options. Each preset (CMakePresets.json) flips exactly the set
# of targets it needs; dependencies are fetched lazily to match (see
# cmake/dependencies.cmake), so the `test` preset stays lightweight.
# ---------------------------------------------------------------------------
option(ACFX_BUILD_TESTS   "Build the host-side doctest suite for core/"      OFF)
option(ACFX_BUILD_DESKTOP "Build the JUCE workbench + plugin adapters"       OFF)
option(ACFX_BUILD_DAISY   "Build the Daisy (libDaisy) adapter"               OFF)
option(ACFX_BUILD_TEENSY  "Build the Teensy adapter"                         OFF)
option(ACFX_BUILD_NUCLEO  "Build the NUCLEO-F446RE adapter"                  OFF)
option(ACFX_BUILD_CLI     "Build the atype command-line adapter (adapters/cli)" OFF)

# Keep CPM's source cache inside the repo (gitignored) for reproducible fetches.
# Set as a cache entry, and also when the cache holds a false value: CPM itself caches
# CPM_SOURCE_CACHE as OFF when it finds a plain variable, so a DEFINED test skipped this
# default on every reconfigure and CPM's directory guard then left CPMAddPackage undefined.
# An explicit -DCPM_SOURCE_CACHE=<path> is kept.
if(NOT CPM_SOURCE_CACHE)
  set(CPM_SOURCE_CACHE "${CMAKE_SOURCE_DIR}/external/.cpm-cache" CACHE PATH "CPM source cache" FORCE)
endif()

# ---------------------------------------------------------------------------
# C++ standard. The core compiles under both C++17 and C++20; the Effect/Generator
# concept contract-checks are guarded by __cpp_concepts in the headers, so the
# same source compiles either way. Desktop/test/Daisy build at C++20 (named
# concept checks); Teensy may be pinned lower by its toolchain file.
# ---------------------------------------------------------------------------
if(NOT DEFINED CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 20)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/dependencies.cmake)
# The A-type encoder's build identity (acfx_set_a_type_encoder_build), for every target that
# compiles its effect.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/acfx-a-type-encoder-build.cmake)
# The shipped binaries without the checkout's absolute path (acfx_map_checkout_paths).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/acfx-checkout-paths.cmake)
# DaisySP is linked into the shipped plugins (the SVF and the delay use it).
acfx_map_checkout_paths(DaisySP)

# ---------------------------------------------------------------------------
# acfx_core — the platform-independent spine. Header-only (INTERFACE): the DSP
# core, the Effect concept, the parameter model, and the SVF effect all live in
# headers under core/. It links DaisySP because core/primitives wraps DaisySP's
# Svf (a pure-DSP, platform-independent math library — Constitution IV permits
# the inward wrap).
# ---------------------------------------------------------------------------
add_library(acfx_core INTERFACE)
add_library(acfx::core ALIAS acfx_core)
target_include_directories(acfx_core INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/core")
target_compile_features(acfx_core INTERFACE cxx_std_17)
if(TARGET DaisySP)
  target_link_libraries(acfx_core INTERFACE DaisySP)
endif()

# ---------------------------------------------------------------------------
# acfx_analysis -- the host-only harmonic-analysis engine (harmonic-analysis
# feature, host/analysis/). Header-only (INTERFACE), like acfx_core: puts
# host/ on the include path so headers are included as
# "#include "analysis/window.h"" (mirroring acfx_core's core/ ->
# "primitives/..."). HOST-ONLY: never linked by MCU/core targets, only by
# acfx_core_tests here; desktop adapters link it when the live readout lands.
# ---------------------------------------------------------------------------
add_library(acfx_analysis INTERFACE)
add_library(acfx::analysis ALIAS acfx_analysis)
target_include_directories(acfx_analysis INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/host")
target_compile_features(acfx_analysis INTERFACE cxx_std_17)

# ---------------------------------------------------------------------------
# acfx_nucleo_support -- the platform-independent half of the NUCLEO-F446RE
# adapter (nucleo-f446-adapter feature, D1's two-layer decomposition): sample-
# format conversion, de-interleaving, the audio ring buffer, the parameter seam,
# and the MIDI-CC mapping. Header-only (INTERFACE), like acfx_core and
# acfx_analysis above.
#
# DELIBERATELY DECLARED UNCONDITIONALLY -- do NOT move this inside
# `if(ACFX_BUILD_NUCLEO)`. Per research R8: the host doctest suite builds under
# the `test` preset, which sets no toolchain and enables only ACFX_BUILD_TESTS,
# so a support library gated behind ACFX_BUILD_NUCLEO would be invisible to the
# host tests -- silently reproducing the untested-glue blind spot that D1's
# split exists to close (FR-002, FR-004a). That is also why this target carries
# NO TinyUSB, CMSIS, or board headers: anything needing silicon belongs in
# nucleo-main.cpp (FR-003). acfx_core / acfx_analysis set the precedent:
# declared at top level, consumed by whichever targets are enabled.
# ---------------------------------------------------------------------------
add_library(acfx_nucleo_support INTERFACE)
add_library(acfx::nucleo_support ALIAS acfx_nucleo_support)
target_include_directories(acfx_nucleo_support INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/adapters/nucleo/support"
  # A support header (dsp-block-path.h, T033) includes the platform-independent
  # core spine (dsp/audio-block.h) per FR-037. That is an inward-pointing
  # dependency, so the INTERFACE must carry core/'s include path — a header
  # search path only, NOT a link dependency (no acfx_core, no DaisySP). Without
  # this, a support-only consumer compiles until it first includes the block
  # path, then fails with a "file not found" three files from the cause.
  "${CMAKE_CURRENT_SOURCE_DIR}/core")
target_compile_features(acfx_nucleo_support INTERFACE cxx_std_17)

# ---------------------------------------------------------------------------
# Subdirectories, gated by the build-surface options.
# ---------------------------------------------------------------------------
if(ACFX_BUILD_DESKTOP)
  add_subdirectory(host/processor-node)
  # The reusable desktop effect-target factory (workbench + plugin per effect).
  # "We are going to make many effects": each adapter CMakeLists below calls the
  # factory once per effect, recompiling the shared adapter sources with the
  # concrete effect type/header injected via compile definitions.
  include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/acfx-effect-targets.cmake)
  add_subdirectory(adapters/workbench)
  add_subdirectory(adapters/plugin)
endif()

if(ACFX_BUILD_DAISY)
  # The reusable effect-target factory (firmware per effect). Include-guarded, so
  # it is safe to include here as well as in the desktop branch above.
  include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/acfx-effect-targets.cmake)
  add_subdirectory(adapters/daisy)
endif()

if(ACFX_BUILD_TEENSY)
  include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/acfx-effect-targets.cmake)
  add_subdirectory(adapters/teensy)
endif()

if(ACFX_BUILD_NUCLEO)
  include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/acfx-effect-targets.cmake)
  add_subdirectory(adapters/nucleo)
endif()

# The atype CLI (adapters/cli): under the cli preset, and under the test preset, whose
# tests/adapters/cli run it.
if(ACFX_BUILD_CLI OR ACFX_BUILD_TESTS)
  add_subdirectory(adapters/cli)
endif()

if(ACFX_BUILD_TESTS)
  enable_testing()
  # host/processor-node is desktop-only host code, but it is pure C++ (no JUCE),
  # so the test build includes it to exercise the EffectNode boundary too (once: a desktop
  # configuration with the tests, for the plugin's tests, has added it already).
  if(NOT TARGET acfx_host)
    add_subdirectory(host/processor-node)
  endif()
  add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# Lab harnesses — host-only diagnostic executables. Built under any host
# configuration (test or desktop). Never built under MCU configurations
# (daisy / teensy) because they have their own toolchains and no stdio.
# ---------------------------------------------------------------------------
if(ACFX_BUILD_TESTS OR ACFX_BUILD_DESKTOP)
  add_executable(acfx_lab_svf_harness
    core/labs/state-variable-filter/harness/svf-harness.cpp
  )
  target_link_libraries(acfx_lab_svf_harness PRIVATE acfx_core)
  target_compile_features(acfx_lab_svf_harness PRIVATE cxx_std_20)

  # Component-abstractions lab harness — mirrors acfx_lab_svf_harness exactly
  # (same linkage and feature). Minimal stub (task T001: Setup phase); real
  # assembled-circuit validations are added in later tasks (T016/T019).
  add_executable(acfx_lab_component_abstractions_harness
    core/labs/component-abstractions/harness/component-abstractions-harness.cpp
  )
  target_link_libraries(acfx_lab_component_abstractions_harness PRIVATE acfx_core)
  target_compile_features(acfx_lab_component_abstractions_harness PRIVATE cxx_std_20)

  # Passive-tone-stacks lab harness — mirrors acfx_lab_component_abstractions_harness
  # exactly (same linkage and feature). Drives the complex .ac solver over the
  # FMV/Baxandall stacks the tone-stack primitive builds; prints PASS/FAIL.
  add_executable(acfx_lab_passive_tone_stacks_harness
    core/labs/passive-tone-stacks/harness/passive-tone-stacks-harness.cpp
  )
  target_link_libraries(acfx_lab_passive_tone_stacks_harness PRIVATE acfx_core)
  target_compile_features(acfx_lab_passive_tone_stacks_harness PRIVATE cxx_std_20)

  # Diode-clippers lab harness — mirrors acfx_lab_passive_tone_stacks_harness
  # exactly (same linkage and feature). Drives the bounded transient nonlinear
  # solver over the diode-clipper netlists the primitive builds; prints PASS/FAIL
  # (RC recurrence + DC-limit oracle + assembled invariants + non-convergence).
  add_executable(acfx_lab_diode_clippers_harness
    core/labs/diode-clippers/harness/diode-clippers-harness.cpp
  )
  target_link_libraries(acfx_lab_diode_clippers_harness PRIVATE acfx_core)
  target_compile_features(acfx_lab_diode_clippers_harness PRIVATE cxx_std_20)

  # A-type encoder lab harness — mirrors acfx_lab_diode_clippers_harness (same linkage and
  # feature), plus -ffp-contract=off: the lab rounds each product and sum separately, as its
  # TypeScript reference does, and is built so wherever it runs (operator, 2026-12-16,
  # decision 3 of docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md). Prints each
  # band's detector rest and a -30 dBV 1 kHz burst's control voltage; exits nonzero on any
  # status failure.
  add_executable(acfx_lab_a_type_encoder_harness
    core/labs/a-type-encoder/harness/a-type-encoder-harness.cpp
  )
  target_link_libraries(acfx_lab_a_type_encoder_harness PRIVATE acfx_core)
  target_compile_features(acfx_lab_a_type_encoder_harness PRIVATE cxx_std_20)
  target_compile_options(acfx_lab_a_type_encoder_harness PRIVATE -ffp-contract=off)

  # The A-type encoder's C1-C6 scoring runner (plan B,
  # docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, Task 2): host-only, under the
  # test preset (nlohmann/json is a test-build dependency), not registered with ctest (a scored run
  # takes many minutes). The binary is build/test/acfx_a_type_encoder_scoring.
  if(ACFX_BUILD_TESTS)
    add_executable(acfx_a_type_encoder_scoring
      tools/a-type-encoder-scoring/scoring-runner.cpp
    )
    target_include_directories(acfx_a_type_encoder_scoring PRIVATE
      "${CMAKE_SOURCE_DIR}/tools" "${CMAKE_SOURCE_DIR}/tests")
    target_link_libraries(acfx_a_type_encoder_scoring PRIVATE acfx_core nlohmann_json::nlohmann_json)
    target_compile_features(acfx_a_type_encoder_scoring PRIVATE cxx_std_20)
    target_compile_options(acfx_a_type_encoder_scoring PRIVATE -ffp-contract=off)
    acfx_set_a_type_encoder_build(acfx_a_type_encoder_scoring)
    target_compile_definitions(acfx_a_type_encoder_scoring PRIVATE
      "ACFX_A_TYPE_ENCODER_REFERENCE_DIR=\"${CMAKE_SOURCE_DIR}/tests/fixtures/a-type-encoder/reference\""
      "ACFX_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\"")
    set_target_properties(acfx_a_type_encoder_scoring PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    # Build-time provenance (git HEAD and the dirty state), checked again when the runner starts.
    set(ACFX_SCORING_PROVENANCE "${CMAKE_BINARY_DIR}/generated/a-type-encoder-scoring/provenance-stamp.h")
    add_custom_target(acfx_a_type_encoder_scoring_provenance
      COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}" "-DOUTPUT=${ACFX_SCORING_PROVENANCE}"
              -P "${CMAKE_SOURCE_DIR}/tools/a-type-encoder-scoring/provenance-stamp.cmake"
      BYPRODUCTS "${ACFX_SCORING_PROVENANCE}"
      COMMENT "Stamping the scoring runner's git provenance")
    add_dependencies(acfx_a_type_encoder_scoring acfx_a_type_encoder_scoring_provenance)
    target_include_directories(acfx_a_type_encoder_scoring PRIVATE "${CMAKE_BINARY_DIR}/generated")
  endif()

  # Opamp-stages lab harness — mirrors acfx_lab_diode_clippers_harness exactly
  # (same linkage and feature), plus the tests/ include root: like the
  # saturation/envelope-follower harnesses, this harness drives its
  # sine-drive / DC-settle / energy measurements through the SHARED
  # opamp-stages measurement rig (tests/core/opamp-stage-test-support.h)
  # rather than reimplementing it — that header is deliberately doctest-free
  # (header-only, no CHECK/REQUIRE), so only the include path is needed, no
  # test-target linkage. Drives the bounded nullor MNA augmentation solver
  # over the opamp-stage netlists the primitive builds; prints PASS/FAIL.
  add_executable(acfx_lab_opamp_stages_harness
    core/labs/opamp-stages/harness/opamp-stages-harness.cpp
  )
  target_include_directories(acfx_lab_opamp_stages_harness PRIVATE "${CMAKE_SOURCE_DIR}/tests")
  target_link_libraries(acfx_lab_opamp_stages_harness PRIVATE acfx_core)
  target_compile_features(acfx_lab_opamp_stages_harness PRIVATE cxx_std_20)

  # Waveshaping lab harness — mirrors acfx_lab_svf_harness exactly (same
  # linkage and feature). The harness is a required, completed deliverable;
  # a missing source file should fail configure, not silently drop the target.
  add_executable(acfx_lab_waveshaping_harness
    core/labs/waveshaping/harness/waveshaping-harness.cpp
  )
  target_link_libraries(acfx_lab_waveshaping_harness PRIVATE acfx_core acfx_analysis)
  target_compile_features(acfx_lab_waveshaping_harness PRIVATE cxx_std_20)

  # Saturation lab harness — same linkage as the two harnesses above, plus the
  # tests/ include root: unlike the SVF/waveshaping harnesses (self-contained
  # per the SVF-harness precedent), this harness drives its measurements
  # through the SHARED measurement infrastructure
  # (tests/core/measurement-support.h — meastest::harmonicSignature /
  # meastest::aliasingMeasure) per spec.md US5's acceptance scenario 1. That
  # header and its support/measurement/*.h dependencies are header-only, so
  # only the include path is needed — no test-target linkage.
  add_executable(acfx_lab_saturation_harness
    core/labs/saturation/harness/saturation-harness.cpp
  )
  target_include_directories(acfx_lab_saturation_harness PRIVATE "${CMAKE_SOURCE_DIR}/tests")
  # acfx_analysis: this harness includes core/measurement-support.h, which
  # includes the tests/support/measurement/*.h re-export shims that now
  # forward to host/analysis/*.h (harmonic-analysis T007, analyze finding F1).
  target_link_libraries(acfx_lab_saturation_harness PRIVATE acfx_core acfx_analysis)
  target_compile_features(acfx_lab_saturation_harness PRIVATE cxx_std_20)

  # Program-dependent saturation lab harness — same linkage as
  # acfx_lab_saturation_harness. Minimal stub (task T005: Setup phase); real
  # measurement evidence (task T039) will extend this with orthogonality/THD-vs-
  # level/step-response measurements via the shared measurement infrastructure
  # (tests/core/measurement-support.h). Header-only dependency, so only the
  # include path is needed.
  add_executable(acfx_lab_program_dependent_saturation_harness
    core/labs/program-dependent-saturation/harness/program-dependent-saturation-harness.cpp
  )
  target_include_directories(acfx_lab_program_dependent_saturation_harness PRIVATE "${CMAKE_SOURCE_DIR}/tests")
  target_link_libraries(acfx_lab_program_dependent_saturation_harness PRIVATE acfx_core acfx_analysis)
  target_compile_features(acfx_lab_program_dependent_saturation_harness PRIVATE cxx_std_20)

  # Envelope-follower lab harness — same linkage as acfx_lab_saturation_harness,
  # plus the tests/ include root: like the saturation harness, this harness
  # drives its measurements through the SHARED measurement infrastructure
  # (tests/core/measurement-support.h) per spec.md, rather than reimplementing
  # a second spectral engine. That header and its support/measurement/*.h
  # dependencies are header-only, so only the include path is needed — no
  # test-target linkage.
  add_executable(acfx_lab_envelope_follower_harness
    core/labs/envelope-follower/harness/envelope-follower-harness.cpp
  )
  target_include_directories(acfx_lab_envelope_follower_harness PRIVATE "${CMAKE_SOURCE_DIR}/tests")
  # acfx_analysis: this harness includes core/measurement-support.h, which
  # includes the tests/support/measurement/*.h re-export shims that now
  # forward to host/analysis/*.h (harmonic-analysis T007, analyze finding F1).
  target_link_libraries(acfx_lab_envelope_follower_harness PRIVATE acfx_core acfx_analysis)
  target_compile_features(acfx_lab_envelope_follower_harness PRIVATE cxx_std_20)

  # Compressor lab harness — self-contained host-only stub (task T005: Setup
  # phase). Mirrors the envelope-follower harness structure: a direct
  # instantiation of acfx::GainComputer with representative parameter sets,
  # printing static-curve evidence to stdout. Real measurement evidence (task
  # T040) will extend this with ballistics measurements via externally-driven
  # level inputs. No shared measurement infrastructure needed at this stage.
  add_executable(acfx_lab_compressor_harness
    core/labs/compressor/harness/compressor-harness.cpp
  )
  target_link_libraries(acfx_lab_compressor_harness PRIVATE acfx_core)
  target_compile_features(acfx_lab_compressor_harness PRIVATE cxx_std_20)

  # Oversampling lab harness — same linkage as acfx_lab_saturation_harness,
  # plus the tests/ include root: like the saturation harness, this harness
  # drives its aliasing-reduction evidence through the SHARED measurement
  # infrastructure (tests/core/measurement-support.h — meastest::aliasingMeasure)
  # per the lab README's "Measured evidence" section, rather than reimplementing
  # a second spectral engine. That header and its support/measurement/*.h
  # dependencies are header-only, so only the include path is needed — no
  # test-target linkage.
  add_executable(acfx_lab_oversampling_harness
    core/labs/oversampling/harness/oversampling-harness.cpp
  )
  target_include_directories(acfx_lab_oversampling_harness PRIVATE "${CMAKE_SOURCE_DIR}/tests")
  # acfx_analysis: this harness includes core/measurement-support.h, which
  # includes the tests/support/measurement/*.h re-export shims that now
  # forward to host/analysis/*.h (harmonic-analysis T007, analyze finding F1).
  target_link_libraries(acfx_lab_oversampling_harness PRIVATE acfx_core acfx_analysis)
  target_compile_features(acfx_lab_oversampling_harness PRIVATE cxx_std_20)

  # Tape-dynamics lab harness — same linkage as
  # acfx_lab_saturation_harness. Minimal stub (task T005: Setup phase); real
  # measurement evidence (task T020) will extend this with hysteresis/saturation
  # measurements via the shared measurement infrastructure
  # (tests/core/measurement-support.h). Header-only dependency, so only the
  # include path is needed.
  add_executable(acfx_lab_tape_dynamics_harness
    core/labs/tape-dynamics/harness/tape-dynamics-harness.cpp
  )
  target_include_directories(acfx_lab_tape_dynamics_harness PRIVATE "${CMAKE_SOURCE_DIR}/tests")
  target_link_libraries(acfx_lab_tape_dynamics_harness PRIVATE acfx_core acfx_analysis)
  target_compile_features(acfx_lab_tape_dynamics_harness PRIVATE cxx_std_20)
endif()
