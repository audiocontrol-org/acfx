// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-engine-hooks-test.cpp: the real-time engine's hooks for the core effect (plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 3; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.2, §6, §7, §8 and
// decisions 5-7).
//
// Models, each expectation from the plan or the design:
//   - all four compressors run (R6): an off band's compressor is prepared and stepped and only the
//     line network leaves it out, so its state (control voltage and detector nodes) equals, sample
//     for sample and bit for bit, that of a run in which the band is on (the compressor's input is
//     the band filter of the input low-pass, which no mask changes); pin 4 at the seven old masks
//     stays bit for bit with the frozen baseline (a-type-encoder-engine-baseline-test.cpp);
//   - every hook set explicitly to its reference position: bit for bit with the frozen baseline
//     (the seven old masks, both paths);
//   - band output gain g_n (design §4.2): scales y_n into the summing line after the detector tap.
//     At 0.5 on band 2 the control voltages are those of g = 1, bit for bit, and pin 8 equals a hand
//     computation: the generated line and addition networks (SummingStepper, the stock line
//     configuration) driven with the compressors' outputs, y_2 halved, to 1e-12 of the run's peak;
//   - Amount a (design §4.2): multiplies the tp61 term of pin 4. At 0, pin 4 is
//     kOutputSumGain·tp33 exactly; at 0 and 0.5 the control voltages are those of a = 1, bit for
//     bit; out of [0, 1] or not finite it is refused.
// Omits: the effect around the engine (Task 4 onwards).

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/summing-networks.h"
#include "support/a-type-encoder-engine-baseline.h"

#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {

namespace base = acfx::test_support::a_type_encoder_engine_baseline;
namespace lab = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;

constexpr std::array<bool, 4> kStudioTrick{false, false, true, true};

bool sameBits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// Each band's compressor state per sample: its control voltage and detector nodes.
struct CompressorTrace {
    std::array<std::vector<double>, 4> controlVolts, line, tp65;
};

template <class Configure>
CompressorTrace traceCompressors(double rate, const std::array<bool, 4>& mask, bool vector, const std::vector<double>& x,
                                 Configure configure) {
    lab::RealtimeEncoder enc;
    enc.prepare(rate, mask, base::liveLimiterTables(), base::liveStringTables(), lab::RealtimeNewtonOptions{},
                vector ? lab::RealtimeEnginePath::vector : lab::RealtimeEnginePath::scalar);
    configure(enc);
    CompressorTrace t;
    for (double v : x) {
        enc.processSample(v);
        for (int b = 1; b <= 4; ++b) {
            const auto& c = enc.compressor(b);
            t.controlVolts[static_cast<std::size_t>(b - 1)].push_back(c.controlVolts());
            t.line[static_cast<std::size_t>(b - 1)].push_back(c.lastSample().line);
            t.tp65[static_cast<std::size_t>(b - 1)].push_back(c.lastSample().tp65);
        }
    }
    REQUIRE(enc.status().ok());
    return t;
}
CompressorTrace traceCompressors(double rate, const std::array<bool, 4>& mask, bool vector, const std::vector<double>& x) {
    return traceCompressors(rate, mask, vector, x, [](lab::RealtimeEncoder&) {});
}

bool sameTrace(const std::vector<double>& a, const std::vector<double>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t n = 0; n < a.size(); ++n)
        if (!sameBits(a[n], b[n])) return false;
    return true;
}

// Every hook set explicitly to its reference position.
void setReferencePositions(lab::RealtimeEncoder& enc) {
    for (int b = 1; b <= 4; ++b) REQUIRE(enc.setBandOutputGain(b, 1.0));
    REQUIRE(enc.setAmount(1.0));
    REQUIRE(enc.setTimingFactor(1.0));
    for (int b = 1; b <= 4; ++b) REQUIRE(enc.setLinkedControlVolts(b, std::nan("")));
}

const gen::RateSummingTables& summingAt(double rate) {
    for (const gen::RateSummingTables& r : gen::kSummingTables)
        if (r.sampleRateHz == rate) return r;
    FAIL("no summing tables at " << rate);
    return gen::kSummingTables[0];
}

std::vector<bool> paths() {
    std::vector<bool> p{false};
    if (lab::vectorPathAvailable()) p.push_back(true);
    return p;
}

}  // namespace

TEST_SUITE("a-type-encoder engine hooks") {

TEST_CASE("all four compressors run: an off band's state equals the state of a run with it on, both paths") {
    for (bool vector : paths()) {
        for (double rate : {48000.0, 96000.0}) {
            CAPTURE(vector);
            CAPTURE(rate);
            const std::vector<double> x = base::renderInput(base::BaselineInput::c6Step, rate);
            const CompressorTrace off = traceCompressors(rate, kStudioTrick, vector, x);
            const CompressorTrace on = traceCompressors(rate, base::kStock, vector, x);
            for (std::size_t b = 0; b < 2; ++b) {
                CAPTURE(b + 1);
                CHECK(std::isfinite(off.controlVolts[b].back()));
                CHECK(sameTrace(off.controlVolts[b], on.controlVolts[b]));
                CHECK(sameTrace(off.line[b], on.line[b]));
                CHECK(sameTrace(off.tp65[b], on.tp65[b]));
            }
        }
    }
}

TEST_CASE("every hook at its reference position, set explicitly: bit for bit with the frozen baseline") {
    for (bool vector : paths()) {
        for (const auto& mask : base::kBaselineMasks) {
            CAPTURE(vector);
            CAPTURE(mask[0]);
            CAPTURE(mask[1]);
            CAPTURE(mask[2]);
            CAPTURE(mask[3]);
            const std::vector<double> x = base::renderInput(base::BaselineInput::c6Step, 48000.0);
            const base::EngineRun frozen = base::runFrozen(48000.0, mask, vector, x);
            const base::EngineRun live = base::runLive(48000.0, mask, vector, x, setReferencePositions);
            CHECK(base::firstDifference(live, frozen) == "");
        }
    }
}

TEST_CASE("band output gain refuses a band outside 1-4 and a gain that is negative or not finite") {
    lab::RealtimeEncoder enc;
    enc.prepare(48000.0, base::kStock, base::liveLimiterTables(), base::liveStringTables());
    CHECK_FALSE(enc.setBandOutputGain(0, 1.0));
    CHECK_FALSE(enc.setBandOutputGain(5, 1.0));
    CHECK_FALSE(enc.setBandOutputGain(1, -0.5));
    CHECK_FALSE(enc.setBandOutputGain(1, std::nan("")));
    CHECK_FALSE(enc.setBandOutputGain(1, INFINITY));
    CHECK(enc.setBandOutputGain(1, 0.0));
    CHECK(enc.bandOutputGain(1) == 0.0);
    CHECK(enc.bandOutputGain(2) == 1.0);
}

TEST_CASE("band output gain 0.5: control voltages unchanged, pin 8 the line network's of the halved output") {
    for (bool vector : paths()) {
        CAPTURE(vector);
        constexpr double rate = 48000.0;
        const std::vector<double> x = base::renderInput(base::BaselineInput::c3Ramp, rate);
        const auto halveBand2 = [](lab::RealtimeEncoder& e) { REQUIRE(e.setBandOutputGain(2, 0.5)); };
        const base::EngineRun scaled = base::runLive(rate, base::kStock, vector, x, halveBand2);
        // The reference run, recording each compressor's output.
        lab::RealtimeEncoder enc;
        enc.prepare(rate, base::kStock, base::liveLimiterTables(), base::liveStringTables(), lab::RealtimeNewtonOptions{},
                    vector ? lab::RealtimeEnginePath::vector : lab::RealtimeEnginePath::scalar);
        const gen::RateSummingTables& tables = summingAt(rate);
        lab::SummingStepper line, addition;
        line.prepare(tables.line[0]);
        addition.prepare(tables.addition);
        std::vector<double> handPin8;
        bool controlsSame = true;
        double peak = 0.0;
        for (std::size_t n = 0; n < x.size(); ++n) {
            enc.processSample(x[n]);
            std::array<double, 4> ys{};
            for (int b = 1; b <= 4; ++b) {
                ys[static_cast<std::size_t>(b - 1)] = enc.compressor(b).output();
                controlsSame = controlsSame && sameBits(enc.controlVolts(b), scaled.controlVolts[static_cast<std::size_t>(b - 1)][n]);
            }
            ys[1] *= 0.5;
            line.step(ys.data());
            const double lineIn = line.voltage(tables.line[0].line);
            addition.step(&lineIn);
            handPin8.push_back(addition.voltage(tables.addition.pin8));
            peak = std::fmax(peak, std::fabs(handPin8.back()));
        }
        REQUIRE(enc.status().ok());
        CHECK(controlsSame);
        double worst = 0.0;
        for (std::size_t n = 0; n < x.size(); ++n) worst = std::fmax(worst, std::fabs(scaled.taps[1][n] - handPin8[n]));
        MESSAGE("band gain 0.5: worst |pin 8 - hand| " << worst << " V, peak " << peak << " V");
        CHECK(peak > 0.0);
        CHECK(worst <= 1e-12 * peak);
    }
}

TEST_CASE("Amount refuses a value outside 0-1 or not finite") {
    lab::RealtimeEncoder enc;
    enc.prepare(48000.0, base::kStock, base::liveLimiterTables(), base::liveStringTables());
    CHECK(enc.amount() == 1.0);
    CHECK_FALSE(enc.setAmount(-0.01));
    CHECK_FALSE(enc.setAmount(1.01));
    CHECK_FALSE(enc.setAmount(std::nan("")));
    CHECK(enc.amount() == 1.0);
    CHECK(enc.setAmount(0.0));
    CHECK(enc.amount() == 0.0);
}

TEST_CASE("Amount 0: pin 4 is the direct branch alone, the control voltages do not depend on Amount") {
    for (bool vector : paths()) {
        CAPTURE(vector);
        constexpr double rate = 48000.0;
        const std::vector<double> x = base::renderInput(base::BaselineInput::c3Ramp, rate);
        const base::EngineRun full = base::runLive(rate, kStudioTrick, vector, x);
        const base::EngineRun none =
            base::runLive(rate, kStudioTrick, vector, x, [](lab::RealtimeEncoder& e) { REQUIRE(e.setAmount(0.0)); });
        const base::EngineRun half =
            base::runLive(rate, kStudioTrick, vector, x, [](lab::RealtimeEncoder& e) { REQUIRE(e.setAmount(0.5)); });
        REQUIRE(none.failure == 0);
        bool direct = true, differs = false;
        for (std::size_t n = 0; n < x.size(); ++n) {
            direct = direct && sameBits(none.taps[2][n], gen::kOutputSumGain * none.taps[0][n]);
            differs = differs || !sameBits(half.taps[2][n], full.taps[2][n]);
        }
        CHECK(direct);
        CHECK(differs);
        for (std::size_t b = 0; b < 4; ++b) {
            CAPTURE(b + 1);
            CHECK(sameTrace(none.controlVolts[b], full.controlVolts[b]));
            CHECK(sameTrace(half.controlVolts[b], full.controlVolts[b]));
        }
    }
}

}  // TEST_SUITE
