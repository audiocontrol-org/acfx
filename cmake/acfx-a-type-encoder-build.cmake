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
#     Call it on every target that compiles the A-type encoder effect. It defines
#     ACFX_A_TYPE_ENCODER_MEASURED_FLAGS only when the target compiles with the measured flags:
#     GCC or Clang, not the Debug configuration, its effective compile options (its own and its
#     dependencies' interface options, evaluated per configuration at generate time, so options
#     added after this call and generator expressions count) holding -O3 and -ffp-contract=fast
#     and nothing else that sets optimisation or floating-point behaviour (no other -O level, no
#     other -ffp-*, no fast, unsafe or finite math, no -f[no-]math-errno, signed-zeros,
#     trapping-math, rounding-math, no -fexcess-precision or -mfpmath), no old-style
#     COMPILE_FLAGS string, CMake 3.27 or later; and CMAKE_CXX_FLAGS holding neither -ffast-math nor
#     -Ofast (the header also refuses __FAST_MATH__, unoptimised and size-optimised compiles). A target's options follow CMAKE_CXX_FLAGS and
#     CMAKE_CXX_FLAGS_<CONFIG> on the command line, so its -O3 and -ffp-contract=fast are the
#     ones in force.
#     The identity itself (x86_64, x86_64_v3 or none) is then derived by the compiler from its own
#     predefined macros under the target's real flags, in
#     core/primitives/a-type-encoder/a-type-encoder-build-identity.h: a target whose instruction
#     set is not exactly a measured one, or not Linux x86-64 with 64-bit pointers, gets none and
#     reads "real time unmeasured", never a broken build.
#   Windows (MSVC) gets none: if it is ever measured, it needs _M_X64 and its /arch option read
#   (the header's GCC/Clang macros say nothing there).
#   tests/cmake/a-type-encoder-build-identity/ checks the detection (the
#   a_type_encoder_build_identity_* tests).

include_guard(GLOBAL)

function(acfx_set_a_type_encoder_build target)
  if(CMAKE_VERSION VERSION_LESS 3.27)
    message(STATUS "acfx A-type encoder build identity for ${target}: none (CMake ${CMAKE_VERSION}; the check needs 3.27's $<LIST:...>)")
    return()
  endif()
  if(CMAKE_CXX_FLAGS MATCHES "(^| )(-ffast-math|-Ofast)( |$)")
    message(STATUS "acfx A-type encoder build identity for ${target}: none (CMAKE_CXX_FLAGS is not the measured flags)")
    return()
  endif()
  # The effective options that decide optimisation and contraction, deduplicated and sorted, must
  # be exactly -O3 and -ffp-contract=fast. One evaluation only: CMake adds a dependency's
  # interface options to the first evaluation of a target's transitive COMPILE_OPTIONS alone.
  set(_relevant "^-(O|ffp-|ffast-math|fno-fast-math|funsafe-math|fno-unsafe-math|fassociative-math|freciprocal-math|ffinite-math|f(no-)?(math-errno|signed-zeros|trapping-math|rounding-math)|fexcess-precision|mfpmath)")
  set(_options "$<LIST:SORT,$<LIST:REMOVE_DUPLICATES,$<LIST:FILTER,$<TARGET_PROPERTY:${target},COMPILE_OPTIONS>,INCLUDE,${_relevant}>>>")
  set(_measured "$<AND:$<CXX_COMPILER_ID:GNU,Clang>,$<NOT:$<CONFIG:Debug>>,$<NOT:$<BOOL:$<TARGET_PROPERTY:${target},COMPILE_FLAGS>>>,$<STREQUAL:$<JOIN:${_options},|>,-O3|-ffp-contract=fast>>")
  target_compile_definitions(${target} PRIVATE "$<${_measured}:ACFX_A_TYPE_ENCODER_MEASURED_FLAGS=1>")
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
