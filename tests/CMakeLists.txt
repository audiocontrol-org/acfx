# Host-side doctest suite for the platform-independent core (Constitution VIII,
# FR-013). Builds one binary from all tests/core/* sources + the allocation
# sentinel, links the core spine + the host boundary, and registers with ctest so
# `ctest --preset test` runs everything.

# acfx_register_doctests(<target>): registers a doctest executable with ctest, one ctest per test
# case when doctest's CMake helper exists (the whole binary otherwise). A ctest whose filter matches
# no test case fails ("test cases: 0 |"): a name that ctest or doctest's filter splits (a ';' in a
# test case name, for one) would otherwise pass while running nothing (Task 9 review I1).
set(_acfx_doctest_module "${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake")
if(EXISTS "${_acfx_doctest_module}")
  include("${_acfx_doctest_module}")
endif()
# An optional second argument prefixes the ctest names (one source built into several binaries).
function(acfx_register_doctests target)
  set(_prefix "")
  if(ARGC GREATER 1)
    set(_prefix "${ARGV1}")
  endif()
  if(COMMAND doctest_discover_tests)
    doctest_discover_tests(${target} TEST_PREFIX "${_prefix}" PROPERTIES FAIL_REGULAR_EXPRESSION "test cases: +0 [|]")
  else()
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES FAIL_REGULAR_EXPRESSION "test cases: +0 [|]")
  endif()
endfunction()

add_executable(acfx_core_tests
  core/test-main.cpp
  core/parameter-test.cpp
  core/svf-test.cpp
  core/measurement-stimulus-test.cpp
  core/measurement-response-test.cpp
  core/measurement-distortion-test.cpp
  core/measurement-stability-test.cpp
  core/measurement-report-test.cpp
  core/delay-line-test.cpp
  core/bounded-delay-line-test.cpp
  core/metering-frame-ring-test.cpp
  core/metering-k-weighting-test.cpp
  core/metering-short-term-loudness-test.cpp
  core/lfo-test.cpp
  core/modulated-delay-test.cpp
  core/modulated-delay-us2-test.cpp
  core/modulated-delay-wowflutter-test.cpp
  # Task 4 (bounded lo-fi delay): the templated, bounded, heap-free effect —
  # float clean-path numerical identity vs a committed golden, the no-alloc
  # invariant, and compile+prepare of the int16 / default policies.
  core/modulated-delay-bounded-test.cpp
  # Task 5 (bounded lo-fi delay): the lo-fi layer — internal-rate (decimated)
  # whole-wet-loop processing (kLofiRate) + in-feedback-loop bit-crush
  # (kLofiBits) as two live params. D-scales the realizable max delay, keeps the
  # clean D=1/B=16 wet path full-resolution (RMS vs the float policy), tape-speed
  # reinterprets on a live D change, and level-preserving crush at low B.
  core/modulated-delay-lofi-test.cpp
  core/no-allocation-test.cpp
  core/workbench-settings-test.cpp
  # The SourceConfig serde seam is JUCE-free (std::string only), so its TU links
  # into this JUCE-free test target directly (contracts/source-config.md).
  "${CMAKE_SOURCE_DIR}/adapters/workbench/workbench-settings.cpp"
  support/allocation-sentinel.cpp
  # ---------------------------------------------------------------------------
  # Waveshaper test suites (waveshapers feature): the six suites below are the
  # actual authored set (T007/T008 wrapper+harmonics, T012 shapes, T019
  # antiderivatives, T015 LUT, T018 ADAA).
  # ---------------------------------------------------------------------------
  core/waveshaper-test.cpp
  core/waveshaper-harmonics-test.cpp
  core/waveshaper-shapes-test.cpp
  core/waveshaper-antiderivatives-test.cpp
  core/waveshaper-lut-test.cpp
  core/waveshaper-adaa-test.cpp
  # ---------------------------------------------------------------------------
  # Saturation test suites (saturation feature): appended by their authoring
  # tasks (T007 core, T011 voicings, T014 effect, T008 harmonics, T017
  # aliasing). Each task adds its own core/saturation-*-test.cpp line below.
  # ---------------------------------------------------------------------------
  core/saturation-core-test.cpp
  core/saturation-harmonics-test.cpp
  core/saturation-voicings-test.cpp
  core/saturation-effect-test.cpp
  core/saturation-effect-rt-test.cpp
  core/saturation-aliasing-test.cpp
  # ---------------------------------------------------------------------------
  # Oversampling primitive test suites (oversampling feature): appended by their
  # authoring tasks. T007 transparency, T008 aliasing (+ T012 response, T015
  # latency added by their tasks).
  # ---------------------------------------------------------------------------
  core/oversampler-transparency-test.cpp
  core/oversampler-aliasing-test.cpp
  core/oversampler-response-test.cpp
  core/oversampler-latency-test.cpp
  # ---------------------------------------------------------------------------
  # harmonic-analysis feature: host-only analysis engine suites (host/analysis/).
  # T003 FFT (windowed radix-2 tone reconstruction; non-pow2 rejection; FR-009/026).
  # T005 window (default Blackman-Harris; Hann/flat-top selectable; FR-025).
  # T008 spectrum (full harmonic magnitude+phase; out-of-band/sub-floor NaN; FR-001/008).
  # T010 thdn (THD+N residual method + noise-floor/SNR; no-fundamental NaN; FR-002/008).
  # T012 goertzel parity (retained exact known-bin Goertzel path; FR-007/010).
  # T014 imd (twin-tone SMPTE+CCIF difference/sum products; FR-003, US2).
  # T016 alias-sweep (inharmonic-energy-vs-frequency sweep; FR-004, US2).
  # T018 drive-series (drive->THD + drive->per-harmonic curves; FR-005, US3).
  # ---------------------------------------------------------------------------
  core/analysis-fft-test.cpp
  core/analysis-window-test.cpp
  core/analysis-spectrum-test.cpp
  core/analysis-thdn-test.cpp
  core/analysis-goertzel-parity-test.cpp
  core/analysis-imd-test.cpp
  core/analysis-alias-sweep-test.cpp
  core/analysis-drive-series-test.cpp
  # T025 capture-probe (portable-core lock-free SPSC RT capture ring;
  # overrun/underrun observable; FR-011/012/013, US5). The ONLY audio-path unit
  # in this feature -- lives in core/primitives/analysis/capture-probe.h.
  core/capture-probe-test.cpp
  # T028 live-vs-offline parity (the ONE-ENGINE guarantee; FR-014/015, SC-005,
  # US5): asserts a metric measured live (through the RT capture probe,
  # drained + analyzed by the shared host/analysis/live-readout.h) equals the
  # same metric measured offline (the engine called directly) within a named
  # tolerance. T029 lands the shared LiveReadout that makes this GREEN.
  core/analysis-live-offline-parity-test.cpp
  # ---------------------------------------------------------------------------
  # Envelope-follower primitive test suites (envelope-followers feature):
  # appended by their authoring tasks. T009 interface/peak, T010 ballistics
  # timing, T015 rms, T022 peak-hold, T025 db-domain, plus the low-sample-rate
  # characterization split out of the ballistics suite for the file-size budget
  # (FR-022) — six files total.
  # ---------------------------------------------------------------------------
  core/envelope-follower-test.cpp
  core/envelope-follower-ballistics-test.cpp
  core/envelope-follower-lowfs-test.cpp
  core/envelope-follower-rms-test.cpp
  core/envelope-follower-hold-test.cpp
  core/envelope-follower-db-test.cpp
  # ---------------------------------------------------------------------------
  # Compressor test suites (compressors feature): T006–T013 authoring tasks.
  # T006 setup: stubs to keep build green during development.
  # ---------------------------------------------------------------------------
  core/gain-computer-test.cpp
  core/compressor-test.cpp
  core/compressor-topology-test.cpp
  core/compressor-sidechain-test.cpp
  core/compressor-lookahead-test.cpp
  core/compressor-makeup-link-test.cpp
  core/compressor-effect-test.cpp
  core/compressor-no-allocation-test.cpp
  # ---------------------------------------------------------------------------
  # Program-dependent-saturation test suites (program-dependent-saturation
  # feature): T006 registration; story tasks fill assertions.
  # ---------------------------------------------------------------------------
  core/dynamics-modulator-test.cpp
  core/program-dependent-saturation-orthogonality-test.cpp
  core/program-dependent-saturation-test.cpp
  core/program-dependent-saturation-matrix-test.cpp
  core/program-dependent-saturation-topology-test.cpp
  core/program-dependent-saturation-presets-test.cpp
  core/program-dependent-saturation-sidechain-test.cpp
  core/program-dependent-saturation-effect-test.cpp
  # T037 -- the ProgramDependentSaturationEffect::process() no-allocation
  # invariant (SC-013), split out of no-allocation-test.cpp for the module
  # budget (mirrors compressor-no-allocation-test.cpp).
  core/program-dependent-saturation-no-allocation-test.cpp
  # T038 -- SC-014 numerical-safety battery (no NaN/Inf + bounded output for
  # pathological stimuli x configs; modulated params stay in SaturationCore's
  # valid range via the FR-010 clamps).
  core/program-dependent-saturation-safety-test.cpp
  # Review round 2 -- compile-time guard that the compressor and PDS effect
  # headers coexist in one TU (no acfx-scope enum redefinition, e.g. Detection).
  core/pds-compressor-coexist-test.cpp
  # ---------------------------------------------------------------------------
  # Tape-dynamics test suites (tape-dynamics feature): T003 registration;
  # story tasks fill assertions.
  # ---------------------------------------------------------------------------
  core/hysteresis-test.cpp
  # T006-T009 solver/guard suites, split out of hysteresis-test.cpp to stay
  # under the Constitution VII per-file line budget (shares
  # hysteresis-test-support.h's friend accessor + helpers).
  core/hysteresis-solver-test.cpp
  core/tape-dynamics-effect-test.cpp
  core/tape-dynamics-alias-test.cpp
  # T015 focused suite: TapeDynamicsCore<Factor> composed OS+JA signal path
  # (finite output, drive nonlinearity, mix/bypass, JA loop memory, reset
  # determinism). Kept separate from tape-dynamics-effect-test.cpp's T017
  # placeholder.
  core/tape-dynamics-core-test.cpp
  # T019 -- solver-selection agreement + convergence-under-oversampling
  # (US3, SC-002, contract C4), exercised through TapeDynamicsCore<Factor> so
  # the OVERSAMPLED integrator dt is genuinely on the test's axis.
  core/tape-dynamics-solver-test.cpp
  # T021 -- US4/SC-003/FR-012 emergent-compression acceptance: monotonic
  # compressive level curve + DRR-rises-with-drive at trim OFF, plus a
  # compile-time guard that no compression/ratio/threshold parameter exists.
  # Split out of tape-dynamics-effect-test.cpp to stay under the per-file
  # line budget.
  core/tape-dynamics-compression-test.cpp
  # T023 -- the TapeDynamicsEffect::process() no-allocation / RT-safety
  # invariant (US5, SC-007), split out per Constitution VII (mirrors
  # compressor-no-allocation-test.cpp / program-dependent-saturation-
  # no-allocation-test.cpp).
  core/tape-dynamics-no-allocation-test.cpp
  # T027 -- US6/contract E7 trim acceptance suite: trim-disabled bit-exact
  # (core AND effect black-box), trim-enabled gain reduction scaling with
  # trim.amount, and attack/release ballistics timing. New file (T026's
  # tape-dynamics-core-test.cpp addition is one focused check, not the full
  # suite) to stay under the per-file line budget.
  core/tape-dynamics-trim-test.cpp
  # ---------------------------------------------------------------------------
  # Component-abstractions test suites (component-abstractions feature): T002
  # registration; story tasks fill assertions.
  # ---------------------------------------------------------------------------
  core/circuit-components-test.cpp
  core/circuit-netlist-test.cpp
  core/circuit-solver-test.cpp
  # ---------------------------------------------------------------------------
  # Passive-tone-stacks test suites (passive-tone-stacks feature): registered
  # per phase as each file lands. Tier-1 (no solver): taper + builder topology.
  # Tier-2 (lab AC solver): FMV/Baxandall analytic match.
  # ---------------------------------------------------------------------------
  core/tone-stack-taper-test.cpp
  core/tone-stack-builder-test.cpp
  core/tone-stack-ac-test.cpp
  # ---------------------------------------------------------------------------
  # Diode-clippers test suites (diode-clippers feature): T002 registration;
  # story tasks fill assertions. Tier-1 (no solver): builder topology / counts /
  # frozen vocabulary. Tier-2 (lab transient solver): RC recurrence + DC-limit
  # oracle + assembled invariants + non-convergence.
  # ---------------------------------------------------------------------------
  core/diode-clipper-builder-test.cpp
  core/diode-clipper-transient-test.cpp
  # US3 assembled-clipper invariants, split from diode-clipper-transient-test.cpp
  # to stay under the Constitution VII per-file line budget (shared drive/oracle
  # rig in core/diode-clipper-test-support.h).
  core/diode-clipper-invariants-test.cpp
  # ---------------------------------------------------------------------------
  # Opamp-stages test suites (opamp-stages feature): T002 registration; story
  # tasks fill assertions. Tier-1 (no solver): builder topology / counts / frozen
  # vocabulary. Tier-2 (lab nullor MNA augmentation): circuit validations.
  # ---------------------------------------------------------------------------
  core/opamp-stage-builder-test.cpp
  core/opamp-stage-solve-test.cpp
  # US3 assembled-stage invariants, split from opamp-stage-solve-test.cpp to
  # stay under the Constitution VII per-file line budget (shared sine-drive /
  # DC-settle / energy rig in core/opamp-stage-test-support.h).
  core/opamp-stage-invariants-test.cpp
  # ---------------------------------------------------------------------------
  # NUCLEO-F446RE adapter support library test suites
  # (nucleo-f446-adapter feature). Sample-format contract (FR-038, FR-038a,
  # FR-028, FR-028a); its SF4 no-allocation cases live in a sibling file, split
  # out for the per-file line budget as the compressor and PDS suites are. Each
  # nucleo test source is added to this list by the task that authors it.
  # ---------------------------------------------------------------------------
  core/nucleo-sample-format-test.cpp
  core/nucleo-sample-format-no-allocation-test.cpp
  core/nucleo-packed24-test.cpp
  core/nucleo-rate-select-test.cpp
  # T010 (US2, FR-006): RED test for the rate-change latch exactly-once
  # consumption lifecycle. The SET callback (producer) requests a rate change;
  # the poll-loop service step (consumer) must react exactly once, not
  # repeatedly. This is intentionally a failing test against the current code;
  # T011 implements the fix to make it pass.
  core/nucleo-rate-change-lifecycle-test.cpp
  # T017 (US3, FR-006): RED test for the format-change latch exactly-once
  # consumption lifecycle. The SET callback (producer) requests a format change;
  # the poll-loop service step (consumer) must react exactly once per change,
  # performing a single transport reset/re-prime. This is intentionally a failing
  # test with a deliberately-wrong stub; T018 implements the real fix.
  core/nucleo-format-transition-test.cpp
  core/nucleo-audio-ring-test.cpp
  core/nucleo-audio-ring-lifecycle-test.cpp
  core/nucleo-audio-ring-no-allocation-test.cpp
  core/nucleo-transport-stats-test.cpp
  core/nucleo-usb-out-path-test.cpp
  # The OUT path's multi-packet structures — serviceOutFifo()'s per-call read
  # bound and consumePacket()'s chunk loop — split into a sibling file for the
  # per-file line budget, as the sample-format suite is.
  core/nucleo-usb-out-service-test.cpp
  # T034: the effect prepare-parameter contract (FR-036/FR-036a/FR-036b, D28)
  # — kBlockFrames (48), never kMaxPacketFrames (49).
  core/nucleo-effect-prepare-test.cpp
  # T033: the fixed 48-frame block path (FR-030a, FR-036a, FR-037, FR-032) —
  # the CONSUMER side of the ring, driven with a fake effect so the
  # non-interleaved/in-place presentation and the packet-size decoupling are
  # both checkable on the host.
  core/nucleo-dsp-block-path-test.cpp
  # T036: the DWT CYCCNT block timer (FR-034, research R6) — cycles-to-micros
  # conversion, worstBlockMicros as a MAXIMUM, the 2^32 wrap, and the timer
  # wired into the real block path via a duck-typed ClockSource.
  core/nucleo-block-timer-test.cpp
  # T037: fail-loud guard on a DEAD DWT timing source (FR-034b, I-TS4) — FL1
  # is the POSITIVE CONTROL proving the stuck-at-zero detector actually fires.
  core/nucleo-block-timer-fail-loud-test.cpp
  # T035: the polled IN path (device -> host) — the producer side of the
  # output ring: room-bounded pull size, FR-038a conversion end to end,
  # silence-on-underrun, and sink back-pressure retried without a silent drop.
  core/nucleo-usb-in-path-test.cpp
  # T019 (US3, FR-010): usb-out-path.h/usb-in-path.h become FORMAT-AWARE —
  # select the int16 or packed-24 converter by an explicit AudioFormat
  # parameter, defaulted to Pcm16 so every sibling OUT/IN suite above is
  # unchanged. This file is the Pcm24 coverage: byte accounting (maxPayload
  # Bytes/room math), decode/encode correctness, the T006 cold-drain guard
  # under Pcm24, a float->wire->float round trip per depth through both
  # paths together, and the no-allocation invariant on the new branch.
  core/nucleo-usb-format-aware-test.cpp
  # T047 (US7): the capture-only alt-setting state (FR-029, FR-029a, D22) —
  # `captureOnly` silence emission and `inputStarved`, kept mutually
  # exclusive from `outputUnderruns` (I-TS1a). Split into a sibling file
  # rather than growing nucleo-usb-in-path-test.cpp, as the OUT/sample-format
  # suites already do for the same per-file line budget reason.
  core/nucleo-usb-in-path-capture-only-test.cpp
  # T005 (US1, FR-007): RED test for the cold-drain startup defect — the IN path
  # must not starve on the first SOF-paced pull. This is intentionally a failing
  # test against the current code; T006 implements the fix to make it pass.
  core/nucleo-inpath-startup-test.cpp
  # T053-T056 (US10): USB bus lifecycle policy — suspend (FR-051) stops and
  # clears both rings, resume/bus-reset (FR-052/FR-053) re-prime both, the
  # alt-setting stream-open edge (FR-055, contract AR9) resets the ring the
  # OPENING interface feeds/drains, and every path leaves
  # AudioTransportStats byte-for-byte unchanged (FR-054).
  core/nucleo-lifecycle-policy-test.cpp
  core/nucleo-lifecycle-integration-test.cpp
  # T058 (US9): the main-loop CDC diagnostic serializer (FR-033a, FR-033c,
  # FR-033d, SC-004, research R7) — the pure key=value line formatter the
  # firmware-side diagnostic-service.h writes to CDC. Host-testable: no
  # TinyUSB, no CMSIS.
  core/nucleo-diagnostic-serializer-test.cpp
  # US6 (parameters over USB MIDI): the live-parameter seam. T039 the parameter
  # shadow (PS1-PS6: bounded, last-write-wins, no eviction, exactly-once flush),
  # T040 the CC->index map (MC1-MC3: workbench convention CC74->0, CC71->1),
  # T041 the duck-typed parameter-source seam (PSRC1/2/4/5: two source kinds,
  # dead-band, composable last-write-wins, application only via flush).
  core/nucleo-parameter-shadow-test.cpp
  core/nucleo-midi-cc-map-test.cpp
  core/nucleo-parameter-source-test.cpp
  # T066: FR-046a/FR-046b no-allocation / no-lock assertion over the composed
  # audio-path region (payload truncation, conversion, ring access, the
  # parameter dirty-flag walk, process()) — closes the dynamic-coverage gap on
  # the dirty-flag walk (previously noexcept-only, PS6) and adds a
  # file-scoped positive control (TASK-27).
  core/nucleo-fr046a-region-no-alloc-test.cpp
  # ---------------------------------------------------------------------------
  # Lo-Fi primitive test suites (lo-fi feature)
  # ---------------------------------------------------------------------------
  core/lofi-bit-crush-test.cpp
  core/lofi-decimator-test.cpp
  # ---------------------------------------------------------------------------
  # Modified Nodal Analysis (MNA) primitive test suites
  # ---------------------------------------------------------------------------
  core/mna-system-test.cpp
  core/mna-assembler-test.cpp
  core/mna-assembler-companions-test.cpp
  core/mna-assembler-rtsafety-test.cpp
  core/mna-invariants-test.cpp
  core/mna-equivalence-test.cpp
  # ---------------------------------------------------------------------------
  # Newton-Raphson iteration primitive test suites (newton-iteration feature)
  # ---------------------------------------------------------------------------
  core/newton-solver-test.cpp
  core/newton-composition-test.cpp
  core/newton-rtsafety-test.cpp
  core/newton-closed-form-test.cpp
  core/newton-invariants-test.cpp
  core/newton-equivalence-test.cpp
  core/newton-nofallback-test.cpp
  core/newton-global-step-test.cpp
  core/newton-plan-drift-test.cpp
  # ---------------------------------------------------------------------------
  # Implicit-integration primitive test suites (implicit-integration feature)
  # ---------------------------------------------------------------------------
  core/integration-integrator-test.cpp
  # RT-safety (T017), no-fallback/rule-fidelity (T019), and plan-drift/
  # accessor guard cases split from integration-integrator-test.cpp to stay
  # under the Constitution VII per-file line budget.
  core/integration-rtsafety-test.cpp
  core/integration-nofallback-test.cpp
  core/integration-guards-test.cpp
  core/integration-closed-form-test.cpp
  core/integration-convergence-order-test.cpp
  core/integration-invariants-test.cpp
  core/integration-composition-test.cpp
  core/integration-equivalence-test.cpp
  # ---------------------------------------------------------------------------
  # WDF primitive test suites (wdf-primitives feature): T002 registration;
  # story tasks fill assertions.
  # ---------------------------------------------------------------------------
  core/wdf-port-interface-test.cpp
  core/wdf-resistor-test.cpp
  core/wdf-reactive-test.cpp
  core/wdf-sources-test.cpp
  core/wdf-terminations-test.cpp
  core/wdf-rt-safety-test.cpp
  core/wdf-passivity-test.cpp
  # The netlist solvers refuse a diode with a non-default recombination term or series
  # resistance (they model the Shockley law only; operator, 2026-12-16).
  core/diode-shockley-only-test.cpp
)

# tests/ as an include root so test files write #include "support/...".
target_include_directories(acfx_core_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# adapters/workbench on the include path so the serde test (and its TU) resolve
# #include "workbench-settings.h".
target_include_directories(acfx_core_tests PRIVATE "${CMAKE_SOURCE_DIR}/adapters/workbench")
target_link_libraries(acfx_core_tests PRIVATE acfx_core acfx_host acfx_analysis acfx_nucleo_support doctest::doctest)
# acfx_nucleo_support wires the host coverage seam (FR-049). Each core/nucleo-*-test.cpp
# source is added to the list above by the task that authors it, so this link deliberately
# stands ahead of any such entry: it is the platform, not the sources.
target_compile_features(acfx_core_tests PRIVATE cxx_std_20)
# Absolute path to the committed golden vector for the ModulatedDelayEffect
# numerical-identity test (Task 4), independent of the ctest working directory.
target_compile_definitions(acfx_core_tests PRIVATE
  "ACFX_MODULATED_DELAY_GOLDEN=\"${CMAKE_CURRENT_SOURCE_DIR}/core/golden/modulated-delay-default.txt\"")

# Per-test-case ctest registration when doctest ships its CMake helper; otherwise
# register the whole binary as a single test (still satisfies the test preset).
acfx_register_doctests(acfx_core_tests)

# The A-type encoder C++ lab's own test executable (tests/a-type-encoder-tests.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder-tests.cmake")

# The atype CLI's tests (tests/adapters/cli/atype-cli-tests.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/adapters/cli/atype-cli-tests.cmake")

# The A-type encoder plugin's tests (tests/adapters/plugin/a-type-encoder-plugin-tests.cmake), when
# the desktop (JUCE) adapters are configured too.
if(ACFX_BUILD_DESKTOP)
  include("${CMAKE_CURRENT_SOURCE_DIR}/adapters/plugin/a-type-encoder-plugin-tests.cmake")
endif()

# Task 9 review I2: ACFX_A_TYPE_ENCODER_MEASURED_FLAGS only where the identity helper was called
# (tests/cmake/check-a-type-encoder-measured-flags-targets.cmake), read from compile_commands.json.
# On a host that can be a measured build, outside Debug, with CMake 3.27 or later, the shipping
# targets configured here must have it. Only the Makefile and Ninja generators write
# compile_commands.json.
if(CMAKE_EXPORT_COMPILE_COMMANDS AND CMAKE_GENERATOR MATCHES "Makefiles|Ninja")
  set(_measured_required "")
  acfx_a_type_encoder_measurable_host(_measured_host)
  if(_measured_host AND NOT CMAKE_VERSION VERSION_LESS 3.27 AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
    if(TARGET atype)
      list(APPEND _measured_required atype)
    endif()
    if(TARGET acfx_plugin_a_type_encoder)
      list(APPEND _measured_required acfx_plugin_a_type_encoder)
    endif()
  endif()
  add_test(NAME a_type_encoder_measured_flags_targets
    COMMAND "${CMAKE_COMMAND}"
            "-DCOMPILE_COMMANDS=${CMAKE_BINARY_DIR}/compile_commands.json"
            "-DBUILD_TARGETS=${CMAKE_BINARY_DIR}/a-type-encoder-build-targets.txt"
            "-DREQUIRED_TARGETS=${_measured_required}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check-a-type-encoder-measured-flags-targets.cmake")
endif()
