// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-hot-path-test.cpp: the real-time engine's optimisation pass (operator,
// 2026-12-16, after Task 7's gate miss; plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 7): each faster path
// gives the same result as the path it replaces.
//
// Models, each expectation derived here:
//   - solveDetectorJacobian6 against solveFixedOrder6: on 20000 random matrices with the detector
//     Jacobian's structure (entries of random sign and magnitude 1e-9 to 1e3, the diagonal made
//     dominant), on the Jacobians of a loud burst's iterates, every solution component equal (==:
//     the same operations on the structure, so the same values up to the sign of an exact zero);
//     a zero, NaN or infinite pivot at each column returns the same row from both;
//   - nonFiniteProbe: 0 for finite arrays (1e308 and −1e308 included), NaN when any entry is
//     infinite or NaN;
//   - the Newton solve reports nonFiniteIterate on its first iteration for an infinite drive slope
//     (a Jacobian entry only), for an infinite drive (a row) and for a NaN drive;
//   - clipIterateWithSlope against clipIterate and clipSlope, bit for bit, over a sequence that
//     walks small steps, jumps across the table both ways, lands exactly on table nodes and on the
//     top, goes beyond the table and negative: the warm galloping search finds the binary search's
//     segment.
// Omits: the cost itself (the benchmark, a-type-encoder-realtime-benchmark-test.cpp).
// Reference: core/primitives/a-type-encoder/realtime-detector-newton.h, realtime-band-compressor.h.

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/realtime-band-compressor.h"

#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

namespace {

namespace lab = acfx::a_type_encoder;
using L = lab::RealtimeLayout;

const lab::LimiterTables& sharedLimiterTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

const lab::StringTables& sharedStringTables() {
    static const lab::StringTables tables = [] {
        lab::StringTables t;
        t.build();
        return t;
    }();
    return tables;
}

// The detector Jacobian's structural entries (row, column).
constexpr std::array<std::array<int, 2>, 18> kStructure{{{0, 0}, {0, 2}, {0, 5}, {1, 1}, {1, 2}, {1, 5}, {2, 0},
                                                          {2, 1}, {2, 2}, {2, 3}, {3, 2}, {3, 3}, {3, 4}, {4, 3},
                                                          {4, 4}, {4, 5}, {5, 4}, {5, 5}}};

bool sameSolve(const std::array<double, 36>& a, const std::array<double, 6>& b) {
    std::array<double, 36> a1 = a, a2 = a;
    std::array<double, 6> b1 = b, b2 = b, x1{}, x2{};
    const int r1 = lab::solveFixedOrder6(a1, b1, x1);
    const int r2 = lab::solveDetectorJacobian6(a2, b2, x2);
    if (r1 != r2) return false;
    if (r1 >= 0) return true;
    for (std::size_t i = 0; i < 6; ++i) {
        if (!(x1[i] == x2[i])) return false;
    }
    return true;
}

}  // namespace

TEST_SUITE("a-type-encoder real-time hot path") {

TEST_CASE("the structured elimination gives solveFixedOrder6's solution") {
    std::mt19937_64 rng(20261216);
    std::uniform_real_distribution<double> exponent(-9.0, 3.0), unit(0.0, 1.0);
    int mismatches = 0;
    for (int trial = 0; trial < 20000; ++trial) {
        std::array<double, 36> a{};
        for (const auto& rc : kStructure) {
            const double v = (unit(rng) < 0.5 ? -1.0 : 1.0) * std::pow(10.0, exponent(rng));
            a[static_cast<std::size_t>(rc[0] * 6 + rc[1])] = v;
        }
        for (int r = 0; r < 6; ++r) {
            double sum = 0.0;
            for (int c = 0; c < 6; ++c) sum += std::fabs(a[static_cast<std::size_t>(r * 6 + c)]);
            a[static_cast<std::size_t>(r * 7)] = (unit(rng) < 0.5 ? -1.0 : 1.0) * (sum + 1.0);
        }
        std::array<double, 6> b{};
        for (double& v : b) v = (unit(rng) - 0.5) * std::pow(10.0, exponent(rng));
        if (!sameSolve(a, b)) ++mismatches;
        if (trial < 6) {
            // A bad pivot at column `trial`: zero, NaN and infinite.
            for (double bad : {0.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
                std::array<double, 36> z = a;
                z[static_cast<std::size_t>(trial * 7)] = bad;
                CHECK(sameSolve(z, b));
            }
        }
    }
    CHECK(mismatches == 0);

    // The Jacobians of a loud burst's iterates (band 4, +9.5 dBV at 15 kHz, 48 kHz).
    const int band = 4;
    const lab::DetectorElements e = lab::detectorElementsForBand(band);
    const auto rest = lab::solveDetectorRest<lab::DriveNode::splitter>(e, lab::kReferenceSolverTolerances);
    lab::StepMode mode = lab::realtimeRestStepMode(e, rest, 48000.0);
    lab::RealtimeUnknowns x = lab::realtimeUnknownsFromRest(rest);
    lab::RealtimeSystem s{};
    lab::StringTableStats stats;
    int checked = 0;
    for (int n = 0; n < 1200; ++n) {
        const double drive = 6.0 * std::sin(2.0 * 3.14159265358979323846 * 15000.0 * n / 48000.0);
        const auto fixed = [drive](double l) noexcept { return lab::DriveSample{drive * (1.0 - 0.1 * l), -0.1 * drive}; };
        lab::evaluateRealtimeSystem(s, e, sharedStringTables(), stats, mode, fixed(x.node[L::line]), x);
        std::array<double, 6> b{};
        for (int i = 0; i < 6; ++i) b[static_cast<std::size_t>(i)] = -s.f[static_cast<std::size_t>(i)];
        CHECK(sameSolve(s.jac, b));
        ++checked;
        const lab::RealtimeNewtonOutcome out =
            lab::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, fixed, x, lab::RealtimeNewtonOptions{});
        REQUIRE(out.result == lab::RealtimeNewtonResult::converged);
        mode = lab::commitRealtimeStep(mode, e, x, fixed(x.node[L::line]).drive);
    }
    MESSAGE("random structured matrices 20000, burst Jacobians " << checked);
}

TEST_CASE("nonFiniteProbe is 0 for finite arrays and NaN otherwise") {
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    CHECK(lab::nonFiniteProbe(std::array<double, 3>{1.0, -1e308, 1e308}) == 0.0);
    CHECK(lab::nonFiniteProbe(std::array<double, 3>{0.0, -0.0, 5e-324}) == 0.0);
    CHECK(std::isnan(lab::nonFiniteProbe(std::array<double, 3>{1.0, inf, 2.0})));
    CHECK(std::isnan(lab::nonFiniteProbe(std::array<double, 3>{1.0, -inf, 2.0})));
    CHECK(std::isnan(lab::nonFiniteProbe(std::array<double, 3>{nan, 1.0, 2.0})));
}

TEST_CASE("an infinite drive slope, an infinite drive or a NaN drive is nonFiniteIterate on the first iteration") {
    const int band = 2;
    const lab::DetectorElements e = lab::detectorElementsForBand(band);
    const auto rest = lab::solveDetectorRest<lab::DriveNode::splitter>(e, lab::kReferenceSolverTolerances);
    const lab::StepMode mode = lab::realtimeRestStepMode(e, rest, 48000.0);
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    for (const lab::DriveSample d : {lab::DriveSample{0.5, inf}, lab::DriveSample{inf, 0.0}, lab::DriveSample{nan, 0.0}}) {
        lab::RealtimeUnknowns x = lab::realtimeUnknownsFromRest(rest);
        lab::RealtimeSystem s{};
        lab::StringTableStats stats;
        const auto law = [d](double) noexcept { return d; };
        const lab::RealtimeNewtonOutcome out = lab::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, law, x, {});
        CHECK(out.result == lab::RealtimeNewtonResult::nonFiniteIterate);
        CHECK(out.iterations == 1);
    }
}

TEST_CASE("the limiter's value and slope from one warm search equal clipIterate and clipSlope bit for bit") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::LimiterTable& t = sharedLimiterTables().band(band);
        const double top = t.drive.back();
        lab::RealtimeGainStage warm, cold;
        warm.prepare(band, 48000.0, sharedLimiterTables());
        cold.prepare(band, 48000.0, sharedLimiterTables());
        std::vector<double> seq;
        std::mt19937_64 rng(static_cast<unsigned>(band));
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        double v = 0.0;
        for (int k = 0; k < 4000; ++k) {
            v += (unit(rng) - 0.5) * 1e-3;
            seq.push_back(v);
        }
        for (int k = 0; k < 2000; ++k) seq.push_back((unit(rng) * 2.4 - 1.2) * top);
        for (std::size_t k = 0; k < t.drive.size(); k += 997) {
            seq.push_back(t.drive[k]);
            seq.push_back(-t.drive[k]);
        }
        for (double s : {top, -top, 0.0, top * (1.0 + 1e-15), 2.0 * top, 1e-300, t.drive[1], t.drive[t.drive.size() - 2]}) seq.push_back(s);
        int mismatches = 0;
        for (double s : seq) {
            const lab::ClipSample c = warm.clipIterateWithSlope(s);
            const double value = cold.clipIterate(s), slope = cold.clipSlope(s);
            if (std::memcmp(&c.value, &value, sizeof value) != 0 || std::memcmp(&c.slope, &slope, sizeof slope) != 0) ++mismatches;
        }
        CHECK(mismatches == 0);
        CHECK(warm.extendedEvaluations() == cold.extendedEvaluations());
        CHECK_FALSE(warm.limiterFailed());
    }
}

}  // TEST_SUITE
