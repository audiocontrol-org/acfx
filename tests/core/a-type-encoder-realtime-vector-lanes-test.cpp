// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-vector-lanes-test.cpp: the AVX2 four-band path's vector exp and CPU query
// (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, "The AVX2 four-band
// path"; design §4a).
//
// Models, each expectation from the plan or the header's justification:
//   - exp4 against std::exp over the whole argument range used by the junction laws and beyond
//     (−745 to 709 V/V: every double argument whose e^x is representable), 400000 log- and
//     linearly-spaced points plus the range ends: ≤ 1e-15 relative where e^x is normal (decision 2's
//     bound is 8.7e-4 of the peak output; the header's argument), ≤ 1e-320 absolute where it is
//     subnormal; e^0 = 1 exactly;
//   - beyond the range: +inf above 709.79, 0 below −745.14; NaN stays NaN; ±inf give +inf and 0;
//   - on a machine without AVX2 and FMA (or a build without the region) the tests skip, saying so.
// The measured worst relative error is printed.
// Omits: the solve (a-type-encoder-realtime-vector-path-test.cpp).
// Reference: core/primitives/a-type-encoder/realtime-vector-lanes.h.

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/realtime-vector-lanes.h"

#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

namespace {

namespace lab = acfx::a_type_encoder;

bool skipWithoutVectorPath() {
    if (lab::vectorPathAvailable()) return false;
    std::printf("SKIPPED: the AVX2 four-band path is not available here (no AVX2 and FMA, or not x86 GCC/Clang)\n");
    return true;
}

std::vector<double> exp4Of(const std::vector<double>& x) {
    std::vector<double> y(x.size());
#if ACFX_A_TYPE_ENCODER_VECTOR_PATH
    lab::lanes::exp4Array(x.data(), y.data(), x.size());
#endif
    return y;
}

}  // namespace

TEST_SUITE("a-type-encoder real-time vector lanes") {

TEST_CASE("the vector exp is within 1e-15 of std::exp over the whole representable range") {
    if (skipWithoutVectorPath()) return;
    std::vector<double> x;
    for (int i = 0; i < 200000; ++i) x.push_back(-745.0 + (709.0 + 745.0) * i / 199999.0);
    for (int i = 0; i < 100000; ++i) {
        const double m = std::pow(10.0, -12.0 + 15.0 * i / 99999.0);  // 1e-12 to 1e3, both signs
        x.push_back(m < 709.0 ? m : 709.0);
        x.push_back(-m);
    }
    for (double v : {0.0, -0.0, 1.0, -1.0, 0.34657359027997264, -0.34657359027997264, 709.0, -708.39, -745.0}) x.push_back(v);
    while (x.size() % 4 != 0) x.push_back(0.0);
    const std::vector<double> y = exp4Of(x);
    double worst = 0.0, worstAt = 0.0, worstSub = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double ref = std::exp(x[i]);
        if (ref >= DBL_MIN) {
            const double e = std::fabs(y[i] - ref) / ref;
            if (e > worst) {
                worst = e;
                worstAt = x[i];
            }
        } else {
            worstSub = std::fmax(worstSub, std::fabs(y[i] - ref));
        }
    }
    std::printf("vector exp: worst relative error %.3e (at %.6g) over %zu points; subnormal absolute %.3e\n", worst, worstAt,
                x.size(), worstSub);
    CHECK(worst <= 1e-15);
    CHECK(worstSub <= 1e-320);
    CHECK(exp4Of({0.0, 0.0, 0.0, 0.0})[0] == 1.0);
}

TEST_CASE("the vector exp beyond the range: inf, 0, NaN") {
    if (skipWithoutVectorPath()) return;
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    const std::vector<double> y = exp4Of({709.79, -745.14, nan, inf, -inf, 1e300, -1e300, 0.5});
    CHECK(y[0] == inf);
    CHECK(y[1] == 0.0);
    CHECK(std::isnan(y[2]));
    CHECK(y[3] == inf);
    CHECK(y[4] == 0.0);
    CHECK(y[5] == inf);
    CHECK(y[6] == 0.0);
    CHECK(y[7] == doctest::Approx(std::exp(0.5)).epsilon(1e-15));
}

}  // TEST_SUITE
