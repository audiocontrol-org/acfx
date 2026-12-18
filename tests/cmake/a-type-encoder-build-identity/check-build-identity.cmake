# SPDX-License-Identifier: GPL-3.0-or-later
# ============================================================================
# THE acfx COMMANDMENTS (repeated by design): commit & push early/often; ZERO git
# hooks ever; descriptive names, never numeric/ordinal prefixes (datestamps OK).
# ============================================================================
#
# cmake -P check-build-identity.cmake: checks the A-type encoder build identity's detection
# (cmake/acfx-a-type-encoder-build.cmake with
# core/primitives/a-type-encoder/a-type-encoder-build-identity.h) on the probe project beside
# this script. Configures it once per configuration (Debug, RelWithDebInfo, Release) with
# GENERATOR and CXX_COMPILER, and once more with Ninja Multi-Config when MULTI_CONFIG_MAKE_PROGRAM
# names ninja, builds each case alone, and prints one line per case and configuration: the
# identity derived, or "rejected" for a compile refused. Fails if any differs from the case's
# expectation (Debug: always none).
#   -DACFX_SOURCE_DIR=<checkout> -DWORK_DIR=<scratch> -DGENERATOR=<name> -DCXX_COMPILER=<path>
#   [-DMAKE_PROGRAM=<path>] [-DMULTI_CONFIG_MAKE_PROGRAM=<ninja>]
foreach(_required ACFX_SOURCE_DIR WORK_DIR GENERATOR CXX_COMPILER)
  if(NOT DEFINED ${_required})
    message(FATAL_ERROR "check-build-identity.cmake needs -D${_required}=...")
  endif()
endforeach()

set(_probe "${CMAKE_CURRENT_LIST_DIR}")
set(_configs Debug RelWithDebInfo Release)
set(_failures 0)
file(REMOVE_RECURSE "${WORK_DIR}")

function(configure_probe dir generator make_program)
  set(_args -S "${_probe}" -B "${dir}" -G "${generator}" "-DCMAKE_CXX_COMPILER=${CXX_COMPILER}"
            "-DACFX_SOURCE_DIR=${ACFX_SOURCE_DIR}" ${ARGN})
  if(make_program)
    list(APPEND _args "-DCMAKE_MAKE_PROGRAM=${make_program}")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" ${_args} RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "configuring the probe (${dir}) failed:\n${_out}\n${_err}")
  endif()
endfunction()

# check_cases(<build dir> <config> <label>)
function(check_cases dir config label)
  file(READ "${dir}/probe-cases.txt" _cases)
  foreach(_entry IN LISTS _cases)
    string(FIND "${_entry}" "=" _at)
    string(SUBSTRING "${_entry}" 0 ${_at} _case)
    math(EXPR _from "${_at} + 1")
    string(SUBSTRING "${_entry}" ${_from} -1 _expected)
    if(_expected MATCHES "^\\$<IF:\\$<CONFIG:Release>,([a-z0-9_]+),([a-z0-9_]+)>$")
      if(config STREQUAL "Release")
        set(_expected "${CMAKE_MATCH_1}")
      else()
        set(_expected "${CMAKE_MATCH_2}")
      endif()
    endif()
    if(config STREQUAL "Debug" AND NOT _expected STREQUAL "rejected")
      set(_expected none)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${dir}" --config ${config} --target ${_case}
                    RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
    set(_log "${_out}${_err}")
    if(_log MATCHES "acfx-build-identity ${_case} = ([a-z0-9_]+)")
      set(_derived "${CMAKE_MATCH_1}")
    elseif(NOT _rc EQUAL 0)
      set(_derived rejected)
    else()
      set(_derived "(no report)")
    endif()
    if(_expected STREQUAL "rejected")
      set(_ok FALSE)
      if(NOT _rc EQUAL 0 AND _log MATCHES "is derived in a-type-encoder-build-identity.h")
        set(_ok TRUE)
        set(_derived rejected)
      endif()
    else()
      set(_ok FALSE)
      if(_rc EQUAL 0 AND _derived STREQUAL _expected)
        set(_ok TRUE)
      endif()
    endif()
    if(_ok)
      message(STATUS "pass  ${label} ${config} ${_case}: ${_derived}")
    else()
      message(STATUS "FAIL  ${label} ${config} ${_case}: derived ${_derived}, expected ${_expected}\n${_log}")
      math(EXPR _failures "${_failures} + 1")
    endif()
  endforeach()
  set(_failures ${_failures} PARENT_SCOPE)
endfunction()

foreach(_config IN LISTS _configs)
  set(_dir "${WORK_DIR}/single-${_config}")
  configure_probe("${_dir}" "${GENERATOR}" "${MAKE_PROGRAM}" "-DCMAKE_BUILD_TYPE=${_config}")
  check_cases("${_dir}" ${_config} single-config)
endforeach()

if(MULTI_CONFIG_MAKE_PROGRAM)
  set(_dir "${WORK_DIR}/multi-config")
  configure_probe("${_dir}" "Ninja Multi-Config" "${MULTI_CONFIG_MAKE_PROGRAM}"
)
  foreach(_config IN LISTS _configs)
    check_cases("${_dir}" ${_config} multi-config)
  endforeach()
else()
  message(STATUS "skip  multi-config: no ninja given (MULTI_CONFIG_MAKE_PROGRAM)")
endif()

# A second helper call on one target: the configure must fail, naming the second call.
foreach(_variant use_then_set use_twice set_twice)
  execute_process(COMMAND "${CMAKE_COMMAND}" -S "${_probe}" -B "${WORK_DIR}/double-call-${_variant}" -G "${GENERATOR}"
                          "-DCMAKE_CXX_COMPILER=${CXX_COMPILER}" "-DACFX_SOURCE_DIR=${ACFX_SOURCE_DIR}"
                          "-DACFX_PROBE_DOUBLE_CALL=${_variant}" "-DCMAKE_BUILD_TYPE=Release"
                          "$<$<BOOL:${MAKE_PROGRAM}>:-DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}>"
                  RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _rc EQUAL 0 AND "${_out}${_err}" MATCHES "called twice")
    message(STATUS "pass  double-call ${_variant}: configure refused")
  else()
    message(STATUS "FAIL  double-call ${_variant}: configure ${_rc}, expected a refusal\n${_out}${_err}")
    math(EXPR _failures "${_failures} + 1")
  endif()
endforeach()

if(_failures GREATER 0)
  message(FATAL_ERROR "${_failures} build identity case(s) differ from their expectation")
endif()
message(STATUS "every build identity case as expected")
