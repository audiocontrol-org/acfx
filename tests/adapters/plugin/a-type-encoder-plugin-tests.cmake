# SPDX-License-Identifier: GPL-3.0-or-later
# The "acfx A-Type Encoder" plugin's tests (core effect plan
# docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 9). Included from
# tests/CMakeLists.txt when the desktop (JUCE) adapters are configured with the tests
# (cmake --preset desktop -DACFX_BUILD_TESTS=ON).
#
# The test links the plugin's shared-code target (acfx_plugin_a_type_encoder), as JUCE's own VST3
# and CLAP wrapper targets do: the shared code's include directories re-exported, its library
# linked. JUCE's modules are compiled once, in the shared code. This target does not get the
# measured flags: the build identity it checks is the one compiled into the shared code.

add_executable(acfx_a_type_encoder_plugin_tests
  adapters/plugin/plugin-test-main.cpp
  adapters/plugin/a-type-encoder-plugin-test.cpp
)
target_include_directories(acfx_a_type_encoder_plugin_tests PRIVATE
  "${CMAKE_SOURCE_DIR}/adapters/plugin"
  $<TARGET_PROPERTY:acfx_plugin_a_type_encoder,INCLUDE_DIRECTORIES>)
target_link_libraries(acfx_a_type_encoder_plugin_tests PRIVATE acfx_plugin_a_type_encoder doctest::doctest)
target_compile_features(acfx_a_type_encoder_plugin_tests PRIVATE cxx_std_20)
# plugin-processor.h names the effect through the same definitions the shared code gets.
_acfx_inject_effect(acfx_a_type_encoder_plugin_tests acfx::ATypeEncoderEffect
  effects/a-type-encoder/a-type-encoder-effect.h)
# On a host that can be a measured build (Linux x86-64, GCC or Clang, 64-bit), with CMake 3.27 or
# later and outside Debug, the plugin's effect must have the baseline build's identity.
acfx_a_type_encoder_measurable_host(_plugin_measurable_host)
if(_plugin_measurable_host AND NOT CMAKE_VERSION VERSION_LESS 3.27)
  target_compile_definitions(acfx_a_type_encoder_plugin_tests PRIVATE
    "ACFX_PLUGIN_EXPECT_IDENTITY=$<IF:$<CONFIG:Debug>,0,1>")
else()
  target_compile_definitions(acfx_a_type_encoder_plugin_tests PRIVATE ACFX_PLUGIN_EXPECT_IDENTITY=0)
endif()

set(_doctest_module "${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake")
if(EXISTS "${_doctest_module}")
  include("${_doctest_module}")
  doctest_discover_tests(acfx_a_type_encoder_plugin_tests)
else()
  add_test(NAME acfx_a_type_encoder_plugin_tests COMMAND acfx_a_type_encoder_plugin_tests)
endif()
