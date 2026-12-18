// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-line-configurations-test.cpp: all 16 band combinations as generated line
// configurations, under the band-off rule (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 2; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md decision 5).
//
// Models, each expectation from the design or the research:
//   - the generated configurations are the 16 band masks, each once; the seven generated before
//     the plan keep their order and indices (stock, studio trick, all off, each band alone), so
//     their tables and the engine's choice of them are unchanged;
//   - each configuration's class (design record §5a): stock (all on) is the hardware-reference
//     baseline; every other combination, the studio trick included, is Estimated;
//   - the band-off rule (docs/a-type-encoder/research/block-model.md, "The band-off rule"): an
//     off band's mixing resistor Rn09 leaves the line, which keeps its load, so at DC the line
//     takes G_n / (Σ_on G + G_L) of an on band's output and nothing of an off band's
//     (summing-network.ts lineNetlist: G_n = 1/Rn09 from the card parameters, G_L = 51.391 µS).
//     Checked at 48 and 176.4 kHz by stepping each generated table to its steady state with a unit
//     input on one band at a time, to 1e-12 V (the one-band-alone test's bound,
//     a-type-encoder-encoder-test.cpp);
//   - every mask prepares and runs (0.02 s of a −20 dBV 1 kHz sine, status ok, every tap finite) at
//     every generated rate, on the scalar and the vector path of the real-time engine.
// Omits: the seven old configurations' bit-identity (a-type-encoder-engine-baseline-test.cpp);
//   the lab encoder at every mask and rate (a-type-encoder-rates-test.cpp).

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/realtime-encoder.h"

#include <array>
#include <cmath>
#include <set>
#include <string>

namespace {

namespace lab = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;

constexpr double kPi = 3.14159265358979323846;
constexpr double kLineLoadSiemens = 51.391e-6;  // summing-network.ts LINE_LOAD_SIEMENS

std::array<bool, 4> maskOf(int c) {
    std::array<bool, 4> on{};
    for (int b = 0; b < 4; ++b) on[static_cast<std::size_t>(b)] = gen::kLineConfigurationBandsOn[c][b];
    return on;
}

std::string named(const std::array<bool, 4>& on) {
    std::string s;
    for (bool b : on) s += b ? "1" : "0";
    return s;
}

const lab::LimiterTables& limiterTables() {
    static const lab::LimiterTables t = [] {
        lab::LimiterTables v;
        v.build();
        return v;
    }();
    return t;
}

const lab::StringTables& stringTables() {
    static const lab::StringTables t = [] {
        lab::StringTables v;
        v.build();
        return v;
    }();
    return t;
}

const gen::RateSummingTables& summingAt(double rate) {
    for (const gen::RateSummingTables& r : gen::kSummingTables)
        if (r.sampleRateHz == rate) return r;
    FAIL("no summing tables at " << rate);
    return gen::kSummingTables[0];
}

}  // namespace

TEST_SUITE("a-type-encoder line configurations") {

TEST_CASE("the 16 band masks are generated, each once, the seven old ones first in their order") {
    REQUIRE(gen::kLineConfigurationCount == 16);
    const std::array<std::array<bool, 4>, 7> old{{
        {true, true, true, true},
        {false, false, true, true},
        {false, false, false, false},
        {true, false, false, false},
        {false, true, false, false},
        {false, false, true, false},
        {false, false, false, true},
    }};
    for (int c = 0; c < 7; ++c) CHECK(maskOf(c) == old[static_cast<std::size_t>(c)]);
    std::set<std::string> seen;
    for (int c = 0; c < gen::kLineConfigurationCount; ++c) seen.insert(named(maskOf(c)));
    CHECK(seen.size() == 16);
}

TEST_CASE("only stock is the hardware-reference baseline; every other combination is Estimated") {
    for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
        const std::array<bool, 4> m = maskOf(c);
        CAPTURE(named(m));
        const bool stock = m == std::array<bool, 4>{true, true, true, true};
        CHECK(gen::kLineConfigurationClasses[c] ==
              (stock ? gen::LineConfigurationClass::hardwareReference : gen::LineConfigurationClass::estimated));
    }
    CHECK(std::string(gen::kLineConfigurationIds[1]) == "studioTrick");
}

TEST_CASE("each configuration's line takes G_n/(sum of the on bands' G + G_L) of an on band, nothing of an off band") {
    for (double rate : {48000.0, 176400.0}) {
        const gen::RateSummingTables& tables = summingAt(rate);
        for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
            const std::array<bool, 4> m = maskOf(c);
            const gen::SummingTable& table = tables.line[c];
            double sumG = kLineLoadSiemens;
            for (int b = 0; b < 4; ++b)
                if (m[static_cast<std::size_t>(b)]) sumG += 1.0 / gen::kBandParameters[b].mixingResistorOhm;
            const double c530 = table.capacitors[0].geq / (2.0 * rate);
            const double tau = c530 / sumG;
            const double h = 1.0 / rate;
            const double pole = (1.0 - h / (2.0 * tau)) / (1.0 + h / (2.0 * tau));
            const int poleSamples = static_cast<int>(std::ceil(std::log(1e-14) / std::log(std::fabs(pole))));
            const int samples = std::max(static_cast<int>(std::ceil(10.0 * tau * rate)) + 1, poleSamples);
            for (int b = 0; b < 4; ++b) {
                CAPTURE(rate);
                CAPTURE(named(m));
                CAPTURE(b + 1);
                const double want = m[static_cast<std::size_t>(b)] ? (1.0 / gen::kBandParameters[b].mixingResistorOhm) / sumG : 0.0;
                lab::SummingStepper line;
                line.prepare(table);
                std::array<double, 4> u{};
                u[static_cast<std::size_t>(b)] = 1.0;
                for (int n = 0; n < samples; ++n) line.step(u.data());
                CHECK(std::fabs(line.voltage(table.line) - want) <= 1e-12);
            }
        }
    }
}

TEST_CASE("every mask prepares and runs at every generated rate, scalar and vector paths") {
    for (bool vector : {false, true}) {
        if (vector && !lab::vectorPathAvailable()) {
            MESSAGE("the vector path is not available on this machine: skipped");
            continue;
        }
        for (double rate : gen::kGeneratedRatesHz) {
            for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
                CAPTURE(vector);
                CAPTURE(rate);
                CAPTURE(named(maskOf(c)));
                lab::RealtimeEncoder enc;
                enc.prepare(rate, maskOf(c), limiterTables(), stringTables(), lab::RealtimeNewtonOptions{},
                            vector ? lab::RealtimeEnginePath::vector : lab::RealtimeEnginePath::scalar);
                const long n = std::lround(0.02 * rate);
                bool finite = true;
                for (long i = 0; i < n; ++i) {
                    const lab::EncoderTaps t = enc.processSample(0.1414 * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / rate));
                    finite = finite && std::isfinite(t.tp33) && std::isfinite(t.pin8) && std::isfinite(t.pin4);
                }
                CHECK(enc.status().ok());
                CHECK(finite);
            }
        }
    }
}

}  // TEST_SUITE
