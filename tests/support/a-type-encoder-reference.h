#pragma once

// a-type-encoder-reference.h: the reference fixture as the equivalence tests read it, the
// tolerances the operator approved, and the check that reports the worst sample (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 14, decision 2).
//
// Models:
//   - loading tests/fixtures/a-type-encoder/adopted-model-reference/adopted-model-reference.json,
//     and checking its stamps against the three generated headers';
//   - the approved tolerances, per trace and channel: the Task 13 proposals (10 × the lab's own
//     sensitivity floor, no cap binding) as tests/core/a-type-encoder-sensitivity-floor-test.cpp
//     printed them (3 significant digits; run of 979b584). Where a proposal is 0 (the floor was
//     exactly 0) the tolerance is the band's minimum: 10 × the floor of the same band's
//     zero-signal replay, 8.88e-15 V in bands 1-2 and 4.44e-15 V in bands 3-4; the rest's d0 and
//     Vbe0 take 2 × it, iE0 and iB0 it × gE and × gB at rest (operator, 2026-12-16);
//   - the check: the largest |C++ − fixture| over a channel, with its sample and both values,
//     printed pass or fail; a NaN on either side counts as the largest difference.
// Omits: recomputing the floors (Task 13's skipped case does, in about a minute); any tolerance
//   other than the approved table; criterion-level comparisons (plan B).
// Reference: the fixture's writer tools/a-type-encoder-research/scripts/cpp-reference*.ts and its
//   README beside the fixture.

#include "labs/a-type-encoder/a-type-encoder-card-parameters.h"
#include "labs/a-type-encoder/a-type-encoder-filter-tables.h"
#include "labs/a-type-encoder/a-type-encoder-summing-tables.h"
#include "support/a-type-encoder-json.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::test_support::a_type_encoder_reference {

namespace js = acfx::test_support::json;

inline const std::string& fixturePath() {
    static const std::string path = std::string(ACFX_A_TYPE_ENCODER_FIXTURE_DIR) + "/adopted-model-reference.json";
    return path;
}

// The fixture's stamps against every generated header's: the lab and the fixture come from one
// reference model and one generator.
inline void checkStamps(const js::Document& fixture) {
    namespace gen = acfx::labs::a_type_encoder::generated;
    const js::Document& stamps = js::member(fixture, "stamps", "fixture");
    const auto agree = [&](const char* key, const char* card, const char* filters, const char* summing) {
        const std::string value = js::stringMember(stamps, key, "fixture.stamps");
        CAPTURE(key);
        CHECK(value == card);
        CHECK(value == filters);
        CHECK(value == summing);
    };
    agree("modelFingerprint", gen::card_parameters_stamps::kModelFingerprint, gen::filter_tables_stamps::kModelFingerprint,
          gen::summing_tables_stamps::kModelFingerprint);
    agree("generatorSha256", gen::card_parameters_stamps::kGeneratorSha256, gen::filter_tables_stamps::kGeneratorSha256,
          gen::summing_tables_stamps::kGeneratorSha256);
    agree("coefficientSha256", gen::card_parameters_stamps::kCoefficientSha256, gen::filter_tables_stamps::kCoefficientSha256,
          gen::summing_tables_stamps::kCoefficientSha256);
    agree("cardValuesSha256", gen::card_parameters_stamps::kCardValuesSha256, gen::filter_tables_stamps::kCardValuesSha256,
          gen::summing_tables_stamps::kCardValuesSha256);
    agree("gainLawFitSha256", gen::card_parameters_stamps::kGainLawFitSha256, gen::filter_tables_stamps::kGainLawFitSha256,
          gen::summing_tables_stamps::kGainLawFitSha256);
}

// --- The approved tolerances --------------------------------------------------------------------

struct BurstTolerance {
    int band;
    double levelDbv;
    std::array<double, 6> channels;
};

struct ReplayTolerance {
    int band;
    bool zeroSignal;
    double inputDbv;  // unused when zeroSignal
    std::array<double, 4> channels;
};

// Proposals as Task 13 printed them; 0 marks a floor of exactly 0 (the band's minimum applies).
inline constexpr BurstTolerance kBurstTolerances[] = {
    // band, levelDbv: y, controlVolts, tp67, tp66, tp65, line
    {1, -60.0, {5.2e-17, 0.0, 3.55e-14, 3.11e-14, 3.11e-14, 0.0}},
    {1, -45.0, {5.55e-16, 2.66e-14, 1.42e-13, 9.77e-14, 9.77e-14, 2.66e-14}},
    {1, -30.0, {1.72e-11, 9.33e-13, 1.06e-10, 5.29e-11, 4.9e-11, 9.33e-13}},
    {1, -15.0, {5.44e-12, 9.5e-13, 4.07e-11, 1.98e-11, 1.73e-11, 9.5e-13}},
    {1, +0.0, {9.93e-12, 2.13e-12, 7.77e-11, 6.44e-11, 5.66e-11, 2.13e-12}},
    {1, +9.5, {6.6e-12, 2.57e-12, 5.18e-11, 4.56e-11, 4.22e-11, 2.57e-12}},
    {2, -60.0, {4.51e-16, 8.88e-15, 6.22e-14, 5.77e-14, 5.77e-14, 8.88e-15}},
    {2, -45.0, {1.11e-15, 1.78e-14, 1.51e-13, 8.44e-14, 7.99e-14, 1.78e-14}},
    {2, -30.0, {9.57e-12, 1.16e-12, 7.41e-11, 3.9e-11, 3.42e-11, 1.16e-12}},
    {2, -15.0, {2.29e-12, 6.39e-13, 1.79e-11, 1.34e-11, 1.16e-11, 6.39e-13}},
    {2, +0.0, {3.51e-13, 3.38e-13, 2.7e-12, 2.43e-12, 2.2e-12, 3.38e-13}},
    {2, +9.5, {6.77e-14, 8.17e-13, 1.56e-12, 1.42e-12, 1.39e-12, 8.17e-13}},
    {3, -60.0, {1.91e-16, 1.78e-14, 4e-14, 4e-14, 3.55e-14, 1.78e-14}},
    {3, -45.0, {1.67e-15, 6.22e-14, 3.11e-13, 2.26e-13, 2.18e-13, 6.22e-14}},
    {3, -30.0, {1.1e-11, 5.6e-13, 7.9e-11, 4e-11, 3.8e-11, 5.6e-13}},
    {3, -15.0, {2.96e-12, 5.51e-13, 2.29e-11, 1.19e-11, 1.06e-11, 5.51e-13}},
    {3, +0.0, {2.66e-13, 4.62e-13, 2.11e-12, 1.99e-12, 1.87e-12, 4.62e-13}},
    {3, +9.5, {1.16e-13, 4.97e-13, 9.24e-13, 9.24e-13, 9.24e-13, 4.97e-13}},
    {4, -60.0, {3.73e-16, 8.88e-15, 4e-14, 3.11e-14, 3.11e-14, 8.88e-15}},
    {4, -45.0, {9.71e-16, 4.44e-14, 1.91e-13, 1.29e-13, 1.24e-13, 4.44e-14}},
    {4, -30.0, {1.16e-11, 7.46e-13, 8.49e-11, 4.27e-11, 4e-11, 7.46e-13}},
    {4, -15.0, {1.29e-12, 5.33e-14, 9.7e-12, 4.94e-12, 4.81e-12, 5.33e-14}},
    {4, +0.0, {2.12e-13, 1.42e-13, 1.63e-12, 1.44e-12, 1.29e-12, 1.42e-13}},
    {4, +9.5, {3.3e-14, 6.39e-13, 9.95e-13, 8.88e-13, 8.88e-13, 6.39e-13}},
};

inline constexpr ReplayTolerance kReplayTolerances[] = {
    // band, zero signal, inputDbv: tp67, tp66, tp65, line
    {1, true, 0.0, {8.88e-15, 4.44e-15, 4.44e-15, 0.0}},
    {1, false, -45.0, {4.26e-13, 4.22e-13, 4.04e-13, 3.29e-13}},
    {1, false, -40.0, {7.51e-13, 7.37e-13, 7.11e-13, 4.88e-13}},
    {1, false, -30.0, {4.8e-13, 4.75e-13, 4.57e-13, 3.91e-13}},
    {2, true, 0.0, {8.88e-15, 4.44e-15, 4.44e-15, 0.0}},
    {2, false, -45.0, {5.33e-13, 4.09e-13, 3.95e-13, 1.42e-13}},
    {2, false, -40.0, {4e-13, 3.6e-13, 3.51e-13, 2.13e-13}},
    {2, false, -30.0, {8.7e-13, 6.84e-13, 6.66e-13, 2.4e-13}},
    {3, true, 0.0, {4.44e-15, 4.44e-15, 0.0, 0.0}},
    {3, false, -45.0, {4.09e-13, 4.04e-13, 3.86e-13, 2.4e-13}},
    {3, false, -40.0, {1.23e-12, 1.17e-12, 1.14e-12, 1.02e-12}},
    {3, false, -30.0, {5.33e-13, 5.42e-13, 5.2e-13, 3.2e-13}},
    {4, true, 0.0, {4.44e-15, 4.44e-15, 4.44e-15, 0.0}},
    {4, false, -45.0, {3.77e-13, 3.77e-13, 3.6e-13, 2.31e-13}},
    {4, false, -40.0, {5.91e-13, 5.82e-13, 5.64e-13, 4.62e-13}},
    {4, false, -30.0, {3.6e-13, 3.46e-13, 3.33e-13, 2.13e-13}},
};

// tp33, pin 8, pin 4, control voltages of bands 1-4.
inline constexpr std::array<double, 7> kStepTolerances{5.29e-15, 5.14e-10, 1.07e-09, 2.66e-14, 5.68e-10, 1.33e-13, 7.99e-14};

// 10 × the floor of the band's zero-signal replay (its largest channel, tp67: 8.88e-16 V in bands
// 1-2, 4.44e-16 V in bands 3-4).
inline double bandMinimum(int band) {
    if (band < 1 || band > 4) {
        throw std::invalid_argument("a-type-encoder reference: no band minimum for band " + std::to_string(band));
    }
    return band <= 2 ? 8.88e-15 : 4.44e-15;
}

inline double approved(double proposal, int band) {
    return proposal > 0.0 ? proposal : bandMinimum(band);
}

inline const BurstTolerance& burstTolerance(int band, double levelDbv) {
    for (const BurstTolerance& t : kBurstTolerances) {
        if (t.band == band && t.levelDbv == levelDbv) return t;
    }
    throw std::invalid_argument("a-type-encoder reference: no approved tolerance for the burst of band " +
                                std::to_string(band) + " at " + std::to_string(levelDbv) + " dBV");
}

// inputDbv: the fixture's value, null for the zero-signal replay.
inline const ReplayTolerance& replayTolerance(int band, const js::Document& inputDbv) {
    for (const ReplayTolerance& t : kReplayTolerances) {
        if (t.band != band) continue;
        if (inputDbv.is_null() ? t.zeroSignal : (!t.zeroSignal && t.inputDbv == js::asDouble(inputDbv, "inputDbv"))) return t;
    }
    throw std::invalid_argument("a-type-encoder reference: no approved tolerance for the replay of band " +
                                std::to_string(band) + " at " + inputDbv.dump() + " dBV");
}

// --- The check ----------------------------------------------------------------------------------

struct Worst {
    double difference = 0.0;
    long sample = -1;
    double lab = 0.0;
    double fixture = 0.0;
};

// Folds |lab − fixture| at one sample into the worst; NaN on either side is the largest.
inline void fold(Worst& w, long sample, double lab, double fixture) {
    const double d = std::fabs(lab - fixture);
    const double ranked = std::isnan(d) ? HUGE_VAL : d;
    if (w.sample < 0 || ranked > (std::isnan(w.difference) ? HUGE_VAL : w.difference)) {
        w = Worst{d, sample, lab, fixture};
    }
}

inline Worst worstOf(const std::vector<double>& lab, const std::vector<double>& fixture, const std::vector<long>& samples) {
    REQUIRE(lab.size() == fixture.size());
    REQUIRE(lab.size() == samples.size());
    Worst w;
    for (std::size_t i = 0; i < lab.size(); ++i) fold(w, samples[i], lab[i], fixture[i]);
    return w;
}

// Prints the channel's worst difference against its tolerance, pass or fail, and checks it.
inline void report(const std::string& trace, const char* channel, const Worst& w, double tolerance) {
    const bool pass = w.difference <= tolerance;  // false for NaN
    std::printf("  %-26s %-12s worst %10.3g  tolerance %10.3g  ratio %6.3f  sample %6ld  lab %.17g  fixture %.17g  %s\n",
                trace.c_str(), channel, w.difference, tolerance, w.difference / tolerance, w.sample, w.lab, w.fixture,
                pass ? "ok" : "FAIL");
    CAPTURE(trace);
    CAPTURE(channel);
    CAPTURE(w.sample);
    CHECK(w.difference <= tolerance);
}

}  // namespace acfx::test_support::a_type_encoder_reference
