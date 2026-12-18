# SPDX-License-Identifier: GPL-3.0-or-later
# The atype CLI's tests (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
# Task 8; design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10). They run
# the built `atype` executable on WAV files they write themselves, and compare its output with the
# effect's own, run in-process. Included from tests/CMakeLists.txt.
#
# Build flags: the same as atype's (acfx_use_a_type_encoder_measured_flags: -O3
# -ffp-contract=fast), so the effect compiled here is the code atype runs, bit for bit, and has the
# same build identity (its metadata's real-time fields are checked against this target's effect).

add_executable(acfx_atype_cli_tests
  core/test-main.cpp
  adapters/cli/atype-cli-encode-test.cpp
  adapters/cli/atype-cli-parameters-test.cpp
  adapters/cli/atype-cli-metadata-test.cpp
  adapters/cli/atype-cli-errors-test.cpp
  adapters/cli/atype-cli-outputs-test.cpp
  adapters/cli/atype-cli-output-paths-test.cpp
  adapters/cli/atype-cli-commit-test.cpp
  adapters/cli/atype-cli-signals-test.cpp
  # Unit-tested directly (re-review minor 3): how the outputs are committed together.
  "${CMAKE_SOURCE_DIR}/adapters/cli/atype-output-file.cpp"
  adapters/cli/atype-cli-failure-test.cpp
)
target_include_directories(acfx_atype_cli_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/adapters/cli")
target_link_libraries(acfx_atype_cli_tests PRIVATE acfx_core doctest::doctest nlohmann_json::nlohmann_json)
target_compile_features(acfx_atype_cli_tests PRIVATE cxx_std_20)
acfx_use_a_type_encoder_measured_flags(acfx_atype_cli_tests)
target_compile_definitions(acfx_atype_cli_tests PRIVATE
  "ACFX_ATYPE_EXECUTABLE=\"$<TARGET_FILE:atype>\""
  "ACFX_ATYPE_FORCED_FAILURE_EXECUTABLE=\"$<TARGET_FILE:atype_forced_failure>\""
  "ACFX_ATYPE_TEST_WORK_DIR=\"${CMAKE_CURRENT_BINARY_DIR}/atype-cli-test-work\"")
# Review I5: on a host that can be a measured build (Linux x86-64, GCC or Clang, 64-bit), with
# CMake 3.27 or later and outside Debug, atype must have a build identity and the measured flags.
acfx_a_type_encoder_measurable_host(_atype_measurable_host)
if(_atype_measurable_host AND NOT CMAKE_VERSION VERSION_LESS 3.27)
  target_compile_definitions(acfx_atype_cli_tests PRIVATE "ACFX_ATYPE_EXPECT_IDENTITY=$<IF:$<CONFIG:Debug>,0,1>")
else()
  target_compile_definitions(acfx_atype_cli_tests PRIVATE ACFX_ATYPE_EXPECT_IDENTITY=0)
endif()
add_dependencies(acfx_atype_cli_tests atype atype_forced_failure)

set(_doctest_module "${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake")
if(EXISTS "${_doctest_module}")
  include("${_doctest_module}")
  doctest_discover_tests(acfx_atype_cli_tests)
else()
  add_test(NAME acfx_atype_cli_tests COMMAND acfx_atype_cli_tests)
endif()
