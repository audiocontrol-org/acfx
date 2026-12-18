# SPDX-License-Identifier: GPL-3.0-or-later
# ============================================================================
# THE acfx COMMANDMENTS (repeated by design): commit & push early/often; ZERO git
# hooks ever; descriptive names, never numeric/ordinal prefixes (datestamps OK).
# ============================================================================
#
# The A-type encoder's build identity (operator decisions "detect and use" and "only the measured
# flags", 2026-12-17; design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md
# §5).
#
#   acfx_use_a_type_encoder_measured_flags(<target>)
#     Compiles the target with the measured flags, -O3 -ffp-contract=fast (GCC and Clang), and
#     gives it its build identity (below). The release CLI and plugin (core effect plan Tasks 8
#     and 9) and the measurement targets call this.
#
#   acfx_set_a_type_encoder_build(<target>)
#     Call it once (a second call on a target is a configure error) on every target that compiles
#     the A-type encoder effect. It defines ACFX_A_TYPE_ENCODER_MEASURED_FLAGS only when all hold:
#     - GCC or Clang, not the Debug configuration, CMake 3.27 or later;
#     - the target's effective compile options (its own, its dependencies' interface options and
#       options added after the call, per configuration at generate time), reduced to the -O
#       levels, the -ffp-* options and the refused options (ACFX_A_TYPE_ENCODER_REFUSED_OPTION),
#       deduplicated, without -march=x86-64, -march=x86-64-v3 and -mtune=generic, are exactly
#       -O3 and -ffp-contract=fast;
#     - no refused option in CMAKE_CXX_FLAGS of the target's directory (which holds
#       CMAKE_CXX_FLAGS_INIT, a toolchain file's and CXXFLAGS) nor in its CMAKE_CXX_FLAGS_<CONFIG>
#       for the configuration (their -O level and -ffp-contract are allowed: they come before the
#       target's options on the command line, so the target's -O3 -ffp-contract=fast are in force);
#     - no COMPILE_FLAGS string on the target, and no COMPILE_OPTIONS or COMPILE_FLAGS on any source
#       file it compiles (they follow the target's options), its own or one of its dependencies'
#       INTERFACE_SOURCES, transitively (JUCE's modules add their .cpp files so: they compile
#       under the target's own options, checked above);
#     - no INTERPROCEDURAL_OPTIMIZATION (CMake's link-time optimisation) on the target, for any
#       configuration, whether set on it or initialised from CMAKE_INTERPROCEDURAL_OPTIMIZATION;
#     - no generator-expression source, its own or a dependency's interface source (its own
#       options cannot be checked).
#     Refused, wherever checked: -fsanitize*, -flto*, -fno-inline*, -fno-tree-vectorize, -pg, --coverage,
#     -fprofile-*, -finstrument-functions*, -Ofast, -ffast-math, -funsafe-math-optimizations,
#     -fassociative-math, -freciprocal-math, -f[no-]finite-math-only, -f[no-]math-errno,
#     -f[no-]signed-zeros, -f[no-]trapping-math, -f[no-]rounding-math, -fno-fast-math,
#     -fno-unsafe-math-optimizations, -ffp-model=*, -fexcess-precision=*, -mfpmath=*, and any
#     -march or -mtune other than -march=x86-64, -march=x86-64-v3 and -mtune=generic.
#     Only CMake catches GCC's -fsanitize=undefined (GCC defines no macro for it) and link-time
#     optimisation (no macro at all): the header below cannot see them.
#     The identity itself (x86_64, x86_64_v3 or none) is then derived by the compiler from its own
#     predefined macros under the target's real flags, in
#     core/primitives/a-type-encoder/a-type-encoder-build-identity.h (which also refuses
#     sanitizers, no inlining, finite math, fast math and unoptimised or size-optimised compiles):
#     a target whose instruction set is not exactly a measured one, or not Linux x86-64 with
#     64-bit pointers, gets none and reads "real time unmeasured", never a broken build.
#   Windows (MSVC) gets none: if it is ever measured, it needs _M_X64 and its /arch option read
#   (the header's GCC/Clang macros say nothing there).
#   tests/cmake/a-type-encoder-build-identity/ checks the detection (ctest
#   a_type_encoder_build_identity_detection).

include_guard(GLOBAL)

# Every target the helper below was called on, written at the end of the configure to
# <build>/a-type-encoder-build-targets.txt: the ctest a_type_encoder_measured_flags_targets checks
# that no other target compiles with ACFX_A_TYPE_ENCODER_MEASURED_FLAGS (Task 9 review I2).
function(_acfx_a_type_encoder_write_build_targets)
  get_property(_targets GLOBAL PROPERTY ACFX_A_TYPE_ENCODER_BUILD_TARGETS)
  file(WRITE "${CMAKE_BINARY_DIR}/a-type-encoder-build-targets.txt" "${_targets}")
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _acfx_a_type_encoder_write_build_targets)

# Options that are never the measured build, wherever they appear (a sanitizer, link-time
# optimisation (the code is compiled again at link time, under flags this check never sees),
# instrumentation, profiling or coverage, no inlining, no vectorisation, inexact or finite math, fast math, a
# floating-point model or x87 math, an excess-precision mode, an -march or -mtune that is not
# measured). One regular expression per option token.
set(ACFX_A_TYPE_ENCODER_REFUSED_OPTION
    "^(-fsanitize.*|-flto.*|-fno-inline.*|-fno-tree-vectorize|-pg|--coverage|-fprofile-.*|-finstrument-functions.*|-Ofast|-ffast-math|-funsafe-math-optimizations|-fassociative-math|-freciprocal-math|-f(no-)?finite-math-only|-f(no-)?(math-errno|signed-zeros|trapping-math|rounding-math)|-fno-fast-math|-fno-unsafe-math-optimizations|-ffp-model=.*|-fexcess-precision=.*|-mfpmath=.*|-march=.*|-mtune=.*)$")
# The measured -march and -mtune, allowed among the refused ones above.
set(ACFX_A_TYPE_ENCODER_ALLOWED_OPTION "^(-march=x86-64|-march=x86-64-v3|-mtune=generic)$")

# _acfx_a_type_encoder_refused_flags(<flags string> <out-var>): TRUE when a global flags string
# (CMAKE_CXX_FLAGS or CMAKE_CXX_FLAGS_<CONFIG>) holds a refused option. Its -O level and
# -ffp-contract are not refused: they come before the target's options on the command line, so
# the target's -O3 -ffp-contract=fast are the ones in force.
function(_acfx_a_type_encoder_refused_flags flags out_var)
  separate_arguments(_tokens UNIX_COMMAND "${flags}")
  set(_refused FALSE)
  foreach(_token IN LISTS _tokens)
    if(_token MATCHES "${ACFX_A_TYPE_ENCODER_REFUSED_OPTION}" AND NOT _token MATCHES "${ACFX_A_TYPE_ENCODER_ALLOWED_OPTION}")
      set(_refused TRUE)
    endif()
  endforeach()
  set(${out_var} ${_refused} PARENT_SCOPE)
endfunction()

# _acfx_a_type_encoder_interface_sources(<target> <out-var>): the INTERFACE_SOURCES of <target>'s
# dependencies (through its link libraries and theirs, transitively), as "<dependency>|<source>"
# entries. They are added to the target at generate time and compile under its own options (as
# JUCE's modules' sources do in the plugin), so each is checked as the target's own sources are.
function(_acfx_a_type_encoder_interface_sources target out_var)
  set(_pending "")
  get_target_property(_direct ${target} LINK_LIBRARIES)
  if(_direct)
    list(APPEND _pending ${_direct})
  endif()
  set(_seen "")
  set(_found "")
  while(_pending)
    list(POP_FRONT _pending _item)
    # $<LINK_ONLY:x> (CMake's own wrapper) names x; CMake's "::@" directory markers name nothing.
    if(_item MATCHES "^\\$<LINK_ONLY:([^>$]+)>$")
      set(_item "${CMAKE_MATCH_1}")
    endif()
    if(_item MATCHES "^::@" OR NOT TARGET "${_item}" OR _item IN_LIST _seen)
      continue()
    endif()
    list(APPEND _seen "${_item}")
    get_target_property(_aliased "${_item}" ALIASED_TARGET)
    if(_aliased)
      set(_item "${_aliased}")
    endif()
    get_target_property(_interface_sources "${_item}" INTERFACE_SOURCES)
    if(_interface_sources)
      foreach(_source IN LISTS _interface_sources)
        list(APPEND _found "${_item}|${_source}")
      endforeach()
    endif()
    get_target_property(_next "${_item}" INTERFACE_LINK_LIBRARIES)
    if(_next)
      list(APPEND _pending ${_next})
    endif()
  endwhile()
  set(${out_var} "${_found}" PARENT_SCOPE)
endfunction()

# _acfx_a_type_encoder_check_source(<target> <source> <origin>): refuses the target's identity
# when <source>, compiled in it, is a generator expression (its options cannot be checked here) or
# carries its own COMPILE_OPTIONS or COMPILE_FLAGS (they follow the target's on the command line).
# Source properties are read in the target's directory: the one CMake applies when compiling it.
function(_acfx_a_type_encoder_check_source target source origin)
  if(source MATCHES "\\$<")
    set_property(TARGET ${target} PROPERTY ACFX_A_TYPE_ENCODER_REFUSED TRUE)
    message(STATUS "acfx A-type encoder build identity for ${target}: none (a generator-expression source${origin}, ${source}, whose options cannot be checked)")
    return()
  endif()
  foreach(_property COMPILE_OPTIONS COMPILE_FLAGS)
    get_source_file_property(_value "${source}" TARGET_DIRECTORY ${target} ${_property})
    if(_value)
      set_property(TARGET ${target} PROPERTY ACFX_A_TYPE_ENCODER_REFUSED TRUE)
      message(STATUS "acfx A-type encoder build identity for ${target}: none (source ${source}${origin} sets ${_property})")
    endif()
  endforeach()
endfunction()

# Run at the end of the top-level directory (every option, flag and source set by then): the
# global flags of the target's directory, per configuration, and its source files' own options.
function(_acfx_a_type_encoder_check_outside_target target)
  # Its binary directory: two directories may share one source directory.
  get_target_property(_directory ${target} BINARY_DIR)
  get_directory_property(_flags DIRECTORY "${_directory}" DEFINITION CMAKE_CXX_FLAGS)
  _acfx_a_type_encoder_refused_flags("${_flags}" _refused)
  if(_refused)
    set_property(TARGET ${target} PROPERTY ACFX_A_TYPE_ENCODER_REFUSED TRUE)
    message(STATUS "acfx A-type encoder build identity for ${target}: none (CMAKE_CXX_FLAGS holds an option that is not the measured build)")
  endif()
  get_property(_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
  if(_multi)
    set(_configs ${CMAKE_CONFIGURATION_TYPES})
  else()
    set(_configs ${CMAKE_BUILD_TYPE})
  endif()
  set(_refused_configs "")
  foreach(_config IN LISTS _configs)
    string(TOUPPER "${_config}" _upper)
    get_directory_property(_config_flags DIRECTORY "${_directory}" DEFINITION CMAKE_CXX_FLAGS_${_upper})
    _acfx_a_type_encoder_refused_flags("${_config_flags}" _refused)
    if(_refused)
      list(APPEND _refused_configs "${_upper}")
      message(STATUS "acfx A-type encoder build identity for ${target}: none in ${_config} (CMAKE_CXX_FLAGS_${_upper} holds an option that is not the measured build)")
    endif()
  endforeach()
  set_property(TARGET ${target} PROPERTY ACFX_A_TYPE_ENCODER_REFUSED_CONFIGS "${_refused_configs}")
  get_target_property(_sources ${target} SOURCES)
  foreach(_source IN LISTS _sources)
    _acfx_a_type_encoder_check_source(${target} "${_source}" "")
  endforeach()
  _acfx_a_type_encoder_interface_sources(${target} _interface_sources)
  foreach(_entry IN LISTS _interface_sources)
    string(FIND "${_entry}" "|" _bar)
    string(SUBSTRING "${_entry}" 0 ${_bar} _dependency)
    math(EXPR _start "${_bar} + 1")
    string(SUBSTRING "${_entry}" ${_start} -1 _source)
    _acfx_a_type_encoder_check_source(${target} "${_source}" " from ${_dependency}'s INTERFACE_SOURCES")
  endforeach()
endfunction()

function(acfx_set_a_type_encoder_build target)
  get_property(_called TARGET ${target} PROPERTY ACFX_A_TYPE_ENCODER_BUILD_CALLED)
  if(_called)
    message(FATAL_ERROR "acfx_set_a_type_encoder_build(${target}) called twice: a second call's check would miss the "
                        "target's dependencies' interface options. Call it (or acfx_use_a_type_encoder_measured_flags) once.")
  endif()
  set_property(TARGET ${target} PROPERTY ACFX_A_TYPE_ENCODER_BUILD_CALLED TRUE)
  set_property(GLOBAL APPEND PROPERTY ACFX_A_TYPE_ENCODER_BUILD_TARGETS ${target})
  if(CMAKE_VERSION VERSION_LESS 3.27)
    message(STATUS "acfx A-type encoder build identity for ${target}: none (CMake ${CMAKE_VERSION}; the check needs 3.27's $<LIST:...>)")
    return()
  endif()
  # The target's effective options (its own, its dependencies' interface options and options
  # added later, per configuration): the -O levels, -ffp-* options and refused options among
  # them, deduplicated, without the measured -march and -mtune, and sorted, must be exactly -O3
  # and -ffp-contract=fast. One evaluation only: CMake adds a dependency's interface options to
  # the first evaluation of a target's transitive COMPILE_OPTIONS alone (hence one call per
  # target, and this definition added first).
  set(_relevant "^-O|^-ffp-|${ACFX_A_TYPE_ENCODER_REFUSED_OPTION}")
  set(_options "$<LIST:SORT,$<LIST:REMOVE_ITEM,$<LIST:REMOVE_DUPLICATES,$<LIST:FILTER,$<TARGET_PROPERTY:${target},COMPILE_OPTIONS>,INCLUDE,${_relevant}>>,-march=x86-64,-march=x86-64-v3,-mtune=generic>>")
  set(_outside "$<NOT:$<BOOL:$<TARGET_PROPERTY:${target},ACFX_A_TYPE_ENCODER_REFUSED>>>,$<NOT:$<IN_LIST:$<UPPER_CASE:$<CONFIG>>,$<TARGET_PROPERTY:${target},ACFX_A_TYPE_ENCODER_REFUSED_CONFIGS>>>")
  # CMake's own link-time optimisation, on the target or for the configuration (both initialised
  # from CMAKE_INTERPROCEDURAL_OPTIMIZATION[_<CONFIG>]): never the measured build.
  set(_no_ipo "$<NOT:$<BOOL:$<TARGET_PROPERTY:${target},INTERPROCEDURAL_OPTIMIZATION>>>,$<NOT:$<BOOL:$<TARGET_PROPERTY:${target},INTERPROCEDURAL_OPTIMIZATION_$<UPPER_CASE:$<CONFIG>>>>>")
  set(_measured "$<AND:$<CXX_COMPILER_ID:GNU,Clang>,$<NOT:$<CONFIG:Debug>>,${_no_ipo},$<NOT:$<BOOL:$<TARGET_PROPERTY:${target},COMPILE_FLAGS>>>,${_outside},$<STREQUAL:$<JOIN:${_options},|>,-O3|-ffp-contract=fast>>")
  target_compile_definitions(${target} PRIVATE "$<${_measured}:ACFX_A_TYPE_ENCODER_MEASURED_FLAGS=1>")
  # A deferred call's arguments are evaluated when it runs: the target's name is written in now.
  cmake_language(EVAL CODE
    "cmake_language(DEFER DIRECTORY [[${CMAKE_SOURCE_DIR}]] CALL _acfx_a_type_encoder_check_outside_target [[${target}]])")
endfunction()

function(acfx_use_a_type_encoder_measured_flags target)
  if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$")
    target_compile_options(${target} PRIVATE -O3 -ffp-contract=fast)
  endif()
  acfx_set_a_type_encoder_build(${target})
endfunction()

# acfx_a_type_encoder_measurable_host(<out-var>): TRUE when this configuration can be a measured
# build at all (Linux, x86-64, GCC or Clang, 64-bit pointers): the measurement targets and the
# detection probe need one. Elsewhere (macOS, Windows/MSVC, Linux arm64, 32-bit) FALSE, and the
# callers skip with a STATUS message.
function(acfx_a_type_encoder_measurable_host out_var)
  set(_measurable FALSE)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$"
     AND CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$" AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_measurable TRUE)
  endif()
  set(${out_var} ${_measurable} PARENT_SCOPE)
endfunction()
