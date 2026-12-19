// FROZEN COPY of core/labs/a-type-encoder/dense-solve.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// dense-solve.h: an N-unknown dense linear solve in place, for the A-type encoder lab's detector
// Newton system (detector-system.h).
//
// Models: Gaussian elimination with scaled partial pivoting, in the TypeScript reference's
//   operation order (tools/a-type-encoder-research/src/detector-elements-solve.ts
//   solveDenseInPlace, itself junction-newton.ts solveLinear with the row swaps kept as a
//   permutation): each row's scale is the largest |entry| of its row, taken as JavaScript's
//   Math.max takes it (a NaN entry makes the scale NaN); each column's pivot is the row of largest
//   |entry|/scale, the first on ties; rows whose factor is exactly 0 are skipped; back
//   substitution through the permutation. A pivot whose scaled magnitude is not above 0 (zero, or
//   NaN) is singular: the solve stops and returns that column. Otherwise it returns -1 and the
//   solution is in x.
// Omits: iterative refinement, condition estimates, any sparse structure; the scratch a and b are
//   overwritten.
// Real-time: fixed-capacity std::array scratch, no allocation, no locks, no exceptions.

#include <array>
#include <cmath>
#include <limits>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// Scratch for solveDenseInPlace: a (N x N, row-major) and b are the system and are overwritten;
// the solution is x; scale and perm are working storage.
template <int N>
struct DenseScratch {
    std::array<double, N * N> a;
    std::array<double, N> b;
    std::array<double, N> x;
    std::array<double, N> scale;
    std::array<int, N> perm;
};

namespace dense_solve_detail {

// JavaScript's Math.max of two doubles: NaN if either is NaN.
inline double javascriptMax(double m, double v) noexcept {
    if (std::isnan(m) || std::isnan(v)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return v > m ? v : m;
}

}  // namespace dense_solve_detail

// Solve a·x = b in place (header). Returns -1 when solved, or the column whose pivot is zero or
// not finite.
template <int N>
int solveDenseInPlace(DenseScratch<N>& s) noexcept {
    auto& a = s.a;
    auto& b = s.b;
    auto& x = s.x;
    auto& scale = s.scale;
    auto& perm = s.perm;
    for (int r = 0; r < N; ++r) {
        perm[r] = r;
        double m = -std::numeric_limits<double>::infinity();
        for (int j = 0; j < N; ++j) {
            m = dense_solve_detail::javascriptMax(m, std::fabs(a[r * N + j]));
        }
        scale[r] = m;
    }
    for (int col = 0; col < N; ++col) {
        int piv = col;
        double best = -1.0;
        for (int r = col; r < N; ++r) {
            const double v = std::fabs(a[perm[r] * N + col]) / scale[r];
            if (v > best) {
                best = v;
                piv = r;
            }
        }
        if (!(best > 0.0)) {
            return col;
        }
        if (piv != col) {
            const int pr = perm[col];
            perm[col] = perm[piv];
            perm[piv] = pr;
            const double pb = b[col];
            b[col] = b[piv];
            b[piv] = pb;
            const double ps = scale[col];
            scale[col] = scale[piv];
            scale[piv] = ps;
        }
        const int pRow = perm[col] * N;
        const double p = a[pRow + col];
        for (int r = col + 1; r < N; ++r) {
            const int rRow = perm[r] * N;
            const double f = a[rRow + col] / p;
            if (f == 0.0) {
                continue;
            }
            for (int j = col; j < N; ++j) {
                a[rRow + j] = a[rRow + j] - f * a[pRow + j];
            }
            b[r] = b[r] - f * b[col];
        }
    }
    x.fill(0.0);
    for (int r = N - 1; r >= 0; --r) {
        const int rRow = perm[r] * N;
        double sum = b[r];
        for (int j = r + 1; j < N; ++j) {
            sum -= a[rRow + j] * x[j];
        }
        x[r] = sum / a[rRow + r];
    }
    return -1;
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a
