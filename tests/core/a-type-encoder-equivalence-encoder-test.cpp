// a-type-encoder-equivalence-encoder-test.cpp: the C++ lab's whole encoder against the TypeScript
// reference fixture's level step (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md,
// Task 14).
//
// Models: the stock encoder (all four bands on, 48 kHz) driven with the fixture's pin 10 (a 1 kHz
//   tone stepping from −50 to −30 dBV at sample 12000, 36000 samples), compared at every sample on
//   tp33, pin 8, pin 4 and the four control voltages, each within its approved tolerance
//   (support/a-type-encoder-reference.h). Every channel's worst difference is printed, pass or fail.
// Omits: other band selections and rates (the fixture records the stock encoder only).

#include <doctest/doctest.h>

#include "labs/a-type-encoder/encoder.h"
#include "labs/a-type-encoder/limiter-tables.h"
#include "support/a-type-encoder-reference.h"

#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

}  // namespace

TEST_SUITE("a-type-encoder equivalence") {

TEST_CASE("equivalence: the encoder's level step against the fixture") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    const js::Document& step = js::member(doc, "step", "fixture");
    REQUIRE(js::doubleMember(step, "sampleRateHz", "step") == 48000.0);
    const js::Document& bandsOn = js::asArray(js::member(step, "bandsOn", "step"), "step.bandsOn");
    REQUIRE(bandsOn.size() == 4);
    std::array<bool, 4> on{};
    for (std::size_t b = 0; b < 4; ++b) {
        REQUIRE(bandsOn[b].is_boolean());
        on[b] = bandsOn[b].get<bool>();
        CHECK(on[b]);  // the stock encoder
    }
    const std::vector<double> pin10 = js::asDoubleArray(js::member(step, "pin10", "step"), "step.pin10");
    REQUIRE(pin10.size() == static_cast<std::size_t>(js::integerMember(step, "samples", "step")));
    lab::LimiterTables tables;
    tables.build();
    lab::Encoder enc;
    enc.prepare(48000.0, on, tables, lab::kReferenceSolverTolerances);
    std::array<std::vector<double>, 7> got;
    std::vector<long> index(pin10.size());
    for (std::size_t n = 0; n < pin10.size(); ++n) {
        const lab::EncoderTaps taps = enc.processSample(pin10[n]);
        const std::array<double, 7> v{taps.tp33,           taps.pin8,           taps.pin4,          enc.controlVolts(1),
                                      enc.controlVolts(2), enc.controlVolts(3), enc.controlVolts(4)};
        for (std::size_t c = 0; c < 7; ++c) got[c].push_back(v[c]);
        index[n] = static_cast<long>(n);
    }
    CHECK(enc.status().ok());

    const js::Document& control = js::asArray(js::member(step, "controlVolts", "step"), "step.controlVolts");
    REQUIRE(control.size() == 4);
    const std::array<const char*, 7> names{"tp33", "pin8", "pin4", "ctl1", "ctl2", "ctl3", "ctl4"};
    std::printf("Step (stock, 48 kHz, every sample):\n");
    for (std::size_t c = 0; c < 7; ++c) {
        const std::vector<double> want =
            c < 3 ? js::asDoubleArray(js::member(step, names[c], "step"), std::string("step.") + names[c])
                  : js::asDoubleArray(control[c - 3], "step.controlVolts[" + std::to_string(c - 3) + "]");
        // The step mixes all four bands: a zero proposal would take the tightest band minimum,
        // but none of the step's proposals is 0.
        REQUIRE(ref::kStepTolerances[c] > 0.0);
        ref::report("step", names[c], ref::worstOf(got[c], want, index), ref::kStepTolerances[c]);
    }
}

}  // TEST_SUITE
