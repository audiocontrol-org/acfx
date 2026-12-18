// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-vector-path-test.cpp: the AVX2 four-band path against the scalar path
// (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, "The AVX2 four-band
// path"; design §4a).
//
// Models, each expectation from the plan:
//   - dispatch at prepare: automatic, the default (operator, 2026-12-16), takes the vector path
//     exactly where vectorPathAvailable() is true, scalar never does, and a vector request where it is not available is refused (std::
//     invalid_argument) leaving the encoder notPrepared;
//   - decision 7 per lane: the four bands in lockstep, lane 2 fed a NaN at sample 300, lane 3 a
//     drive far beyond the limiter table (1e6 V) from sample 500, lane 4 prepared with a cap of 1
//     iteration on a loud burst; each lane's status, by value (failure, sample, Newton iterations,
//     pivot, value), equals the scalar compressor's on the same input and options, and lane 1,
//     which does not fail, runs on (its output within decision 2's bound of the scalar one);
//   - vector ≡ scalar within decision 2's bound (8.7e-4 of the peak) on Task 6's default set at
//     48 kHz: every band run (each band alone in its lane) on y, and every band set (the encoder) on
//     tp33, pin 8 and pin 4, on the runs where both paths run the whole input; the statuses equal;
//     the worst ε is printed;
//   - no allocation: the encoder on the vector path, stock and band 2 alone, over a loud burst
//     and silence (Task 8's sentinel, reset just before);
//   - on a machine without AVX2 and FMA (or a build without the region) the tests skip, saying so.
// Omits: the comparison with the lab (a-type-encoder-realtime-fidelity-test.cpp's vector cases);
//   timing (Task 7).
// Reference: core/primitives/a-type-encoder/realtime-vector-newton.h, realtime-encoder.h.

#include <doctest/doctest.h>

#include "support/a-type-encoder-realtime-comparison.h"
#include "support/allocation-sentinel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace {

namespace lab = acfx::a_type_encoder;
namespace cmp = acfx::test_support::a_type_encoder_comparison;
using acfx::test::AllocationSentinel;

constexpr double kBound = 8.7e-4;

const lab::LimiterTables& limiterTables() {
    static const lab::LimiterTables t = [] {
        lab::LimiterTables x;
        x.build();
        return x;
    }();
    return t;
}

const lab::StringTables& stringTables() {
    static const lab::StringTables t = [] {
        lab::StringTables x;
        x.build();
        return x;
    }();
    return t;
}

bool skipWithoutVectorPath() {
    if (lab::vectorPathAvailable()) return false;
    std::printf("SKIPPED: the AVX2 four-band path is not available here (no AVX2 and FMA, or not x86 GCC/Clang)\n");
    return true;
}

void checkSameStatus(const lab::SolveStatus& a, const lab::SolveStatus& b) {
    CHECK(static_cast<int>(a.failure) == static_cast<int>(b.failure));
    CHECK(a.band == b.band);
    CHECK(a.sampleIndex == b.sampleIndex);
    CHECK(a.newtonIterations == b.newtonIterations);
    CHECK(a.pivotColumn == b.pivotColumn);
    if (std::isnan(a.value) || std::isnan(b.value)) {
        CHECK(std::isnan(a.value) == std::isnan(b.value));
    } else {
        CHECK(a.value == doctest::Approx(b.value).epsilon(1e-6));
    }
}

}  // namespace

TEST_SUITE("a-type-encoder real-time vector path") {

TEST_CASE("the path is chosen at prepare: automatic where available, a refused vector request leaves notPrepared") {
    lab::RealtimeEncoder enc;
    // The default is automatic (operator, 2026-12-16).
    enc.prepare(48000.0, cmp::kStock, limiterTables(), stringTables());
    CHECK(enc.vectorPath() == lab::vectorPathAvailable());
    enc.prepare(48000.0, cmp::kStock, limiterTables(), stringTables(), lab::RealtimeNewtonOptions{}, lab::RealtimeEnginePath::scalar);
    CHECK_FALSE(enc.vectorPath());
    enc.prepare(48000.0, cmp::kStock, limiterTables(), stringTables(), lab::RealtimeNewtonOptions{}, lab::RealtimeEnginePath::automatic);
    CHECK(enc.vectorPath() == lab::vectorPathAvailable());
    if (lab::vectorPathAvailable()) {
        enc.prepare(48000.0, cmp::kStock, limiterTables(), stringTables(), lab::RealtimeNewtonOptions{}, lab::RealtimeEnginePath::vector);
        CHECK(enc.vectorPath());
        CHECK(enc.status().ok());
    } else {
        CHECK_THROWS_AS(enc.prepare(48000.0, cmp::kStock, limiterTables(), stringTables(), lab::RealtimeNewtonOptions{},
                                    lab::RealtimeEnginePath::vector),
                        std::invalid_argument);
        CHECK(enc.status().first.failure == lab::SolveFailure::notPrepared);
    }
}

TEST_CASE("decision 7 per lane: each lane's failure equals the scalar compressor's, by value") {
    if (skipWithoutVectorPath()) return;
#if ACFX_A_TYPE_ENCODER_VECTOR_PATH
    const double rate = 48000.0;
    const std::size_t n = 1200;
    std::array<std::vector<double>, 4> x;
    for (std::size_t b = 0; b < 4; ++b) {
        x[b].resize(n);
        for (std::size_t i = 0; i < n; ++i) x[b][i] = 2.0 * std::sin(2.0 * M_PI * (300.0 + 1000.0 * b) * i / rate);
    }
    x[1][300] = std::nan("");
    for (std::size_t i = 500; i < n; ++i) x[2][i] = 1e6;
    std::array<lab::RealtimeNewtonOptions, 4> options{};
    options[3].maxIterations = 1;
    options[3].rescueMaxIterations = 1;  // the rescue (design §4b) capped too, so both fail
    std::array<lab::RealtimeBandCompressor<>, 4> vec, ref;
    std::array<lab::RealtimeLaneCompressor*, 4> lanes{};
    for (int b = 0; b < 4; ++b) {
        vec[static_cast<std::size_t>(b)].prepare(b + 1, rate, limiterTables(), stringTables(), options[static_cast<std::size_t>(b)]);
        ref[static_cast<std::size_t>(b)].prepare(b + 1, rate, limiterTables(), stringTables(), options[static_cast<std::size_t>(b)]);
        lanes[static_cast<std::size_t>(b)] = &vec[static_cast<std::size_t>(b)];
    }
    const lab::VectorLaneConstants constants = lab::vectorLaneConstants(lanes);
    double worst = 0.0, peak = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        std::array<double, 4> xs{x[0][i], x[1][i], x[2][i], x[3][i]}, ys{};
        lab::lanes::realtimeVectorStep(lanes, constants, stringTables(), xs.data(), ys.data());
        const double y0 = ref[0].step(x[0][i]);
        for (std::size_t b = 1; b < 4; ++b) {
            const double yr = ref[b].step(x[b][i]);
            CHECK((std::isnan(ys[b]) == std::isnan(yr)));
        }
        worst = std::max(worst, std::fabs(ys[0] - y0));
        peak = std::max(peak, std::fabs(y0));
    }
    for (std::size_t b = 0; b < 4; ++b) {
        CAPTURE(b);
        checkSameStatus(vec[b].status(), ref[b].status());
    }
    CHECK(vec[0].status().ok());
    CHECK(vec[1].status().failure == lab::SolveFailure::nonFiniteIterate);
    CHECK(vec[2].status().failure == lab::SolveFailure::limiterDriveBeyondTable);
    CHECK(vec[3].status().failure == lab::SolveFailure::notConverged);
    std::printf("vector path, decision 7 per lane: lane 1 runs on, ε %.2e against the scalar path\n", worst / peak);
    CHECK(worst <= kBound * peak);
#endif
}

TEST_CASE("vector equals scalar within decision 2's bound on Task 6's default set at 48 kHz") {
    if (skipWithoutVectorPath()) return;
    std::vector<cmp::Group> groups = cmp::edgeCases(48000.0, limiterTables());
    for (const cmp::Group& g : cmp::stepsAndToggles(48000.0)) groups.push_back(g);
    double worstY = 0.0, worstTap = 0.0;
    int compared = 0;
    for (const cmp::Group& g : groups) {
        CAPTURE(g.name);
        const std::vector<double> pin10 = cmp::render(g.segments, g.rateHz);
        std::array<bool, 4> needed{};
        for (const cmp::BandSet& on : g.bandSets)
            for (std::size_t b = 0; b < 4; ++b) needed[b] = needed[b] || on[b];
        for (int b = 1; b <= 4; ++b) {
            if (!needed[static_cast<std::size_t>(b - 1)]) continue;
            const std::vector<double> x = cmp::bandInput(b, g.rateHz, pin10);
            cmp::EngineBand es, ev;
            const cmp::Trace s = cmp::runEngineBand(b, g.rateHz, x, limiterTables(), stringTables(), true, es);
            const cmp::Trace v = cmp::runEngineBand(b, g.rateHz, x, limiterTables(), stringTables(), true, ev, lab::RealtimeEnginePath::vector);
            checkSameStatus(v.status, s.status);
            if (s.status.ok() && v.status.ok()) {
                worstY = std::max(worstY, cmp::epsilonOf(v.y, s.y));
                ++compared;
            }
        }
        for (const cmp::BandSet& on : g.bandSets) {
            double ns = 0.0;
            const cmp::Taps s = cmp::runEngineSet(on, g.rateHz, pin10, limiterTables(), stringTables(), true, ns);
            const cmp::Taps v = cmp::runEngineSet(on, g.rateHz, pin10, limiterTables(), stringTables(), true, ns, lab::RealtimeEnginePath::vector);
            checkSameStatus(v.status.first, s.status.first);
            if (s.status.ok() && v.status.ok()) {
                for (std::size_t c = 0; c < 3; ++c) worstTap = std::max(worstTap, cmp::epsilonOf(v.v[c], s.v[c]));
                ++compared;
            }
        }
    }
    std::printf("vector against scalar, 48 kHz default set: %d runs compared; worst ε y %.2e, taps %.2e\n", compared, worstY, worstTap);
    CHECK(compared > 0);
    CHECK(worstY <= kBound);
    CHECK(worstTap <= kBound);
}

TEST_CASE("the vector path allocates nothing in its audio path") {
    if (skipWithoutVectorPath()) return;
    for (const cmp::BandSet& on : {cmp::kStock, cmp::BandSet{false, true, false, false}}) {
        lab::RealtimeEncoder enc;
        enc.prepare(48000.0, on, limiterTables(), stringTables(), lab::RealtimeNewtonOptions{}, lab::RealtimeEnginePath::vector);
        const std::vector<double> pin10 = cmp::render({{0.1, 9.5, 15000.0}, {0.05, std::nan(""), 15000.0}}, 48000.0);
        std::vector<double> a(pin10.size()), b(pin10.size()), c(pin10.size());
        AllocationSentinel::reset();
        const bool ok = enc.process(acfx::span<const double>(pin10.data(), pin10.size()), acfx::span<double>(a.data(), a.size()),
                                    acfx::span<double>(b.data(), b.size()), acfx::span<double>(c.data(), c.size()));
        const std::size_t allocations = AllocationSentinel::allocations();
        CHECK(ok);
        CHECK(enc.status().ok());
        CHECK(allocations == 0);
    }
}

}  // TEST_SUITE
