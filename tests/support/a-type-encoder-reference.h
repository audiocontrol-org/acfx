// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-reference.h: the reference fixture as the equivalence tests read it, the
// tolerances the operator approved, and the check that reports the worst sample (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 14, decision 2).
//
// Models:
//   - loading tests/fixtures/a-type-encoder/adopted-model-reference/adopted-model-reference.json,
//     and checking its stamps against the three generated headers';
//   - the approved tolerances, per trace and channel (decision 2, operator 2026-12-16): 10 × the
//     lab's own sensitivity floor (no cap binding), the floors stored at full precision (%.17g)
//     as tests/core/a-type-encoder-sensitivity-floor-test.cpp prints them, so each tolerance is
//     the approved figure exactly. Where a floor is exactly 0 the tolerance is the band's
//     minimum: 10 × the floor of the same band's zero-signal replay, 8.88e-15 V in bands 1-2 and
//     4.44e-15 V in bands 3-4; the rest's d0 and Vbe0 take 2 × it, iE0 and iB0 it × gE and × gB
//     at rest;
//   - the check: the largest |C++ − fixture| over a channel, with its sample and both values,
//     printed pass or fail; a NaN on either side counts as the largest difference.
// Omits: recomputing the floors (Task 13's skipped case does, in about a minute); any tolerance
//   other than the approved table; criterion-level comparisons (plan B).
// Reference: the fixture's writer tools/a-type-encoder-research/scripts/cpp-reference*.ts and its
//   README beside the fixture.

#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "primitives/a-type-encoder/a-type-encoder-filter-tables.h"
#include "primitives/a-type-encoder/a-type-encoder-summing-tables.h"
#include "support/a-type-encoder-json.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <cstring>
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
    namespace gen = acfx::a_type_encoder::generated;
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

struct BurstFloor {
    int band;
    double levelDbv;
    std::array<double, 6> channels;
};

struct ReplayFloor {
    int band;
    bool zeroSignal;
    double inputDbv;  // unused when zeroSignal
    std::array<double, 4> channels;
};

// The lab's sensitivity floors, at full precision (%.17g), as Task 13's test prints them; the
// approved tolerance of each is 10 × it, the band's minimum where it is 0.
inline constexpr BurstFloor kBurstFloors[] = {
    // band, levelDbv: y, controlVolts, tp67, tp66, tp65, line
    {1, -60.0, {5.2041704279304213e-18, 0.0, 3.5527136788005009e-15, 3.1086244689504383e-15, 3.1086244689504383e-15, 0.0}},
    {1, -45.0, {5.5511151231257827e-17, 2.6645352591003757e-15, 1.4210854715202004e-14, 9.7699626167013776e-15, 9.7699626167013776e-15, 2.6645352591003757e-15}},
    {1, -30.0, {1.7238432903354806e-12, 9.3258734068513149e-14, 1.0628831148551399e-11, 5.2873261324748455e-12, 4.9023007875348412e-12, 9.3258734068513149e-14}},
    {1, -15.0, {5.4398152649071108e-13, 9.50350909079134e-14, 4.0678571622265736e-12, 1.9806378759312793e-12, 1.7337242752546445e-12, 9.50350909079134e-14}},
    {1, +0.0, {9.9298347322474001e-13, 2.1316282072803006e-13, 7.766232101857895e-12, 6.4366290075668076e-12, 5.6559201766503975e-12, 2.1316282072803006e-13}},
    {1, +9.5, {6.5969452123226802e-13, 2.5712765250318625e-13, 5.1780801868517301e-12, 4.5572434714813426e-12, 4.2232883856740955e-12, 2.5712765250318625e-13}},
    {2, -60.0, {4.5102810375396984e-17, 8.8817841970012523e-16, 6.2172489379008766e-15, 5.773159728050814e-15, 5.773159728050814e-15, 8.8817841970012523e-16}},
    {2, -45.0, {1.1102230246251565e-16, 1.7763568394002505e-15, 1.5099033134902129e-14, 8.4376949871511897e-15, 7.9936057773011271e-15, 1.7763568394002505e-15}},
    {2, -30.0, {9.5731755855865686e-13, 1.1590728377086634e-13, 7.4100725555581448e-12, 3.9026559761623503e-12, 3.4150460237469815e-12, 1.1590728377086634e-13}},
    {2, -15.0, {2.2915003228263231e-13, 6.3948846218409017e-14, 1.7932322293745528e-12, 1.3375967000683886e-12, 1.1608491945480637e-12, 6.3948846218409017e-14}},
    {2, +0.0, {3.5055292002539318e-14, 3.3750779948604759e-14, 2.7000623958883807e-13, 2.4336088699783431e-13, 2.2026824808563106e-13, 3.3750779948604759e-14}},
    {2, +9.5, {6.7723604502134549e-15, 8.1712414612411521e-14, 1.5631940186722204e-13, 1.4210854715202004e-13, 1.3855583347321954e-13, 8.1712414612411521e-14}},
    {3, -60.0, {1.9081958235744878e-17, 1.7763568394002505e-15, 3.9968028886505635e-15, 3.9968028886505635e-15, 3.5527136788005009e-15, 1.7763568394002505e-15}},
    {3, -45.0, {1.6653345369377348e-16, 6.2172489379008766e-15, 3.1086244689504383e-14, 2.2648549702353193e-14, 2.1760371282653068e-14, 6.2172489379008766e-15}},
    {3, -30.0, {1.0962064589392639e-12, 5.595524044110789e-14, 7.9021234000720142e-12, 3.9968028886505635e-12, 3.7956304765884852e-12, 5.595524044110789e-14}},
    {3, -15.0, {2.9604096951629799e-13, 5.5067062021407764e-14, 2.2870594307278225e-12, 1.1901590823981678e-12, 1.0604850331219495e-12, 5.5067062021407764e-14}},
    {3, +0.0, {2.6617597015388128e-14, 4.6185277824406512e-14, 2.1138646388862981e-13, 1.9895196601282805e-13, 1.865174681370263e-13, 4.6185277824406512e-14}},
    {3, +9.5, {1.1601830607332886e-14, 4.9737991503207013e-14, 9.2370555648813024e-14, 9.2370555648813024e-14, 9.2370555648813024e-14, 4.9737991503207013e-14}},
    {4, -60.0, {3.7296554733501353e-17, 8.8817841970012523e-16, 3.9968028886505635e-15, 3.1086244689504383e-15, 3.1086244689504383e-15, 8.8817841970012523e-16}},
    {4, -45.0, {9.7144514654701197e-17, 4.4408920985006262e-15, 1.9095836023552692e-14, 1.2878587085651816e-14, 1.2434497875801753e-14, 4.4408920985006262e-15}},
    {4, -30.0, {1.1623479956313076e-12, 7.460698725481052e-14, 8.4883211570740968e-12, 4.2668091282394016e-12, 4.0043524052180146e-12, 7.460698725481052e-14}},
    {4, -15.0, {1.2879974864432597e-13, 5.3290705182007514e-15, 9.6989083431253675e-13, 4.9382720135326963e-13, 4.8139270347746788e-13, 5.3290705182007514e-15}},
    {4, +0.0, {2.1163626406917047e-14, 1.4210854715202004e-14, 1.6342482922482304e-13, 1.4388490399142029e-13, 1.2878587085651816e-13, 1.4210854715202004e-14}},
    {4, +9.5, {3.3029134982598407e-15, 6.3948846218409017e-14, 9.9475983006414026e-14, 8.8817841970012523e-14, 8.8817841970012523e-14, 6.3948846218409017e-14}},
};

inline constexpr ReplayFloor kReplayFloors[] = {
    // band, zero signal, inputDbv: tp67, tp66, tp65, line
    {1, true, 0.0, {8.8817841970012523e-16, 4.4408920985006262e-16, 4.4408920985006262e-16, 0.0}},
    {1, false, -45.0, {4.2632564145606011e-14, 4.2188474935755949e-14, 4.0412118096355698e-14, 3.2862601528904634e-14}},
    {1, false, -40.0, {7.5051076464660582e-14, 7.3718808835110394e-14, 7.1054273576010019e-14, 4.8849813083506888e-14}},
    {1, false, -30.0, {4.7961634663806763e-14, 4.75175454539567e-14, 4.5741188614556449e-14, 3.907985046680551e-14}},
    {2, true, 0.0, {8.8817841970012523e-16, 4.4408920985006262e-16, 4.4408920985006262e-16, 0.0}},
    {2, false, -45.0, {5.3290705182007514e-14, 4.0856207306205761e-14, 3.9523939676655573e-14, 1.4210854715202004e-14}},
    {2, false, -40.0, {3.9968028886505635e-14, 3.5971225997855072e-14, 3.5083047578154947e-14, 2.1316282072803006e-14}},
    {2, false, -30.0, {8.7041485130612273e-14, 6.8389738316909643e-14, 6.6613381477509392e-14, 2.3980817331903381e-14}},
    {3, true, 0.0, {4.4408920985006262e-16, 4.4408920985006262e-16, 0.0, 0.0}},
    {3, false, -45.0, {4.0856207306205761e-14, 4.0412118096355698e-14, 3.8635761256955448e-14, 2.3980817331903381e-14}},
    {3, false, -40.0, {1.2301271112846734e-13, 1.1723955140041653e-13, 1.1368683772161603e-13, 1.021405182655144e-13}},
    {3, false, -30.0, {5.3290705182007514e-14, 5.4178883601707639e-14, 5.1958437552457326e-14, 3.1974423109204508e-14}},
    {4, true, 0.0, {4.4408920985006262e-16, 4.4408920985006262e-16, 4.4408920985006262e-16, 0.0}},
    {4, false, -45.0, {3.7747582837255322e-14, 3.7747582837255322e-14, 3.5971225997855072e-14, 2.3092638912203256e-14}},
    {4, false, -40.0, {5.9063864910058328e-14, 5.8175686490358203e-14, 5.6399329650957952e-14, 4.6185277824406512e-14}},
    {4, false, -30.0, {3.5971225997855072e-14, 3.4638958368304884e-14, 3.3306690738754696e-14, 2.1316282072803006e-14}},
};

// tp33, pin 8, pin 4, control voltages of bands 1-4.
inline constexpr std::array<double, 7> kStepFloors{5.2909066017292616e-16, 5.1392645347703159e-11, 1.0726758370438461e-10, 2.6645352591003757e-15, 5.6846971574486815e-11, 1.3322676295501878e-14, 7.9936057773011271e-15};

// The floor of each band's zero-signal replay (its largest channel, tp67): one ulp at the node
// voltages, 2^-50 V in bands 1-2 and 2^-51 V in bands 3-4.
inline double zeroSignalReplayFloor(int band) {
    if (band < 1 || band > 4) {
        throw std::invalid_argument("a-type-encoder reference: no band minimum for band " + std::to_string(band));
    }
    return band <= 2 ? 8.8817841970012523e-16 : 4.4408920985006262e-16;
}

// 10 × the band's zero-signal replay floor (8.88e-15 V in bands 1-2, 4.44e-15 V in bands 3-4).
inline double bandMinimum(int band) {
    return 10.0 * zeroSignalReplayFloor(band);
}

// The approved tolerance for a channel whose floor is `floor`: 10 × it, or the band's minimum.
inline double approved(double floor, int band) {
    return floor > 0.0 ? 10.0 * floor : bandMinimum(band);
}

// Throws unless exactly one entry matches.
inline const BurstFloor& burstFloor(int band, double levelDbv) {
    const BurstFloor* found = nullptr;
    int matches = 0;
    for (const BurstFloor& t : kBurstFloors) {
        if (t.band == band && t.levelDbv == levelDbv) {
            found = &t;
            ++matches;
        }
    }
    if (matches != 1) {
        throw std::invalid_argument("a-type-encoder reference: " + std::to_string(matches) +
                                    " approved floors for the burst of band " + std::to_string(band) + " at " +
                                    std::to_string(levelDbv) + " dBV (one expected)");
    }
    return *found;
}

// inputDbv: the fixture's value, null for the zero-signal replay. Throws unless exactly one entry matches.
inline const ReplayFloor& replayFloor(int band, const js::Document& inputDbv) {
    const ReplayFloor* found = nullptr;
    int matches = 0;
    for (const ReplayFloor& t : kReplayFloors) {
        if (t.band != band) continue;
        if (inputDbv.is_null() ? t.zeroSignal : (!t.zeroSignal && t.inputDbv == js::asDouble(inputDbv, "inputDbv"))) {
            found = &t;
            ++matches;
        }
    }
    if (matches != 1) {
        throw std::invalid_argument("a-type-encoder reference: " + std::to_string(matches) +
                                    " approved floors for the replay of band " + std::to_string(band) + " at " +
                                    inputDbv.dump() + " dBV (one expected)");
    }
    return *found;
}

// --- The check ----------------------------------------------------------------------------------

// The same 64 bits.
inline bool bitEqual(double a, double b) {
    std::uint64_t x = 0, y = 0;
    std::memcpy(&x, &a, sizeof x);
    std::memcpy(&y, &b, sizeof y);
    return x == y;
}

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
    REQUIRE(!fixture.empty());  // no vacuous pass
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
