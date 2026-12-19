# SPDX-License-Identifier: GPL-3.0-or-later
# The "acfx A-Type Encoder" plugin's tests (core effect plan
# docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 9). Included from
# tests/CMakeLists.txt when the desktop (JUCE) adapters are configured with the tests
# (cmake --preset desktop -DACFX_BUILD_TESTS=ON). Local only (operator, 2026-12-18): no CI job.
#
# The test links the plugin's shared-code target (acfx_plugin_a_type_encoder), as JUCE's own VST3
# and CLAP wrapper targets do: the shared code's include directories re-exported, its library
# linked. JUCE's modules are compiled once, in the shared code. The test's own translation units
# do not get the measured flags, nor ACFX_A_TYPE_ENCODER_MEASURED_FLAGS (the shared code keeps it
# to itself), and never construct the effect: the effect they read is the plugin's.
#
# The effect's own output, to compare the plugin's with, comes from a small library compiled as
# the shared code is (the measured flags, one helper call), so the two compile the effect alike.

add_library(acfx_a_type_encoder_plugin_test_reference STATIC
  adapters/plugin/a-type-encoder-plugin-test-reference.cpp)
target_link_libraries(acfx_a_type_encoder_plugin_test_reference PRIVATE acfx_core)
target_compile_features(acfx_a_type_encoder_plugin_test_reference PRIVATE cxx_std_20)
acfx_use_a_type_encoder_measured_flags(acfx_a_type_encoder_plugin_test_reference)

add_executable(acfx_a_type_encoder_plugin_tests
  adapters/plugin/plugin-test-main.cpp
  adapters/plugin/a-type-encoder-plugin-test.cpp
  adapters/plugin/a-type-encoder-plugin-host-parameters-test.cpp
  adapters/plugin/a-type-encoder-plugin-state-test.cpp
  adapters/plugin/a-type-encoder-plugin-editor-test.cpp
  adapters/plugin/a-type-encoder-plugin-editor-interaction-test.cpp
  adapters/plugin/a-type-encoder-panel-logic-test.cpp
  adapters/plugin/a-type-encoder-plugin-level-match-test.cpp
  adapters/plugin/a-type-encoder-plugin-build-label-test.cpp
  adapters/plugin/a-type-encoder-plugin-band-lamps-test.cpp
  adapters/plugin/plugin-typed-text-test.cpp
)
target_include_directories(acfx_a_type_encoder_plugin_tests PRIVATE
  "${CMAKE_SOURCE_DIR}/adapters/plugin"
  "${CMAKE_CURRENT_SOURCE_DIR}/adapters/plugin"
  $<TARGET_PROPERTY:acfx_plugin_a_type_encoder,INCLUDE_DIRECTORIES>)
target_link_libraries(acfx_a_type_encoder_plugin_tests PRIVATE
  acfx_plugin_a_type_encoder acfx_a_type_encoder_plugin_test_reference doctest::doctest)
target_compile_features(acfx_a_type_encoder_plugin_tests PRIVATE cxx_std_20)
# The panel test's snapshots (a-type-encoder-panel-*.png, for review, not compared) go to the build's
# tests directory (plugin panel plan Task 7).
target_compile_definitions(acfx_a_type_encoder_plugin_tests PRIVATE
  "ACFX_PANEL_SNAPSHOT_DIR=\"${CMAKE_CURRENT_BINARY_DIR}\"")
# plugin-processor.h names the effect through the definitions the shared code gets (which it does
# not re-export).
_acfx_inject_effect(acfx_a_type_encoder_plugin_tests acfx::ATypeEncoderEffect
  effects/a-type-encoder/a-type-encoder-effect.h)
# And the editor the shared code opens (its EDITOR_TYPE / EDITOR_HEADER, also not re-exported):
# the editor test includes it as the shared code does.
_acfx_inject_editor(acfx_a_type_encoder_plugin_tests acfx::plugin::ATypeEncoderEditor
  a-type-encoder/a-type-encoder-editor.h)
# On a host that can be a measured build (Linux x86-64, GCC or Clang, 64-bit), with CMake 3.27 or
# later and outside Debug, the plugin's effect must have a measured build's identity (which one,
# the test reads from the effect: the identity the shared code was compiled with).
acfx_a_type_encoder_measurable_host(_plugin_measurable_host)
if(_plugin_measurable_host AND NOT CMAKE_VERSION VERSION_LESS 3.27)
  target_compile_definitions(acfx_a_type_encoder_plugin_tests PRIVATE
    "ACFX_PLUGIN_EXPECT_IDENTITY=$<IF:$<CONFIG:Debug>,0,1>")
else()
  target_compile_definitions(acfx_a_type_encoder_plugin_tests PRIVATE ACFX_PLUGIN_EXPECT_IDENTITY=0)
endif()

acfx_register_doctests(acfx_a_type_encoder_plugin_tests)

# The three plugins' VST3 and CLAP modules hold no checkout path (Task 9 review; the modules must
# be built first: the desktop build of all plugins).
set(_plugin_modules "")
foreach(_plugin acfx_plugin acfx_plugin_delay acfx_plugin_a_type_encoder)
  list(APPEND _plugin_modules "$<TARGET_FILE:${_plugin}_VST3>" "$<TARGET_FILE:${_plugin}_CLAP>")
endforeach()
add_test(NAME plugin_modules_hold_no_checkout_path
  COMMAND "${CMAKE_COMMAND}" "-DCHECKOUT=${CMAKE_SOURCE_DIR}" "-DBINARIES=${_plugin_modules}"
          -P "${CMAKE_SOURCE_DIR}/tests/cmake/check-no-checkout-path.cmake")

# The SVF and Modulated Delay plugins' own tests (Task 9 re-review minor 5): the shared adapter's
# typed-text reading, against each plugin's shared code, linked as the A-type test links its own;
# and that each still opens the harmonic readout editor (plugin panel plan Task 4).
foreach(_plugin acfx_plugin acfx_plugin_delay)
  add_executable(${_plugin}_tests
    adapters/plugin/plugin-test-main.cpp
    adapters/plugin/plugin-typed-text-test.cpp
    adapters/plugin/plugin-harmonic-readout-editor-test.cpp)
  target_include_directories(${_plugin}_tests PRIVATE
    "${CMAKE_SOURCE_DIR}/adapters/plugin"
    $<TARGET_PROPERTY:${_plugin},INCLUDE_DIRECTORIES>)
  target_link_libraries(${_plugin}_tests PRIVATE ${_plugin} doctest::doctest)
  target_compile_features(${_plugin}_tests PRIVATE cxx_std_20)
  acfx_register_doctests(${_plugin}_tests "${_plugin}: ")
endforeach()
