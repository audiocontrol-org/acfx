# SPDX-License-Identifier: GPL-3.0-or-later
# The A-type encoder C++ lab's host-side doctest executable (plan
# docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md). Kept apart from acfx_core_tests
# so that only the lab's tests compile with -ffp-contract=off (operator, 2026-12-16, decision 3):
# the lab rounds each product and sum separately, as its TypeScript reference does, while the
# rest of the suite keeps the compiler's default. Included from tests/CMakeLists.txt; each lab
# task adds its test sources to the list below.

add_executable(acfx_a_type_encoder_tests
  core/test-main.cpp
  # The allocation sentinel, for the lab's real-time test (Task 15).
  support/allocation-sentinel.cpp
  # Task 4: the generated parameter, filter and summing headers checked against the vendored
  # card values and gain-law fit, and their stamps against the reference fixture's.
  core/a-type-encoder-parameters-test.cpp
  # Task 5: the junction laws in core/primitives/circuit/models (diode recombination term and
  # limiting constants, forward and reverse junction limiting, the forward-active BJT law), and
  # Diode's existing behaviour side by side with a frozen copy (core/frozen/).
  core/junction-laws-test.cpp
  # Task 6: the lab's dense solve and the detector's 13-unknown system (rows, Jacobian, KCL forms).
  core/a-type-encoder-detector-system-test.cpp
  # Task 7: the detector's own rest, every capacitor open, against a hand solve by bisection.
  core/a-type-encoder-detector-rest-test.cpp
  # Task 8: the detector's trapezoidal trial and accept, both drives, and its sticky status.
  core/a-type-encoder-detector-step-test.cpp
  # Task 9: the cost gate (skipped by default; -tc="a-type-encoder cost*" --no-skip).
  core/a-type-encoder-cost-benchmark-test.cpp
  # After Task 9 (operator, 2026-12-16): the detector's bit-identical speed-ups, WARM (a sample's
  # later trials start from the previous trial) and FAST_CHECK (seriesCurrent from a start).
  core/a-type-encoder-detector-speedups-test.cpp
  # Task 10: the gain stage (attenuator law, limiter tables, make-up section).
  core/a-type-encoder-gain-stage-test.cpp
  # Level match plan (2026-12-19-a-type-encoder-level-match), Task 2: the level-match tracker.
  core/a-type-encoder-level-match-test.cpp
  # Task 11: the band compressor and its loop solve.
  core/a-type-encoder-band-compressor-test.cpp
  # Task 12: the summing networks and the whole encoder.
  core/a-type-encoder-encoder-test.cpp
  # Task 13: the lab's sensitivity floor per fixture trace (skipped by default;
  # -tc="a-type-encoder sensitivity floor*" --no-skip).
  core/a-type-encoder-sensitivity-floor-test.cpp
  # Task 14: the lab against the TypeScript reference fixture, within the approved tolerances.
  core/a-type-encoder-equivalence-detector-test.cpp
  core/a-type-encoder-equivalence-compressor-test.cpp
  core/a-type-encoder-equivalence-encoder-test.cpp
  # Task 14 amendment (operator, 2026-12-16): with WARM off, bit for bit with the fixture.
  core/a-type-encoder-bit-identity-test.cpp
  # Task 15: the lab's audio path allocates nothing and stays finite.
  core/a-type-encoder-no-allocation-test.cpp
  # Real-time engine plan (docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md),
  # Task 1: the lab at every generated rate (44.1, 48, 64, 96, 192, 320 kHz).
  core/a-type-encoder-rates-test.cpp
  # Task 2: the detector strings as tables, exact beyond the rails.
  core/a-type-encoder-string-tables-test.cpp
  # Task 3: the reduced real-time detector system and its Newton solve.
  core/a-type-encoder-realtime-detector-test.cpp
  # Task 4: the real-time band compressor, one joint solve per sample.
  core/a-type-encoder-realtime-band-compressor-test.cpp
  # Task 5: the real-time encoder.
  core/a-type-encoder-realtime-encoder-test.cpp
  # Task 6 amendment (operator, 2026-12-16): corner snapping and the limiter extension.
  core/a-type-encoder-realtime-corner-snapping-test.cpp
  # Task 6: the engine against the exact lab (the whole comparison set skipped by default;
  # -tc="*whole comparison set*" --no-skip).
  core/a-type-encoder-realtime-fidelity-test.cpp
  # Task 7's optimisation pass (operator, 2026-12-16): each faster path equals the one it replaces.
  core/a-type-encoder-realtime-hot-path-test.cpp
  # The AVX2 four-band path (operator, 2026-12-16): the vector exp and the CPU query.
  core/a-type-encoder-realtime-vector-lanes-test.cpp
  # The AVX2 four-band path against the scalar path: dispatch, decision 7 per lane, ε, no allocation.
  core/a-type-encoder-realtime-vector-path-test.cpp
  # Task 8: the real-time engine allocates nothing, both paths, every rate, a forced cap failure.
  core/a-type-encoder-realtime-no-allocation-test.cpp
  # The one rescue (operator, 2026-12-16, after Task 9's stop): the joint rows' Jacobian, the string recovery,
  # the regression onsets against the lab, the counter, decision 7 when both fail.
  core/a-type-encoder-realtime-rescue-test.cpp
  # Core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md), Task 0: the
  # live engine against its frozen copy from before the plan (core/frozen/a-type-encoder-engine-dec968a/).
  core/a-type-encoder-engine-baseline-test.cpp
  # Task 2: all 16 band combinations as line configurations (the band-off rule), their classes, and
  # every mask at every rate on both paths.
  core/a-type-encoder-line-configurations-test.cpp
  core/a-type-encoder-line-response-test.cpp
  # Task 3: the engine's hooks (all four compressors run, band output gain, Amount, detector timing,
  # the linked control voltage, the rest snapshot).
  core/a-type-encoder-engine-hooks-test.cpp
  core/a-type-encoder-engine-timing-test.cpp
  core/a-type-encoder-engine-link-test.cpp
  core/a-type-encoder-engine-rest-test.cpp
  core/a-type-encoder-engine-mask-test.cpp
  # The core effect (core/effects/a-type-encoder/; plan 2026-12-17, Tasks 4-6).
  core/a-type-encoder-effect-test.cpp
  core/a-type-encoder-effect-channels-test.cpp
  core/a-type-encoder-effect-presets-test.cpp
  core/a-type-encoder-effect-verification-test.cpp
  core/a-type-encoder-effect-transitions-test.cpp
  core/a-type-encoder-effect-subnormal-test.cpp
  # Task 7: the real-time warning's state from the pinned ceilings (design §5's table).
  core/a-type-encoder-effect-ceilings-test.cpp
  # Task 7 amendment (operator, 2026-12-17): the ceiling search's confirm-before-counting vote.
  core/a-type-encoder-ceiling-search-test.cpp
  # Task 7 (operator, 2026-12-17, "re-measure both ways"): the stereo measurement's engine pair is the effect's work.
  core/a-type-encoder-stereo-pair-test.cpp
  # Plugin panel plan (docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md), Task 2:
  # the effect's per-block meter feed and its clear-failure request.
  core/a-type-encoder-effect-meters-test.cpp
  # Level match plan (2026-12-19-a-type-encoder-level-match), Task 3: Level match in the effect.
  core/a-type-encoder-effect-level-match-test.cpp
  core/a-type-encoder-effect-level-match-lifecycle-test.cpp
  # Plan B (docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md), Task 1: the C1-C6
  # scoring rules in tools/a-type-encoder-scoring, on hand-built inputs, and the vendored C1-C6
  # fixtures (ACFX_A_TYPE_ENCODER_REFERENCE_DIR) through the JSON reader.
  core/a-type-encoder-scoring-rules-test.cpp
  core/a-type-encoder-scoring-c6-test.cpp
  # Operator, 2026-12-16: the band-limited C3/C4 level and C1's sine fit.
  core/a-type-encoder-scoring-measurement-test.cpp
  # Plan B, Task 2: the run list and the run pool.
  core/a-type-encoder-scoring-runner-test.cpp
)

# tests/ as an include root ("support/...", "core/frozen/...").
target_include_directories(acfx_a_type_encoder_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# tools/ on the include path for host-side tool code the tests exercise (the A-type encoder
# scoring runner, plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md).
target_include_directories(acfx_a_type_encoder_tests PRIVATE "${CMAKE_SOURCE_DIR}/tools")
# nlohmann/json is host-side only: this target links it; acfx_core never does.
target_link_libraries(acfx_a_type_encoder_tests PRIVATE acfx_core doctest::doctest nlohmann_json::nlohmann_json)
target_compile_features(acfx_a_type_encoder_tests PRIVATE cxx_std_20)
# No fused multiply-adds anywhere in this target (decision 3).
target_compile_options(acfx_a_type_encoder_tests PRIVATE -ffp-contract=off)
# The effect's build identity: none here (contraction off is not the measured flags, operator
# 2026-12-17), so real time reads "unmeasured"; the ceilings tests use the test-only seam.
acfx_set_a_type_encoder_build(acfx_a_type_encoder_tests)
# The effect's test-only seam (tests/core/a-type-encoder-effect-test-access.h): this target only.
target_compile_definitions(acfx_a_type_encoder_tests PRIVATE ACFX_A_TYPE_ENCODER_EFFECT_TEST_ACCESS=1)
# Absolute paths for the lab's tests:
#   FIXTURE_DIR        the adopted model's reference fixture (generated by the TypeScript reference);
#   REFERENCE_DIR      the vendored C1-C6 card fixtures (tests/fixtures/a-type-encoder/reference);
#   RESEARCH_DATA_DIR  the vendored research data (card-values.json, gain-law-fit.json).
target_compile_definitions(acfx_a_type_encoder_tests PRIVATE
  "ACFX_A_TYPE_ENCODER_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/fixtures/a-type-encoder/adopted-model-reference\""
  "ACFX_A_TYPE_ENCODER_REFERENCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/fixtures/a-type-encoder/reference\""
  "ACFX_A_TYPE_ENCODER_RESEARCH_DATA_DIR=\"${CMAKE_SOURCE_DIR}/docs/a-type-encoder/research/data\"")

# Registered with ctest as acfx_core_tests is: per test case when doctest's helper exists.
acfx_register_doctests(acfx_a_type_encoder_tests)

# The real-time engine under shipping flags (plan docs/superpowers/plans/
# 2026-12-16-a-type-encoder-real-time-engine.md, Task 7's optimisation pass, operator 2026-12-16):
# two measurement builds, run on purpose and not registered with ctest (the v3 build needs AVX2
# and FMA at run time). Each carries Task 7's benchmark, its ceiling pin and Task 6's fidelity
# test, so decision 2 is checked under the flags that are measured, and the core effect's ceiling
# writer, pin and cost (core effect plan Task 7), under the measured flags
# (acfx_use_a_type_encoder_measured_flags: -O3 -ffp-contract=fast, so the compiler fuses
# multiply-adds), which give the effect its build identity:
#   acfx_a_type_encoder_realtime_x86_64     the x86-64 baseline (SSE2);
#   acfx_a_type_encoder_realtime_x86_64_v3  -march=x86-64-v3 (AVX2, FMA, BMI2, F16C, LZCNT, MOVBE).
# The identity is derived by the compiler; the benchmark's "the measurement build is the build it
# measures" case fails (at run time, never the build) if it is not the variant's name
# (ACFX_REALTIME_BUILD), as on a compiler whose default -march is not the baseline.
# The engine's bound is decision 2, not bit-identity, so it may contract; the lab's own tests
# (acfx_a_type_encoder_tests) keep -ffp-contract=off. In these builds the lab, used only as the
# fidelity reference and to derive the edges, is compiled with the same flags (a rounding-level
# change to the reference, far below decision 2's bound). -march=native is never used: a shipping
# binary targets the baseline, with the v3 path chosen at run time.
# Only on a host that can be a measured build (Linux x86-64, GCC or Clang, 64-bit); elsewhere they
# are skipped, as is the detection probe below.
acfx_a_type_encoder_measurable_host(_measurable_host)
if(_measurable_host)
  foreach(_variant x86_64 x86_64_v3)
    set(_target acfx_a_type_encoder_realtime_${_variant})
    add_executable(${_target}
      core/test-main.cpp
      support/allocation-sentinel.cpp
      core/a-type-encoder-realtime-benchmark-test.cpp
      core/a-type-encoder-realtime-ceiling-test.cpp
      core/a-type-encoder-realtime-fidelity-test.cpp
      core/a-type-encoder-effect-benchmark-test.cpp)
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(${_target} PRIVATE acfx_core doctest::doctest nlohmann_json::nlohmann_json)
    target_compile_features(${_target} PRIVATE cxx_std_20)
    acfx_use_a_type_encoder_measured_flags(${_target})
    if(_variant STREQUAL "x86_64_v3")
      target_compile_options(${_target} PRIVATE -march=x86-64-v3)
    endif()
    target_compile_definitions(${_target} PRIVATE
      "ACFX_REALTIME_BUILD=\"${_variant}\""
      "ACFX_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
      "ACFX_A_TYPE_ENCODER_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/fixtures/a-type-encoder/adopted-model-reference\""
      "ACFX_A_TYPE_ENCODER_REFERENCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/fixtures/a-type-encoder/reference\""
      "ACFX_A_TYPE_ENCODER_RESEARCH_DATA_DIR=\"${CMAKE_SOURCE_DIR}/docs/a-type-encoder/research/data\"")
  endforeach()

  # The build identity's detection needs CMake 3.27 (below it the helper always gives none).
  if(CMAKE_VERSION VERSION_LESS 3.27)
    message(STATUS "acfx A-type encoder build identity probe skipped: CMake ${CMAKE_VERSION} (needs 3.27)")
  else()
    # The detection (cmake/acfx-a-type-encoder-build.cmake with
    # core/primitives/a-type-encoder/a-type-encoder-build-identity.h), on the probe project
    # tests/cmake/a-type-encoder-build-identity: per case and configuration (single- and, with
    # ninja, multi-config), the identity derived against the expected one.
    find_program(ACFX_NINJA_FOR_PROBE NAMES ninja)
    set(_probe_ninja "")
    if(ACFX_NINJA_FOR_PROBE)
      set(_probe_ninja "-DMULTI_CONFIG_MAKE_PROGRAM=${ACFX_NINJA_FOR_PROBE}")
    endif()
    add_test(NAME a_type_encoder_build_identity_detection
      COMMAND "${CMAKE_COMMAND}"
        "-DACFX_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/a-type-encoder-build-identity-probe"
        "-DGENERATOR=${CMAKE_GENERATOR}"
        "-DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
        "-DCXX_COMPILER=${CMAKE_CXX_COMPILER}"
        ${_probe_ninja}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/a-type-encoder-build-identity/check-build-identity.cmake")
  endif()
else()
  message(STATUS "acfx A-type encoder measurement targets and build identity probe skipped: "
                 "not a Linux x86-64 GCC/Clang 64-bit host (${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR} ${CMAKE_CXX_COMPILER_ID})")
endif()
