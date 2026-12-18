// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-line-response-test.cpp: every generated line configuration's frequency response
// against the TypeScript block model (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 2; review, 2026-12-17: the
// nine new configurations checked at frequency against the block model, not only at DC).
//
// Models: tests/fixtures/a-type-encoder/adopted-model-reference/line-response.json (written by
//   tools/a-type-encoder-research/scripts/cpp-reference-line-response.ts): for each of the 16
//   configurations at 48 and 176.4 kHz, at 20, 200, 1000, 5000 and 15000 Hz, the line node's
//   phasor for a unit phasor on each band input, from the block model's netlist through its AC
//   solve at the bilinear-warped frequency. Here the generated line table (SummingStepper, the
//   engine's own stepper) is driven with cos(ωm) and, separately, sin(ωm) on one band input for
//   4096 samples (the line's slowest pole, all bands off, is under 0.1 ms; the transient is gone
//   long before); by linearity the steady-state response to e^(jωm) is H = (y_cos + j·y_sin)·
//   e^(−jωm) at the last sample m. Expectations:
//   - the fixture's stamps equal the generated headers' (the same generation);
//   - its configurations are the tables' (ids and band sets, in order);
//   - |H − H_fixture| ≤ 1e-11 for every configuration, rate, frequency and band (H is a voltage
//     ratio, at most 1; an off band's is 0 on both sides).
// Omits: the addition network (unchanged by the band set; the adopted-model fixture's step trace
//   checks it).

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/summing-networks.h"
#include "support/a-type-encoder-json.h"
#include "support/a-type-encoder-reference.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <string>

namespace {

namespace gen = acfx::a_type_encoder::generated;
namespace lab = acfx::a_type_encoder;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

constexpr double kPi = 3.14159265358979323846;
constexpr int kSamples = 4096;

const gen::RateSummingTables& summingAt(double rate) {
    for (const gen::RateSummingTables& r : gen::kSummingTables)
        if (r.sampleRateHz == rate) return r;
    FAIL("no summing tables at " << rate);
    return gen::kSummingTables[0];
}

// The line's steady-state response at f to a unit phasor on band input `band` (0-3).
std::complex<double> steadyState(const gen::SummingTable& table, double rate, double f, int band) {
    const double w = 2.0 * kPi * f / rate;
    double last[2] = {0.0, 0.0};
    for (int quadrature = 0; quadrature < 2; ++quadrature) {
        lab::SummingStepper line;
        line.prepare(table);
        for (int m = 0; m < kSamples; ++m) {
            double inputs[4] = {0.0, 0.0, 0.0, 0.0};
            inputs[band] = quadrature == 0 ? std::cos(w * m) : std::sin(w * m);
            line.step(inputs);
        }
        last[quadrature] = line.voltage(table.line);
    }
    const double phase = w * (kSamples - 1);
    return std::complex<double>(last[0], last[1]) * std::complex<double>(std::cos(phase), -std::sin(phase));
}

}  // namespace

TEST_SUITE("a-type-encoder line response") {

TEST_CASE("every line configuration's frequency response matches the block model's AC solve") {
    const js::Document doc = js::loadFile(std::string(ACFX_A_TYPE_ENCODER_FIXTURE_DIR) + "/line-response.json");
    REQUIRE(js::stringMember(doc, "format", "line response") == "acfx a-type-encoder line-network response");
    ref::checkStamps(doc);
    const std::vector<double> frequencies = js::asDoubleArray(js::member(doc, "frequenciesHz", "line response"), "frequenciesHz");
    const js::Document& rates = js::asArray(js::member(doc, "rates", "line response"), "rates");
    REQUIRE(rates.size() == 2);
    double worst = 0.0;
    for (const js::Document& r : rates) {
        const double rate = js::doubleMember(r, "sampleRateHz", "rate");
        CAPTURE(rate);
        const gen::RateSummingTables& tables = summingAt(rate);
        const js::Document& configurations = js::asArray(js::member(r, "configurations", "rate"), "configurations");
        REQUIRE(configurations.size() == static_cast<std::size_t>(gen::kLineConfigurationCount));
        for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
            const js::Document& conf = configurations[static_cast<std::size_t>(c)];
            const std::string id = js::stringMember(conf, "id", "configuration");
            CAPTURE(id);
            REQUIRE(id == gen::kLineConfigurationIds[c]);
            const js::Document& bandsOn = js::asArray(js::member(conf, "bandsOn", "configuration"), "bandsOn");
            for (std::size_t b = 0; b < 4; ++b) REQUIRE(bandsOn[b].get<bool>() == gen::kLineConfigurationBandsOn[c][b]);
            const js::Document& responses = js::asArray(js::member(conf, "responses", "configuration"), "responses");
            REQUIRE(responses.size() == frequencies.size());
            for (std::size_t k = 0; k < frequencies.size(); ++k) {
                for (int band = 0; band < 4; ++band) {
                    const std::vector<double> phasor =
                        js::asDoubleArray(responses[k][static_cast<std::size_t>(band)], "response");
                    REQUIRE(phasor.size() == 2);
                    const std::complex<double> expected(phasor[0], phasor[1]);
                    const std::complex<double> got = steadyState(tables.line[c], rate, frequencies[k], band);
                    const double err = std::abs(got - expected);
                    worst = std::fmax(worst, err);
                    if (!(err <= 1e-11)) {
                        CAPTURE(frequencies[k]);
                        CAPTURE(band + 1);
                        CHECK(err <= 1e-11);
                    }
                }
            }
        }
    }
    MESSAGE("line response: worst |H - block model| over 16 configurations, 2 rates, " << frequencies.size()
                                                                                      << " frequencies, 4 bands: " << worst);
    CHECK(worst <= 1e-11);
}

}  // TEST_SUITE
