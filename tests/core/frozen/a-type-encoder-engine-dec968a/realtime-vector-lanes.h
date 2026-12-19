// FROZEN COPY of core/labs/a-type-encoder/realtime-vector-lanes.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// realtime-vector-lanes.h: the four-lane vector type of the AVX2 four-band path, its exp, and the
// CPU query that chooses the path at prepare (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, "The AVX2 four-band path";
// design docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md §4a).
//
// Models:
//   - Where it exists: x86 (32- or 64-bit) with GCC or Clang, not clang-cl (_MSC_VER: its
//     builtins and pragmas differ) (ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH 1). The Clang branch of the
//     region's pragmas is not compiled on this repository's machines (GCC); it is untested here.
//     Elsewhere (MSVC, clang-cl, ARM, ...) the region below is absent, vectorPathAvailable() is false and the
//     engine runs its scalar path; nothing here is referenced.
//   - The region: every function defined between the target pragmas (GCC's push_options and
//     target("avx2,fma"); Clang's attribute push with target("avx2,fma")) is compiled for AVX2 and
//     FMA, and only those: the inline functions the scalar path shares (string tables, junction
//     laws) are defined outside it, so no copy of them is AVX2 code. The functions here are called
//     only after vectorPathAvailable() returned true at prepare.
//   - vectorPathAvailable(): the CPU reports AVX2 and FMA (GCC's and Clang's __builtin_cpu_supports,
//     which includes the operating system's support for the 256-bit registers).
//   - V4 (__m256d, GCC's and Clang's 4 × double vector type) with the operations the solve uses;
//     masks are V4 with all bits set in a true lane (the AVX compare results). A V4 is passed only
//     between functions of this region: code outside it reaches them through pointers
//     (exp4Array, the solve), because a 256-bit vector's calling convention differs without AVX.
//     Each call out of the region to scalar code is preceded by beforeScalarCall() (vzeroupper).
//   - exp4(x): e^x per lane. x = n·ln2 + r, n = round(x/ln2), r by two FMA steps with ln2 split in
//     a high and low part (|r| ≤ ln2/2); e^r by its Taylor series to r^13 in Horner form with FMA
//     (the truncation is under r^14/14! ≈ 4e-18 relative); then × 2^⌊n/2⌋ × 2^(n−⌊n/2⌋), two
//     exact scalings, so subnormal results are formed without an intermediate overflow. Beyond
//     709.782712893384 the result is +inf, below −745.1332191019412 it is 0, NaN stays NaN. The
//     measured error against std::exp over the whole argument range is in the test (≤ 1e-15
//     relative for normal results).
// Decision 2's bound is 8.7e-4 of the peak output; the exp enters the junction laws (the rectifier,
//   Qn09) with an error of order 1e-16 relative, twelve orders under it and ten under the string
//   tables' 1e-6, so it cannot move the engine's output measurably.
// Omits: a vector log (the junction limiter's log branch is rare and evaluated per lane by
//   std::log, realtime-vector-newton.h); AVX-512; ARM NEON.
// Reference: the scalar path, realtime-detector-newton.h.

#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER)
#define ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH 1
#include <immintrin.h>
#else
#define ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH 0
#endif

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// Whether this build has the vector path and this CPU can run it (AVX2 and FMA).
inline bool vectorPathAvailable() noexcept {
#if ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
#else
    return false;
#endif
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a

#if ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH

#if defined(__clang__)
#define ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_BEGIN \
    _Pragma("clang attribute push(__attribute__((target(\"avx2,fma\"))), apply_to = function)")
#define ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_END _Pragma("clang attribute pop")
#else
#define ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_BEGIN _Pragma("GCC push_options") _Pragma("GCC target(\"avx2,fma\")")
#define ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_END _Pragma("GCC pop_options")
#endif

ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_BEGIN

namespace acfx::frozen::a_type_encoder_engine_dec968a::lanes {

using V4 = __m256d;

inline V4 splat(double v) noexcept { return _mm256_set1_pd(v); }
inline V4 load(const double* p) noexcept { return _mm256_loadu_pd(p); }
inline void store(double* p, V4 v) noexcept { _mm256_storeu_pd(p, v); }
inline V4 fma(V4 a, V4 b, V4 c) noexcept { return _mm256_fmadd_pd(a, b, c); }
inline V4 fnma(V4 a, V4 b, V4 c) noexcept { return _mm256_fnmadd_pd(a, b, c); }  // c − a·b
inline V4 abs(V4 v) noexcept { return _mm256_andnot_pd(_mm256_set1_pd(-0.0), v); }
// mask ? a : b, per lane.
inline V4 select(V4 mask, V4 a, V4 b) noexcept { return _mm256_blendv_pd(b, a, mask); }
inline V4 lt(V4 a, V4 b) noexcept { return _mm256_cmp_pd(a, b, _CMP_LT_OQ); }
inline V4 le(V4 a, V4 b) noexcept { return _mm256_cmp_pd(a, b, _CMP_LE_OQ); }
inline V4 gt(V4 a, V4 b) noexcept { return _mm256_cmp_pd(a, b, _CMP_GT_OQ); }
inline V4 ne(V4 a, V4 b) noexcept { return _mm256_cmp_pd(a, b, _CMP_NEQ_UQ); }  // true for NaN
inline V4 isNan(V4 v) noexcept { return _mm256_cmp_pd(v, v, _CMP_UNORD_Q); }
// Finite: v·0 is 0 exactly when v is finite.
inline V4 isFinite(V4 v) noexcept { return _mm256_cmp_pd(_mm256_mul_pd(v, _mm256_setzero_pd()), _mm256_setzero_pd(), _CMP_EQ_OQ); }
inline V4 andMask(V4 a, V4 b) noexcept { return _mm256_and_pd(a, b); }
inline V4 orMask(V4 a, V4 b) noexcept { return _mm256_or_pd(a, b); }
inline V4 andNotMask(V4 a, V4 b) noexcept { return _mm256_andnot_pd(a, b); }  // b and not a
// The lanes' mask bits (bit k for lane k).
inline int bits(V4 mask) noexcept { return _mm256_movemask_pd(mask); }
inline V4 maskFromBits(int b) noexcept {
    const __m256i lane = _mm256_set_epi64x(8, 4, 2, 1);
    return _mm256_castsi256_pd(_mm256_cmpeq_epi64(_mm256_and_si256(_mm256_set1_epi64x(b), lane), lane));
}
// Before any call out of the region to scalar code (the drive law, a string's own eval, std::log):
// clears the registers' upper halves (vzeroupper), which GCC does not do before such a call. Legacy
// SSE code run with them dirty was measured 2.5 times slower on this machine (Zen 2), and whether
// the compiler inlines the callee (VEX code, no penalty) or calls it varies from build to build.
inline void beforeScalarCall() noexcept { _mm256_zeroupper(); }

inline double lane(V4 v, int k) noexcept {
    alignas(32) double t[4];
    _mm256_store_pd(t, v);
    return t[k];
}

// 2^k for integer-valued k in [−1022, 1023] (as doubles), exactly.
inline V4 pow2Integer(V4 k) noexcept {
    const V4 magic = _mm256_set1_pd(6755399441055744.0);  // 1.5·2^52: k's integer in the low bits
    const __m256i n = _mm256_sub_epi64(_mm256_castpd_si256(_mm256_add_pd(k, magic)), _mm256_castpd_si256(magic));
    return _mm256_castsi256_pd(_mm256_slli_epi64(_mm256_add_epi64(n, _mm256_set1_epi64x(1023)), 52));
}

// e^x per lane (header).
inline V4 exp4(V4 x) noexcept {
    const V4 hi = _mm256_set1_pd(709.782712893384), lo = _mm256_set1_pd(-745.1332191019412);
    const V4 xc = _mm256_max_pd(_mm256_min_pd(x, hi), lo);  // NaN → lo here; restored below
    const V4 n = _mm256_round_pd(_mm256_mul_pd(xc, _mm256_set1_pd(1.4426950408889634)), _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);
    V4 r = fnma(n, _mm256_set1_pd(0.6931471805599453), xc);
    r = fnma(n, _mm256_set1_pd(2.3190468138462996e-17), r);
    // Taylor coefficients 1/k!, k = 13 down to 0.
    V4 p = _mm256_set1_pd(1.0 / 6227020800.0);
    p = fma(p, r, _mm256_set1_pd(1.0 / 479001600.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 39916800.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 3628800.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 362880.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 40320.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 5040.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 720.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 120.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 24.0));
    p = fma(p, r, _mm256_set1_pd(1.0 / 6.0));
    p = fma(p, r, _mm256_set1_pd(0.5));
    p = fma(p, r, _mm256_set1_pd(1.0));
    p = fma(p, r, _mm256_set1_pd(1.0));
    const V4 n1 = _mm256_floor_pd(_mm256_mul_pd(n, _mm256_set1_pd(0.5)));
    V4 y = _mm256_mul_pd(_mm256_mul_pd(p, pow2Integer(n1)), pow2Integer(_mm256_sub_pd(n, n1)));
    y = select(gt(x, hi), _mm256_set1_pd(__builtin_inf()), y);
    y = select(lt(x, lo), _mm256_setzero_pd(), y);
    return select(isNan(x), x, y);
}

// exp4 over an array (n a multiple of 4), for callers outside this region: a V4 never crosses into
// code compiled without AVX (its calling convention differs there).
inline void exp4Array(const double* x, double* y, unsigned long n) noexcept {
    for (unsigned long i = 0; i + 4 <= n; i += 4) store(y + i, exp4(load(x + i)));
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a::lanes

ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_END

#endif  // ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH
