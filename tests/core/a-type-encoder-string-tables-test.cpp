// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-string-tables-test.cpp: the detector strings as tables (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 2).
//
// Models, each expectation from the plan, the operator's decisions (2026-12-16) or the lab:
//   - the range: kSupplySpanVolts is card-values.json's rail_18v, the highest rail_* there; each
//     table spans ±(2·V_S + 4 V) = ±40 V, which covers the rails' bound 2·V_S and the feasibility
//     investigation's measured extremes (pre −0.65 to 1.36 V, attack −0.58 to 23.3 V, release −23.3
//     to 0.58 V);
//   - (operator, 2026-12-16, after Task 7's worst block) two resolutions: the fine table at
//     kStringTableStepVolts over ±40 V, and a coarse table at kStringOuterStepVolts from ±40 V out to
//     ±kStringOuterRangeVolts (700 V) on each side, covering the out-of-range string voltages the
//     stress set reached (up to 653 V, measured); the exact law beyond ±700 V;
//   - the strings are the same in every band, so one set of tables serves all four;
//   - the tabulated current against the lab's seriesCurrent at every node, at every midpoint and on
//     a dense random sample (half over the range, half over ±2 V): |ΔI| ≤ 1e-6·max(|I|, I_floor);
//     the same bound in the coarse regions (every node, every midpoint, a dense sample on each
//     side) and across the seam at ±40 V (points within 1e-9 to 1 V of it on both sides);
//     I_floor is the 1N914's saturation current (4.352e-9 A): below it relative error is
//     meaningless (I passes through 0 at v = 0), so the bound there is absolute, 1e-6·I_floor =
//     4.4e-15 A (operator: an absolute floor, stated here);
//   - the tabulated slope against a central finite difference of seriesCurrent (step 1e-5 V; its
//     own error is about 1e-8 relative): |ΔG| ≤ 1e-4·max(|G|, G_floor), G_floor = I_floor/(n·Vt)
//     of the 1N914 (its zero-bias conductance, 8.8e-8 S), on a random sample. The slope only steers
//     the engine's Newton iteration (the converged state depends on the current alone), hence a
//     looser bound than the current's; the same in the coarse regions;
//   - beyond ±700 V on both sides: exactly seriesCurrent's current and exactStringLaw's sample,
//     each evaluation counted in the caller's stats; inside the coarse regions (−100 V, 60 V)
//     nothing is counted;
//   - a non-finite input: NaN current and slope, counted, no throw;
//   - (review, 2026-12-16) an out-of-range evaluation whose exact law is not finite (1e200 V) is
//     counted in nonFiniteLaw;
//   - reading a table before build() throws std::logic_error; the unchecked accessors the
//     per-sample path uses are noexcept.
// The measured maxima and the tables' size are printed.
// Omits: the engine that reads the tables (Task 3 onwards).
// Reference: core/primitives/a-type-encoder/detector-elements.h seriesCurrent;
//   docs/a-type-encoder/research/data/card-values.json.

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/string-tables.h"
#include "support/a-type-encoder-json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>

namespace {

namespace lab = acfx::a_type_encoder;
namespace js = acfx::test_support::json;

const std::string kResearchDataDir = ACFX_A_TYPE_ENCODER_RESEARCH_DATA_DIR;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kCurrentFloor = lab::generated::kDiode1N914.is;  // the 1N914's IS, 4.352e-9 A
constexpr double kCurrentBound = 1e-6;
constexpr double kSlopeBound = 1e-4;  // the slope only steers Newton; the converged state depends on the current
constexpr double kFdStep = 1e-5;

const lab::StringTables& sharedStringTables() {
    static const lab::StringTables tables = [] {
        lab::StringTables t;
        t.build();
        return t;
    }();
    return tables;
}

struct Named {
    const char* name;
    const lab::StringTable& table;
    lab::JunctionString law;
};

std::array<Named, 3> strings() {
    const lab::DetectorElements e = lab::detectorElementsForBand(1);
    const lab::StringTables& t = sharedStringTables();
    return {Named{"pre", t.pre(), e.preString}, Named{"attack", t.attack(), e.attackString},
            Named{"release", t.release(), e.releaseString}};
}

double currentError(double tabulated, double exact) {
    return std::fabs(tabulated - exact) / std::max(std::fabs(exact), kCurrentFloor);
}

bool sameDiode(const acfx::Diode& a, const acfx::Diode& b) {
    return a.Is == b.Is && a.n == b.n && a.Vt == b.Vt && a.Isr == b.Isr && a.nr == b.nr && a.Rs == b.Rs;
}

bool sameString(const lab::JunctionString& a, const lab::JunctionString& b) {
    return sameDiode(a.reference, b.reference) && sameDiode(a.other, b.other) && a.hasOther == b.hasOther &&
           a.floor == b.floor && a.rs == b.rs;
}

}  // namespace

TEST_SUITE("a-type-encoder string tables") {

TEST_CASE("the supply span is card-values.json's rail_18v, its highest rail") {
    const js::Document doc = js::loadFile(kResearchDataDir + "/card-values.json");
    const js::Document& entries = js::asArray(js::member(doc, "entries", "card-values.json"), "entries");
    double rail18 = kNaN;
    double highestRail = 0.0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const std::string context = "card-values.json entries[" + std::to_string(i) + "]";
        const std::string designator = js::stringMember(entries[i], "designator", context);
        if (designator.rfind("rail_", 0) != 0) continue;
        const double value = js::doubleMember(entries[i], "value", context);
        highestRail = std::max(highestRail, value);
        if (designator == "rail_18v") rail18 = value;
    }
    CHECK(lab::kSupplySpanVolts == rail18);
    CHECK(lab::kSupplySpanVolts == highestRail);
}

TEST_CASE("each table spans +-40 V finely and +-700 V coarsely, covering the rails' bound and the measured extremes") {
    CHECK(lab::kStringRangeVolts == 40.0);
    struct Extremes {
        double low, high;
    };
    const std::array<Extremes, 3> measured{Extremes{-0.65, 1.36}, Extremes{-0.58, 23.3}, Extremes{-23.3, 0.58}};
    const std::array<Named, 3> s = strings();
    for (std::size_t k = 0; k < s.size(); ++k) {
        CAPTURE(s[k].name);
        CHECK(s[k].table.low() == -lab::kStringRangeVolts);
        CHECK(s[k].table.high() == doctest::Approx(lab::kStringRangeVolts).epsilon(1e-12));
        CHECK(s[k].table.low() <= -2.0 * lab::kSupplySpanVolts);
        CHECK(s[k].table.high() >= 2.0 * lab::kSupplySpanVolts);
        CHECK(s[k].table.low() <= measured[k].low);
        CHECK(s[k].table.high() >= measured[k].high);
        CHECK(s[k].table.outerLow() == -lab::kStringOuterRangeVolts);
        CHECK(s[k].table.outerHigh() == doctest::Approx(lab::kStringOuterRangeVolts).epsilon(1e-12));
        CHECK(s[k].table.outerLow() <= -653.1);
        CHECK(s[k].table.outerHigh() >= 653.1);
    }
    CHECK(lab::kStringOuterRangeVolts == 700.0);
    std::printf("string tables: %zu fine nodes each at %.3f V spacing, %zu coarse nodes per side at %.3f V, %zu bytes for "
                "all three\n",
                s[0].table.nodeCount(), lab::kStringTableStepVolts, s[0].table.outerNodeCount(), lab::kStringOuterStepVolts,
                sharedStringTables().bytes());
}

TEST_CASE("the strings are the same in every band") {
    const lab::DetectorElements one = lab::detectorElementsForBand(1);
    for (int band = 2; band <= 4; ++band) {
        CAPTURE(band);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        CHECK(sameString(e.preString, one.preString));
        CHECK(sameString(e.attackString, one.attackString));
        CHECK(sameString(e.releaseString, one.releaseString));
    }
}

TEST_CASE("the tabulated current is within 1e-6 of seriesCurrent at every node, every midpoint and a dense sample") {
    for (const Named& s : strings()) {
        CAPTURE(s.name);
        lab::StringTableStats stats;
        double worstNode = 0.0, worstMid = 0.0, worstSample = 0.0, worstAt = 0.0;
        for (std::size_t k = 0; k < s.table.nodeCount(); ++k) {
            const double v = s.table.node(k);
            worstNode = std::max(worstNode, currentError(s.table.eval(v, stats).current, lab::seriesCurrent(s.law, v, kNaN)));
            if (k + 1 < s.table.nodeCount()) {
                const double m = 0.5 * (v + s.table.node(k + 1));
                worstMid = std::max(worstMid, currentError(s.table.eval(m, stats).current, lab::seriesCurrent(s.law, m, kNaN)));
            }
        }
        std::mt19937_64 rng(20261216);
        std::uniform_real_distribution<double> wide(-lab::kStringRangeVolts, lab::kStringRangeVolts);
        std::uniform_real_distribution<double> knee(-2.0, 2.0);
        for (int i = 0; i < 200000; ++i) {
            const double v = i % 2 == 0 ? wide(rng) : knee(rng);
            const double e = currentError(s.table.eval(v, stats).current, lab::seriesCurrent(s.law, v, kNaN));
            if (e > worstSample) {
                worstSample = e;
                worstAt = v;
            }
        }
        std::printf("string table %s: current error at nodes %.2e, midpoints %.2e, sample %.2e (at %.4f V)\n", s.name,
                    worstNode, worstMid, worstSample, worstAt);
        CHECK(worstNode <= kCurrentBound);
        CHECK(worstMid <= kCurrentBound);
        CHECK(worstSample <= kCurrentBound);
        CHECK(stats.outOfRange == 0);
        CHECK(stats.nonFinite == 0);
    }
}

TEST_CASE("the tabulated slope matches a finite difference of seriesCurrent") {
    for (const Named& s : strings()) {
        CAPTURE(s.name);
        const double slopeFloor = kCurrentFloor / (s.law.reference.Isr == 0.0 ? s.law.reference.n * s.law.reference.Vt
                                                                                : s.law.other.n * s.law.other.Vt);
        lab::StringTableStats stats;
        std::mt19937_64 rng(1216);
        std::uniform_real_distribution<double> wide(-lab::kStringRangeVolts + 1.0, lab::kStringRangeVolts - 1.0);
        std::uniform_real_distribution<double> knee(-2.0, 2.0);
        double worst = 0.0, worstAt = 0.0;
        for (int i = 0; i < 50000; ++i) {
            const double v = i % 2 == 0 ? wide(rng) : knee(rng);
            const double fd = (lab::seriesCurrent(s.law, v + kFdStep, kNaN) - lab::seriesCurrent(s.law, v - kFdStep, kNaN)) / (2.0 * kFdStep);
            const double e = std::fabs(s.table.eval(v, stats).conductance - fd) / std::max(std::fabs(fd), slopeFloor);
            if (e > worst) {
                worst = e;
                worstAt = v;
            }
        }
        std::printf("string table %s: slope error against the finite difference %.2e (at %.4f V; floor %.2e S)\n", s.name,
                    worst, worstAt, slopeFloor);
        CHECK(worst <= kSlopeBound);
    }
}

TEST_CASE("the coarse regions: the current within 1e-6 at every node, every midpoint, a dense sample and across the seam") {
    for (const Named& s : strings()) {
        CAPTURE(s.name);
        lab::StringTableStats stats;
        double worstNode = 0.0, worstMid = 0.0, worstSample = 0.0, worstSeam = 0.0, worstAt = 0.0;
        for (bool high : {false, true}) {
            for (std::size_t k = 0; k < s.table.outerNodeCount(); ++k) {
                const double v = s.table.outerNode(high, k);
                worstNode = std::max(worstNode, currentError(s.table.eval(v, stats).current, lab::seriesCurrent(s.law, v, kNaN)));
                if (k + 1 < s.table.outerNodeCount()) {
                    const double m = 0.5 * (v + s.table.outerNode(high, k + 1));
                    worstMid = std::max(worstMid, currentError(s.table.eval(m, stats).current, lab::seriesCurrent(s.law, m, kNaN)));
                }
            }
        }
        std::mt19937_64 rng(1216);
        std::uniform_real_distribution<double> side(lab::kStringRangeVolts, lab::kStringOuterRangeVolts);
        for (int i = 0; i < 100000; ++i) {
            const double v = (i % 2 == 0 ? 1.0 : -1.0) * side(rng);
            const double e = currentError(s.table.eval(v, stats).current, lab::seriesCurrent(s.law, v, kNaN));
            if (e > worstSample) {
                worstSample = e;
                worstAt = v;
            }
        }
        for (double sign : {1.0, -1.0}) {
            for (double d : {0.0, 1e-9, 1e-6, 1e-3, 0.1, 1.0}) {
                for (double v : {sign * (lab::kStringRangeVolts - d), sign * (lab::kStringRangeVolts + d)}) {
                    worstSeam = std::max(worstSeam, currentError(s.table.eval(v, stats).current, lab::seriesCurrent(s.law, v, kNaN)));
                }
            }
        }
        std::printf("string table %s, coarse regions: current error at nodes %.2e, midpoints %.2e, sample %.2e (at %.2f V), "
                    "seam %.2e\n",
                    s.name, worstNode, worstMid, worstSample, worstAt, worstSeam);
        CHECK(worstNode <= kCurrentBound);
        CHECK(worstMid <= kCurrentBound);
        CHECK(worstSample <= kCurrentBound);
        CHECK(worstSeam <= kCurrentBound);
        CHECK(stats.outOfRange == 0);
    }
}

TEST_CASE("the coarse regions: the tabulated slope matches a finite difference of seriesCurrent") {
    for (const Named& s : strings()) {
        CAPTURE(s.name);
        const double slopeFloor = kCurrentFloor / (s.law.reference.Isr == 0.0 ? s.law.reference.n * s.law.reference.Vt
                                                                                : s.law.other.n * s.law.other.Vt);
        lab::StringTableStats stats;
        std::mt19937_64 rng(4040);
        std::uniform_real_distribution<double> side(lab::kStringRangeVolts + 1e-3, lab::kStringOuterRangeVolts - 1e-3);
        double worst = 0.0, worstAt = 0.0;
        for (int i = 0; i < 20000; ++i) {
            const double v = (i % 2 == 0 ? 1.0 : -1.0) * side(rng);
            const double fd = (lab::seriesCurrent(s.law, v + kFdStep, kNaN) - lab::seriesCurrent(s.law, v - kFdStep, kNaN)) / (2.0 * kFdStep);
            const double e = std::fabs(s.table.eval(v, stats).conductance - fd) / std::max(std::fabs(fd), slopeFloor);
            if (e > worst) {
                worst = e;
                worstAt = v;
            }
        }
        std::printf("string table %s, coarse regions: slope error against the finite difference %.2e (at %.2f V)\n", s.name, worst,
                    worstAt);
        CHECK(worst <= kSlopeBound);
    }
}

TEST_CASE("beyond the range the exact law is evaluated and counted, on both sides") {
    for (const Named& s : strings()) {
        CAPTURE(s.name);
        lab::StringTableStats stats;
        const std::array<double, 4> beyond{-lab::kStringOuterRangeVolts - 1e-3, -1000.0, lab::kStringOuterRangeVolts + 1e-3, 900.0};
        long expected = 0;
        for (double v : beyond) {
            CAPTURE(v);
            const lab::StringLawSample got = s.table.eval(v, stats);
            const lab::StringLawSample exact = lab::exactStringLaw(s.law, v);
            ++expected;
            CHECK(got.current == lab::seriesCurrent(s.law, v, kNaN));
            CHECK(got.current == exact.current);
            CHECK(got.conductance == exact.conductance);
            CHECK(std::isfinite(got.conductance));
            CHECK(stats.outOfRange == expected);
        }
        CHECK(stats.nonFinite == 0);
        // Inside the coarse regions nothing is counted.
        s.table.eval(-100.0, stats);
        s.table.eval(60.0, stats);
        CHECK(stats.outOfRange == expected);
    }
}

TEST_CASE("a non-finite input gives NaN current and slope, counted, without throwing") {
    static_assert(noexcept(std::declval<const lab::StringTable&>().eval(0.0, std::declval<lab::StringTableStats&>())));
    for (const Named& s : strings()) {
        CAPTURE(s.name);
        lab::StringTableStats stats;
        for (double v : {kNaN, std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()}) {
            const lab::StringLawSample got = s.table.eval(v, stats);
            CHECK(std::isnan(got.current));
            CHECK(std::isnan(got.conductance));
        }
        CHECK(stats.nonFinite == 3);
        CHECK(stats.outOfRange == 0);
    }
}

TEST_CASE("an out-of-range evaluation whose exact law is not finite is counted (review, 2026-12-16)") {
    // At 1e200 V seriesCurrent does not return a finite current for any string (measured); at
    // 1e3 V it does.
    lab::StringTableStats stats;
    for (const Named& n : strings()) {
        CAPTURE(n.name);
        const lab::StringLawSample far = n.table.eval(1e200, stats);
        CHECK(std::isnan(far.current));
        const lab::StringLawSample near = n.table.eval(1e3, stats);
        CHECK(std::isfinite(near.current));
        CHECK(std::isfinite(near.conductance));
    }
    CHECK(stats.outOfRange == 6);
    CHECK(stats.nonFiniteLaw == 3);
    CHECK(stats.nonFinite == 0);
}

TEST_CASE("reading a table before build() throws, the unchecked accessors do not") {
    const lab::StringTables unbuilt;
    CHECK_FALSE(unbuilt.built());
    CHECK_THROWS_AS(unbuilt.pre(), std::logic_error);
    CHECK_THROWS_AS(unbuilt.attack(), std::logic_error);
    CHECK_THROWS_AS(unbuilt.release(), std::logic_error);
    CHECK(noexcept(unbuilt.preTable()));
    CHECK(noexcept(unbuilt.attackTable()));
    CHECK(noexcept(unbuilt.releaseTable()));
}

}  // TEST_SUITE
