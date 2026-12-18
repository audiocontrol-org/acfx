// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-build-identity.h: the build whose pinned real-time ceilings the effect reads
// (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7;
// design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5; operator
// decisions "detect and use" and "only the measured flags", 2026-12-17).
//
// Models: the identity is derived here, by the compiler, from its own predefined macros under the
//   target's real flags (its default -march, interface options and options added late included),
//   so a build can never claim figures it was not measured as:
//   - nothing unless ACFX_A_TYPE_ENCODER_MEASURED_FLAGS is defined: acfx_set_a_type_encoder_build
//     (cmake/acfx-a-type-encoder-build.cmake) defines it only for a GCC or Clang target that
//     compiles at -O3 with -ffp-contract=fast, not in Debug, as the measurement targets do;
//   - nothing if the compiler says otherwise: not optimising (__OPTIMIZE__), optimising for size,
//     fast math (-ffast-math, -Ofast: __FAST_MATH__), finite math only (__FINITE_MATH_ONLY__ 1),
//     not inlining (__NO_INLINE__: -fno-inline, -O0), or a sanitizer (__SANITIZE_ADDRESS__,
//     __SANITIZE_THREAD__, and Clang's __has_feature address, thread, memory and undefined
//     behaviour sanitizers);
//   - nothing unless Linux, GCC or Clang, x86-64 with 64-bit pointers (no -m32, no -mx32), its
//     floating point in SSE2 registers (__SSE2_MATH__; not -mfpmath=387);
//   - "x86_64_v3": the x86-64-v3 set (AVX2, FMA, BMI2, F16C, LZCNT, MOVBE) and nothing beyond it
//     (no AVX-512, AES, PCLMUL, SHA, RDRND, RDSEED, ADX, XSAVEOPT, FSGSBASE, SSE4A, CLFLUSHOPT,
//     PRFCHW: -march=haswell and -march=native are not the measured flags);
//   - "x86_64": the baseline, none of SSE3, SSSE3, SSE4.1, SSE4.2, POPCNT, AVX, AVX2, FMA, BMI,
//     BMI2, F16C, LZCNT, MOVBE, AVX-512, AES, PCLMUL, SHA, SSE4A;
//   - anything else: nothing, so real time reads "unmeasured" (never a broken build).
//   The identity names the compiled build; the engine path (scalar or AVX2) is still chosen at run
//   time.
// Omits: Windows. If it is ever measured, MSVC needs _M_X64 and its /arch option read instead of
//   the GCC/Clang macros used here.
// No includes: it must preprocess under any target flags (-m32 included).

#if defined(ACFX_A_TYPE_ENCODER_BUILD)
#error "ACFX_A_TYPE_ENCODER_BUILD is derived in a-type-encoder-build-identity.h; it is never set by hand or by CMake"
#endif

// Sanitizers, as Clang reports them (GCC reports address and thread through macros below). GCC
// defines no macro for -fsanitize=undefined (nor for leak or the other UBSan checks): those are
// caught only in CMake (cmake/acfx-a-type-encoder-build.cmake refuses every -fsanitize* option), so
// a hand-written GCC command line with -fsanitize=undefined and the measured-flags macro would not
// be caught here. Link-time optimisation (-flto, INTERPROCEDURAL_OPTIMIZATION) has no macro either
// and is likewise refused only in CMake.
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || __has_feature(memory_sanitizer) || \
    __has_feature(undefined_behavior_sanitizer)
#define ACFX_A_TYPE_ENCODER_SANITIZED 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define ACFX_A_TYPE_ENCODER_SANITIZED 1
#endif

#if defined(ACFX_A_TYPE_ENCODER_MEASURED_FLAGS) && !defined(ACFX_A_TYPE_ENCODER_SANITIZED) && !defined(__NO_INLINE__) && \
    !(defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__ == 1) && defined(__OPTIMIZE__) && !defined(__OPTIMIZE_SIZE__) &&               \
    !defined(__FAST_MATH__) && defined(__linux__) && (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__) &&  \
    !defined(__ILP32__) && defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 8 && defined(__SSE2_MATH__)
#if defined(__AVX2__) && defined(__FMA__) && defined(__BMI2__) && defined(__F16C__) && defined(__LZCNT__) && defined(__MOVBE__) && \
    !defined(__AVX512F__) && !defined(__AES__) && !defined(__PCLMUL__) && !defined(__SHA__) && !defined(__RDRND__) &&            \
    !defined(__RDSEED__) && !defined(__ADX__) && !defined(__XSAVEOPT__) && !defined(__FSGSBASE__) && !defined(__SSE4A__) &&      \
    !defined(__CLFLUSHOPT__) && !defined(__PRFCHW__)
#define ACFX_A_TYPE_ENCODER_BUILD "x86_64_v3"
#elif !defined(__SSE3__) && !defined(__SSSE3__) && !defined(__SSE4_1__) && !defined(__SSE4_2__) && !defined(__POPCNT__) &&          \
    !defined(__AVX__) && !defined(__AVX2__) && !defined(__FMA__) && !defined(__BMI__) && !defined(__BMI2__) && !defined(__F16C__) && \
    !defined(__LZCNT__) && !defined(__MOVBE__) && !defined(__AVX512F__) && !defined(__AES__) && !defined(__PCLMUL__) &&             \
    !defined(__SHA__) && !defined(__SSE4A__)
#define ACFX_A_TYPE_ENCODER_BUILD "x86_64"
#endif
#endif
