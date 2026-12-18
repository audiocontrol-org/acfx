# SPDX-License-Identifier: GPL-3.0-or-later
# check-a-type-encoder-measured-flags-targets.cmake (core effect plan Task 9 review I2): run as
#   cmake -DCOMPILE_COMMANDS=<build>/compile_commands.json -DBUILD_TARGETS=<build>/a-type-encoder-build-targets.txt
#         [-DREQUIRED_TARGETS=<target>;...] -P check-a-type-encoder-measured-flags-targets.cmake
# Fails when a translation unit of a target that did not call acfx_set_a_type_encoder_build (or
# acfx_use_a_type_encoder_measured_flags) compiles with ACFX_A_TYPE_ENCODER_MEASURED_FLAGS (a
# definition leaked through a dependency's interface, as JUCE re-exports a plugin's), or when a
# required target compiles none with it.

foreach(_input COMPILE_COMMANDS BUILD_TARGETS)
  if(NOT EXISTS "${${_input}}")
    message(FATAL_ERROR "${_input} (${${_input}}) does not exist")
  endif()
endforeach()
file(READ "${BUILD_TARGETS}" _allowed)
file(READ "${COMPILE_COMMANDS}" _json)
string(REPLACE ";" "<semicolon>" _json "${_json}")
string(REGEX MATCHALL "\"(command|output)\": \"[^\n]*" _fields "${_json}")

set(_command "")
set(_leaks "")
set(_seen "")
foreach(_field IN LISTS _fields)
  if(_field MATCHES "^\"command\"")
    set(_command "${_field}")
    continue()
  endif()
  if(NOT _command MATCHES "-DACFX_A_TYPE_ENCODER_MEASURED_FLAGS")
    continue()
  endif()
  if(NOT _field MATCHES "CMakeFiles/([^/]+)\\.dir/")
    message(FATAL_ERROR "cannot read the target of ${_field}")
  endif()
  set(_target "${CMAKE_MATCH_1}")
  list(APPEND _seen "${_target}")
  if(NOT _target IN_LIST _allowed)
    list(APPEND _leaks "${_target}: ${_field}")
  endif()
endforeach()
list(REMOVE_DUPLICATES _seen)
message(STATUS "targets compiled with ACFX_A_TYPE_ENCODER_MEASURED_FLAGS: ${_seen}")
message(STATUS "targets that called the identity helper: ${_allowed}")
if(_leaks)
  list(JOIN _leaks "\n  " _text)
  message(FATAL_ERROR "ACFX_A_TYPE_ENCODER_MEASURED_FLAGS reaches targets that did not call the helper:\n  ${_text}")
endif()
foreach(_required IN LISTS REQUIRED_TARGETS)
  if(NOT _required IN_LIST _seen)
    message(FATAL_ERROR "${_required} compiles nothing with ACFX_A_TYPE_ENCODER_MEASURED_FLAGS")
  endif()
endforeach()
