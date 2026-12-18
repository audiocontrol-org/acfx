// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-gain-stage-test.cpp: the A-type encoder lab's gain stage and limiter tables
// (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 10).
//
// Models, each expectation derived here:
//   - the attenuator factor is exactly 1 at baselineControlV; with Qn02 pinched off and Qn01
//     conducting it is the Rn06 / (Rn07 + Rds1) divider with Qn02's leg open, Rds1 from the
//     channel law written here, over the baseline gain (both FETs pinched off at the baseline,
//     asserted here, so that gain is 1);
//   - the limiter table's drive at sampled nodes equals v + Rth·(I(v) − I(−v)), each terminal
//     current by Newton on vj + RS·IS·expm1(vj/(N·V_T)) = v written here;
//   - smallSignalGain = 1/(1 + 2·Rth/(N·V_T/IS + RS)) (the pair's conductance at 0 through RS)
//     within 1e-8 relative (the table's first step: the pair conductance's own first-step error,
//     diluted by Rth·G_pair/(1 + Rth·G_pair), measured about 2.9e-10), and g0 from it;
//   - clip is odd; a table node's drive clips to its node voltage exactly; a drive beyond the top,
//     or NaN, records decision 7's failure with the first such drive and returns NaN;
//   - the make-up section's trial leaves its state unchanged, and its accepted outputs equal the
//     direct form I difference equation of the same coefficients;
//   - prepare refuses a rate with no generated tables, naming it, and tables not built.
// Omits: the compressor loop (Task 11); the gain-law fit (the parameters are generated).
// Reference: tools/a-type-encoder-research/src/gain-law.ts, gain-element.ts, limiter.ts,
//   limiter-table.ts, compressor-sim.ts.

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/gain-stage.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace {

namespace lab = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;

const lab::LimiterTables& sharedTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

// One 1N914 terminal's current at terminal voltage v > 0, by Newton on the junction voltage.
double handTerminalCurrent(double v) {
    const gen::DiodeParameters& d = gen::kDiode1N914;
    const double nvt = d.n * gen::kThermalVoltage;
    double vj = std::min(v, 0.6);
    for (int k = 0; k < 200; ++k) {
        const double i = d.is * std::expm1(vj / nvt);
        const double f = vj + d.rs * i - v;
        const double g = 1.0 + d.rs * d.is * std::exp(vj / nvt) / nvt;
        const double next = vj - f / g;
        if (next == vj) break;
        vj = next;
    }
    return d.is * std::expm1(vj / nvt);
}

double handReverseCurrent(double v) {
    const gen::DiodeParameters& d = gen::kDiode1N914;
    return d.is * std::expm1(-v / (d.n * gen::kThermalVoltage));
}

double channel(const gen::BandParameters& p, double vgs) {
    const double x = 1.0 - vgs / p.pinchOffV;
    return x > 0.0 ? p.seriesOhm + p.r0Ohm / x : std::numeric_limits<double>::infinity();
}

double closedFormSmallSignalGain(int band) {
    const gen::DiodeParameters& d = gen::kDiode1N914;
    const double rth = gen::kBandParameters[band - 1].limiterRthOhm;
    return 1.0 / (1.0 + 2.0 * rth / (d.n * gen::kThermalVoltage / d.is + d.rs));
}

}  // namespace

TEST_SUITE("a-type-encoder gain stage") {

TEST_CASE("the attenuator factor is exactly 1 at the baseline control voltage") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::GainStage g;
        g.prepare(band, 48000.0, sharedTables());
        CHECK(g.attenuatorFactor(gen::kBandParameters[band - 1].baselineControlV) == 1.0);
    }
}

TEST_CASE("with Qn02 pinched off the factor is the divider with that leg open") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const gen::BandParameters& p = gen::kBandParameters[band - 1];
        // At the baseline both FETs are at or below pinch-off (Vgs/Vp >= 1), so the baseline gain is 1.
        REQUIRE(p.gateScaleQn01 * p.baselineControlV - p.sourceVoltsQn01 <= p.pinchOffV);
        REQUIRE(p.gateScaleQn02 * p.baselineControlV - p.sourceVoltsQn02 <= p.pinchOffV);
        // Qn01 conducts above Vc = sourceVoltsQn01 + Vp; Qn02 stays off up to (sourceVoltsQn02 + Vp)/k.
        const double qn01On = (p.sourceVoltsQn01 + p.pinchOffV) / p.gateScaleQn01;
        const double qn02Off = (p.sourceVoltsQn02 + p.pinchOffV) / p.gateScaleQn02;
        REQUIRE(qn01On < qn02Off);
        lab::GainStage g;
        g.prepare(band, 48000.0, sharedTables());
        for (double t : {0.25, 0.5, 0.75}) {
            const double vc = qn01On + t * (qn02Off - qn01On);
            const double rds1 = channel(p, p.gateScaleQn01 * vc - p.sourceVoltsQn01);
            REQUIRE(std::isfinite(rds1));
            REQUIRE(!std::isfinite(channel(p, p.gateScaleQn02 * vc - p.sourceVoltsQn02)));
            const double want = (p.r07 + rds1) / (p.r06 + p.r07 + rds1);
            CHECK(std::fabs(g.attenuatorFactor(vc) - want) <= 1e-15 * want);
            CHECK(g.attenuatorFactor(vc) < 1.0);
        }
    }
}

TEST_CASE("with both FETs conducting the factor is the two-leg ladder, solved by nodal analysis") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const gen::BandParameters& p = gen::kBandParameters[band - 1];
        const double qn02Off = (p.sourceVoltsQn02 + p.pinchOffV) / p.gateScaleQn02;
        lab::GainStage g;
        g.prepare(band, 48000.0, sharedTables());
        for (double above : {0.05, 0.3, 1.0}) {
            const double vc = qn02Off + above;
            const double rds1 = channel(p, p.gateScaleQn01 * vc - p.sourceVoltsQn01);
            const double rds2 = channel(p, p.gateScaleQn02 * vc - p.sourceVoltsQn02);
            REQUIRE(std::isfinite(rds1));
            REQUIRE(std::isfinite(rds2));
            // 1 V in; KCL at mid and out:
            //   mid: (1 − m)/Rn06 = m/(Rn07 + Rds1) + (m − o)/Rn08
            //   out: (m − o)/Rn08 = o/Rds2
            const double g6 = 1.0 / p.r06, g1 = 1.0 / (p.r07 + rds1), g8 = 1.0 / p.r08, g2 = 1.0 / rds2;
            const double a11 = g6 + g1 + g8, a12 = -g8, a21 = -g8, a22 = g8 + g2;
            const double det = a11 * a22 - a12 * a21;
            const double out = (a11 * 0.0 - a21 * g6) / det;  // Cramer's rule, right side (g6, 0)
            CHECK(std::fabs(g.attenuatorFactor(vc) - out) <= 1e-13 * out);
            CHECK(out < 1.0);
        }
    }
}

TEST_CASE("an unprepared gain stage outputs NaN") {
    lab::GainStage g;
    CHECK(std::isnan(g.attenuatorFactor(3.0)));
    CHECK(std::isnan(g.clip(0.1)));
    CHECK(std::isnan(g.g0()));
    CHECK(std::isnan(g.makeupTrial(0.1)));
}

TEST_CASE("the limiter table's drive is v + Rth (I(v) - I(-v)) at sampled nodes") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::LimiterTable& t = sharedTables().band(band);
        REQUIRE(t.node.size() == 16001);
        REQUIRE(t.drive.size() == 16001);
        const double rth = gen::kBandParameters[band - 1].limiterRthOhm;
        for (int i : {1, 7, 100, 2500, 6000, 9999, 12000, 16000}) {
            CAPTURE(i);
            const double v = 0.8 * i / 16000.0;
            CHECK(t.node[static_cast<std::size_t>(i)] == doctest::Approx(v).epsilon(1e-15));
            const double want = v + rth * (handTerminalCurrent(v) - handReverseCurrent(v));
            CHECK(std::fabs(t.drive[static_cast<std::size_t>(i)] - want) <= 1e-12 * want);
        }
        CHECK(t.drive[0] == 0.0);
    }
}

TEST_CASE("smallSignalGain is the pair's conductance at 0 through RS, and g0 follows from it") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const double want = closedFormSmallSignalGain(band);
        const double got = sharedTables().band(band).smallSignalGain;
        MESSAGE("band " << band << ": smallSignalGain " << got << ", closed form " << want << ", relative "
                        << (got - want) / want);
        CHECK(std::fabs(got - want) <= 1e-8 * want);
        lab::GainStage g;
        g.prepare(band, 48000.0, sharedTables());
        const double g0 = std::pow(10.0, gen::kBandParameters[band - 1].baselineGainDb1k / 20.0) / want;
        CHECK(std::fabs(g.g0() - g0) <= 1e-6 * g0);
    }
}

TEST_CASE("clip is odd, and a table node's drive clips to its node voltage exactly") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::GainStage g;
        g.prepare(band, 48000.0, sharedTables());
        const lab::LimiterTable& t = sharedTables().band(band);
        for (double x = 1e-6; x < t.drive.back(); x *= 1.37) {
            CHECK(g.clip(-x) == -g.clip(x));
        }
        for (std::size_t i : {std::size_t{0}, std::size_t{1}, std::size_t{17}, std::size_t{4000}, std::size_t{15999}}) {
            CAPTURE(i);
            CHECK(g.clip(t.drive[i]) == t.node[i]);
            CHECK(g.clip(-t.drive[i]) == -t.node[i]);
        }
        CHECK(!g.limiterFailed());
    }
}

TEST_CASE("decision 7: a drive beyond the table records the failure and returns NaN") {
    lab::GainStage g;
    g.prepare(2, 48000.0, sharedTables());
    const double top = sharedTables().band(2).drive.back();
    CHECK(std::isfinite(g.clip(top)));
    CHECK(!g.limiterFailed());
    const double beyond = -2.0 * top;
    CHECK(std::isnan(g.clip(beyond)));
    CHECK(g.limiterFailed());
    CHECK(g.failedDrive() == beyond);
    CHECK(std::isnan(g.clip(std::numeric_limits<double>::quiet_NaN())));
    CHECK(g.failedDrive() == beyond);  // the first failure is kept
    lab::GainStage h;
    h.prepare(2, 48000.0, sharedTables());
    CHECK(std::isnan(h.clip(std::numeric_limits<double>::quiet_NaN())));
    CHECK(h.limiterFailed());
}

TEST_CASE("the make-up section: a trial changes nothing; accepted outputs follow direct form I") {
    for (double rate : {48000.0, 64000.0, 320000.0}) {
        for (int band = 1; band <= 4; ++band) {
            CAPTURE(rate);
            CAPTURE(band);
            const gen::DigitalFilterTable* m = nullptr;
            for (const gen::RateFilterTables& r : gen::kFilterTables) {
                if (r.sampleRateHz == rate) m = &r.makeup[band - 1];
            }
            REQUIRE(m != nullptr);
            REQUIRE(m->a[0] == 1.0);
            lab::GainStage g;
            g.prepare(band, rate, sharedTables());
            double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
            for (int n = 0; n < 2000; ++n) {
                const double u = std::sin(0.37 * n) + 0.25 * std::cos(0.011 * n);
                const double first = g.makeupTrial(u);
                g.makeupTrial(3.0 * u + 1.0);
                CHECK(g.makeupTrial(u) == first);
                const double y = m->b[0] * u + m->b[1] * x1 + m->b[2] * x2 - m->a[1] * y1 - m->a[2] * y2;
                CHECK(std::fabs(first - y) <= 1e-12 * (1.0 + std::fabs(y)));
                g.makeupAccept(u);
                x2 = x1;
                x1 = u;
                y2 = y1;
                y1 = y;
            }
        }
    }
}

TEST_CASE("prepare refuses a rate with no generated tables, naming it, and tables not built") {
    lab::GainStage g;
    try {
        g.prepare(1, 32000.0, sharedTables());
        FAIL("prepare at 32000 Hz did not throw");
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("32000") != std::string::npos);
    }
    const lab::LimiterTables unbuilt;
    CHECK_THROWS_AS(g.prepare(1, 48000.0, unbuilt), std::invalid_argument);
    CHECK_THROWS_AS(g.prepare(5, 48000.0, sharedTables()), std::invalid_argument);
    CHECK_THROWS_AS(unbuilt.band(1), std::logic_error);
}

}  // TEST_SUITE
