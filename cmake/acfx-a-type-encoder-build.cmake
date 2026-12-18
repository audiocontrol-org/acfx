# ============================================================================
# THE acfx COMMANDMENTS (repeated by design): commit & push early/often; ZERO git
# hooks ever; descriptive names, never numeric/ordinal prefixes (datestamps OK).
# ============================================================================
#
# The A-type encoder's build identity (operator decision "detect and use", 2026-12-17; design
# docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5).
#
#   acfx_set_a_type_encoder_build(<target>)
#
# Call it on every target that compiles the A-type encoder effect, after the target's compile
# options are set. It names the build whose pinned real-time ceilings
# (core/primitives/a-type-encoder/a-type-encoder-ceilings.h) the effect reads:
#   - "x86_64_v3": Linux, x86-64, GCC or Clang, compiled with -march=x86-64-v3 (AVX2, FMA, BMI2), the
#     measured v3 flags, and no other instruction-set flag;
#   - "x86_64": Linux, x86-64, GCC or Clang, compiled for the baseline (no -march, or
#     -march=x86-64), and no other instruction-set flag;
#   - anything else (macOS, ARM, Windows, other -march or -m<isa> flags): no identity, so the effect
#     reads "real time unmeasured on this platform".
# The identity names the compiled build only; the engine path (scalar or AVX2) is still chosen at
# run time. It defines ACFX_A_TYPE_ENCODER_BUILD (the name, quoted) and one token macro,
# ACFX_A_TYPE_ENCODER_BUILD_X86_64 or ACFX_A_TYPE_ENCODER_BUILD_X86_64_V3, which the ceilings header
# checks against the compiler's own macros (#error on a mismatch). The flags are read from
# CMAKE_CXX_FLAGS, CMAKE_CXX_FLAGS_<CONFIG> and the target's COMPILE_OPTIONS (generator expressions
# are not evaluated).

include_guard(GLOBAL)

function(acfx_set_a_type_encoder_build target)
  set(_identity "")
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$"
     AND CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$")
    get_target_property(_options ${target} COMPILE_OPTIONS)
    if(NOT _options)
      set(_options "")
    endif()
    string(TOUPPER "${CMAKE_BUILD_TYPE}" _config)
    set(_flags "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${_config}} ${_options}")
    # Every instruction-set flag: -march=..., and -m<feature> / -mno-<feature> (not -mtune).
    string(REGEX MATCHALL "-march=[^ ;]+|-m(no-)?(avx[^ ;]*|fma[^ ;]*|bmi[^ ;]*|sse[^ ;]*|f16c|popcnt|lzcnt|movbe|xsave[^ ;]*)" _isa "${_flags}")
    list(REMOVE_DUPLICATES _isa)
    if(_isa STREQUAL "" OR _isa STREQUAL "-march=x86-64")
      set(_identity "x86_64")
    elseif(_isa STREQUAL "-march=x86-64-v3")
      set(_identity "x86_64_v3")
    endif()
  endif()
  if(_identity STREQUAL "")
    message(STATUS "acfx A-type encoder build identity for ${target}: none (real time unmeasured)")
    return()
  endif()
  string(TOUPPER "${_identity}" _token)
  target_compile_definitions(${target} PRIVATE "ACFX_A_TYPE_ENCODER_BUILD=\"${_identity}\"" "ACFX_A_TYPE_ENCODER_BUILD_${_token}=1")
  message(STATUS "acfx A-type encoder build identity for ${target}: ${_identity}")
endfunction()
