// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-fidelity-test.cpp: the real-time engine against the exact lab (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 6, with the operator's
// reference decision of 2026-12-16; design §5a and §6.1).
//
// Models, each expectation from the plan:
//   - fidelity (decision 2), wherever a reference runs (the reference-setting lab, else the lab at
//     1e-13 V): max|Δ| ≤ 8.7e-4 × peak|reference| on tp33, pin 8, pin 4 and each band's y; each
//     control voltage within the 0.01 dB voltage (ratio ≤ 1); with the line trust region (the
//     guard) on and off, corner snapping and the limiter extension on in both (operator,
//     2026-12-16);
//   - the 1e-13 V lab against the reference-setting lab, on every run where both run: the same bounds;
//   - robustness: every engine run (the guard on, as the engine runs) is ok: the set's loudest input
//     is +20 dBV, inside the input range as restated on the converged drive (design §5a: at least
//     +60 dBV; operator, 2026-12-16), and the first definition's sine edges (the edge cases, ±0.5 dB)
//     now run. The constructed case beyond the range (stock, +80 dBV at the whole encoder's edge
//     frequency) must record limiterDriveBeyondTable by value in its band set; its band runs'
//     failures are reported by value, a failure other than the limiter's as a beyond-range finding
//     (not asserted; the operator's call). With the guard off (the test-only switch, operator 2026-12-16)
//     every failure is reported, not asserted;
//   - a comparison is made wherever a reference exists and the engine ran ok (review, 2026-12-16:
//     gated on that, not on a finite ε); a non-finite difference is a violation (ε unbounded), and
//     a constructed NaN-injected mutant is shown to fail;
//   - every lab failure is printed by value (group, band or band set, sample, kind) as a reference
//     finding, and is not itself a test failure (plan Task 6, operator 2026-12-16).
//   Per run: one line per band (statuses, reference, ε, control ratio, iterations, limited,
//   snapped, out-of-table, iterate limiter evaluations beyond the table, the largest converged
//   limiter drive, the worst block in iterations) and per band set (ε per tap, worst block in iterations and raw time); then a
//   summary with the trust region on and off.
// The cases: by default the fixture's bursts and step (48 kHz) and, at 48 kHz, the edge cases (the
//   constructed case beyond the range among them), the level steps and the toggles. The whole comparison set at 44.1, 48, 96 and 192 kHz (tone bursts,
//   loud stress, steps, toggles, edges) is skipped by default:
//   -tc="*whole comparison set*" --no-skip; threads from ACFX_COMPARISON_THREADS (default 4).
//   The vector path (the AVX2 four-band path, operator 2026-12-16): the same cases and checks on
//   it, skipping (saying so) where it is not available; its whole-set run is skipped by default
//   (-tc="*vector path: the whole*" --no-skip).
// Omits: scoring (Task 9); the benchmark (Task 7).

#include <doctest/doctest.h>

#include "support/a-type-encoder-realtime-comparison.h"
#include "support/a-type-encoder-reference.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::a_type_encoder;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;
namespace cmp = acfx::test_support::a_type_encoder_comparison;

constexpr double kBound = 8.7e-4;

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

unsigned threadCount() {
    const char* v = std::getenv("ACFX_COMPARISON_THREADS");
    return v != nullptr ? static_cast<unsigned>(std::max(1, std::atoi(v))) : 4u;
}

std::string statusText(const lab::SolveStatus& s) {
    if (s.ok()) return "ok";
    char t[96];
    std::snprintf(t, sizeof t, "%s(band %d, sample %lld, value %.4g)", lab::solveFailureName(s.failure), s.band,
                  static_cast<long long>(s.sampleIndex), s.value);
    return t;
}

// The tallies for the summary, per trust-region setting where it matters.
struct Summary {
    long bandRuns = 0, setRuns = 0, labFailures = 0, lab13Failures = 0, engineAlone = 0, lab13Compared = 0;
    double worstY = 0.0, worstControl = 0.0, worstY13 = 0.0, worstControl13 = 0.0;
    std::array<double, 3> worstTap{}, worstTap13{};
    std::map<std::string, long> labFailureKinds;
    std::array<std::array<std::int64_t, lab::RealtimeLoopStats::kHistogramTop + 1>, 2> histogram{};
    std::array<std::int64_t, 2> iterations{}, samples{}, limited{}, failures{}, beyondFailures{};
    std::array<long, 2> outOfTable{}, worstBlockIterations{}, extended{}, worstBandBlock{};
    std::array<std::int64_t, 2> snapped{};
    std::array<double, 2> largestDrive{};
    std::array<double, 2> worstBlockNs{};
    std::vector<std::string> problems;
    std::vector<std::string> trustRegionOffFailures;
    std::vector<std::string> beyondRangeFindings;
};

void problem(Summary& s, const std::string& what) {
    s.problems.push_back(what);
}

// mustFail: the band set of the constructed case beyond the range; mayFail: its band runs.
void tallyEngine(Summary& s, int k, const lab::SolveStatus& status, bool mustFail, bool mayFail, const std::string& where) {
    const char* tr = k == 0 ? "trust region on" : "trust region off";
    if (!status.ok()) ++s.failures[static_cast<std::size_t>(k)];
    if (status.failure == lab::SolveFailure::limiterDriveBeyondTable) ++s.beyondFailures[static_cast<std::size_t>(k)];
    if (k == 1) {
        // The trust region off is the test-only switch's data (operator, 2026-12-16): its failures are
        // reported, the engine as configured (on) is the one held to the expectations.
        if (!status.ok() && status.failure != lab::SolveFailure::limiterDriveBeyondTable)
            s.trustRegionOffFailures.push_back(where + ": " + statusText(status));
        return;
    }
    if (mustFail) {
        if (status.failure != lab::SolveFailure::limiterDriveBeyondTable)
            problem(s, where + " (" + tr + "): expected limiterDriveBeyondTable, got " + statusText(status));
    } else if (mayFail) {
        // Beyond the range a band run's failure is recorded by value (decision 7) and reported; one
        // that is not the limiter's is a finding for the operator, not asserted (measured: 44.1 kHz
        // band 4 alone at +80 dBV records notConverged at sample 4).
        if (!status.ok() && status.failure != lab::SolveFailure::limiterDriveBeyondTable)
            s.beyondRangeFindings.push_back(where + " (" + tr + "): " + statusText(status));
    } else if (!status.ok()) {
        problem(s, where + " (" + tr + "): within the input range but " + statusText(status));
    }
}

// The worse of two figures; a NaN is the worse (std::max would drop it).
double worse(double a, double b) {
    return std::isnan(b) || b > a ? b : a;
}

void report(const std::vector<cmp::GroupResult>& results, Summary& s) {
    for (const cmp::GroupResult& r : results) {
        const bool beyond = r.group.expectation == cmp::Expectation::beyondRangeFails;
        for (const cmp::BandRun& b : r.bands) {
            ++s.bandRuns;
            const std::string where = r.group.name + " / band" + std::to_string(b.band);
            if (!b.labStatus.ok()) {
                ++s.labFailures;
                ++s.labFailureKinds[lab::solveFailureName(b.labStatus.failure)];
                std::printf("REFERENCE FINDING %s: lab %s; lab 1e-13 %s\n", where.c_str(), statusText(b.labStatus).c_str(),
                            statusText(b.lab13Status).c_str());
            }
            if (!b.lab13Status.ok()) ++s.lab13Failures;
            if (b.reference == cmp::Reference::none) ++s.engineAlone;
            if (b.labStatus.ok() && b.lab13Status.ok()) {  // both labs ran: compared (review: not on isfinite)
                ++s.lab13Compared;
                s.worstY13 = worse(s.worstY13, b.eps13);
                s.worstControl13 = worse(s.worstControl13, b.control13);
                if (!(b.eps13 <= kBound) || !(b.control13 <= 1.0)) problem(s, where + ": the 1e-13 lab differs from the lab");
            }
            std::printf("%s: edge %+.2f dBV; ref %s", where.c_str(), b.edgeDbv, cmp::referenceName(b.reference));
            for (int k = 0; k < 2; ++k) {
                const cmp::EngineBand& e = b.engine[static_cast<std::size_t>(k)];
                tallyEngine(s, k, e.status, false, beyond, where);
                if (b.reference != cmp::Reference::none && e.status.ok()) {  // a reference exists: compared
                    s.worstY = worse(s.worstY, e.epsY);
                    s.worstControl = worse(s.worstControl, e.controlRatio);
                    if (!(e.epsY <= kBound) || !(e.controlRatio <= 1.0)) problem(s, where + ": fidelity beyond decision 2's bound");
                }
                const std::size_t kk = static_cast<std::size_t>(k);
                for (std::size_t h = 0; h < e.stats.iterationHistogram.size(); ++h) s.histogram[kk][h] += e.stats.iterationHistogram[h];
                s.iterations[kk] += e.stats.totalIterations;
                s.samples[kk] += e.stats.samples;
                s.limited[kk] += e.stats.limitedIterations;
                s.outOfTable[kk] += e.stats.outOfTableEvaluations;
                s.snapped[kk] += e.stats.snappedIterations;
                s.extended[kk] += e.stats.extendedLimiterEvaluations;
                s.largestDrive[kk] = std::max(s.largestDrive[kk], e.stats.largestConvergedLimiterDrive);
                s.worstBandBlock[kk] = std::max(s.worstBandBlock[kk], e.worstBlockIterations);
                std::printf(" | TR %s: %s eps %.2e ctl %.2e it %.2f/%d lim %lld snap %lld oot %ld ext %ld drv %.3g block %ld",
                            k == 0 ? "on" : "off", statusText(e.status).c_str(), e.epsY, e.controlRatio,
                            e.stats.samples > 0 ? static_cast<double>(e.stats.totalIterations) / static_cast<double>(e.stats.samples) : 0.0,
                            e.stats.maxIterations, static_cast<long long>(e.stats.limitedIterations),
                            static_cast<long long>(e.stats.snappedIterations), e.stats.outOfTableEvaluations,
                            e.stats.extendedLimiterEvaluations, e.stats.largestConvergedLimiterDrive, e.worstBlockIterations);
            }
            std::printf("\n");
        }
        for (const cmp::SetRun& set : r.sets) {
            ++s.setRuns;
            const std::string where = r.group.name + " / " + cmp::bandSetName(set.on);
            if (!set.labStatus.ok())
                std::printf("REFERENCE FINDING %s: lab encoder %s; lab 1e-13 %s\n", where.c_str(), statusText(set.labStatus.first).c_str(),
                            statusText(set.lab13Status.first).c_str());
            if (set.labStatus.ok() && set.lab13Status.ok()) {
                for (std::size_t c = 0; c < 3; ++c) {
                    s.worstTap13[c] = worse(s.worstTap13[c], set.eps13[c]);
                    if (!(set.eps13[c] <= kBound)) problem(s, where + ": the 1e-13 lab's taps differ from the lab's");
                }
            }
            std::printf("%s: edge %+.2f dBV; ref %s", where.c_str(), set.edgeDbv, cmp::referenceName(set.reference));
            for (int k = 0; k < 2; ++k) {
                const cmp::EngineSet& e = set.engine[static_cast<std::size_t>(k)];
                tallyEngine(s, k, e.status.first, beyond, false, where);
                if (set.reference != cmp::Reference::none && e.status.ok()) {
                    for (std::size_t c = 0; c < 3; ++c) {
                        s.worstTap[c] = worse(s.worstTap[c], e.eps[c]);
                        if (!(e.eps[c] <= kBound)) problem(s, where + ": tap fidelity beyond decision 2's bound");
                    }
                }
                const std::size_t kk = static_cast<std::size_t>(k);
                s.worstBlockIterations[kk] = std::max(s.worstBlockIterations[kk], e.worstBlockIterations);
                s.worstBlockNs[kk] = std::max(s.worstBlockNs[kk], e.worstBlockNs);
                std::printf(" | TR %s: %s eps %.2e/%.2e/%.2e block %ld it %.0f ns", k == 0 ? "on" : "off",
                            statusText(e.status.first).c_str(), e.eps[0], e.eps[1], e.eps[2], e.worstBlockIterations, e.worstBlockNs);
            }
            std::printf("\n");
        }
    }
}

void printSummary(const char* title, const Summary& s) {
    std::printf("\n== %s ==\n", title);
    std::printf("runs: %ld band, %ld band set; lab failures %ld (", s.bandRuns, s.setRuns, s.labFailures);
    for (const auto& [kind, n] : s.labFailureKinds) std::printf(" %s %ld", kind.c_str(), n);
    std::printf(" ); 1e-13 lab failures %ld; engine alone %ld\n", s.lab13Failures, s.engineAlone);
    std::printf("fidelity: worst eps y %.3e, taps tp33 %.3e pin8 %.3e pin4 %.3e; worst control ratio %.3e\n", s.worstY,
                s.worstTap[0], s.worstTap[1], s.worstTap[2], s.worstControl);
    std::printf("1e-13 lab vs lab (%ld band runs both ran): worst eps y %.3e, control %.3e, taps %.3e/%.3e/%.3e\n", s.lab13Compared,
                s.worstY13, s.worstControl13, s.worstTap13[0], s.worstTap13[1], s.worstTap13[2]);
    for (int k = 0; k < 2; ++k) {
        const std::size_t kk = static_cast<std::size_t>(k);
        std::string hist;
        int top = 0;
        for (std::size_t h = 0; h < s.histogram[kk].size(); ++h) {
            if (s.histogram[kk][h] == 0) continue;
            hist += " " + std::to_string(h) + ":" + std::to_string(s.histogram[kk][h]);
            top = static_cast<int>(h);
        }
        std::printf("trust region %s: band-samples %lld, mean iterations %.3f, max %d, limited %lld, snapped %lld, failures %lld "
                    "(limiter %lld), out-of-table %ld, iterate limiter evaluations beyond the table %ld, largest converged "
                    "drive %.4g V, worst block %ld iterations (one band) / %ld (band set) / %.0f ns raw\n  histogram%s\n",
                    k == 0 ? "on" : "off", static_cast<long long>(s.samples[kk]),
                    s.samples[kk] > 0 ? static_cast<double>(s.iterations[kk]) / static_cast<double>(s.samples[kk]) : 0.0, top,
                    static_cast<long long>(s.limited[kk]), static_cast<long long>(s.snapped[kk]), static_cast<long long>(s.failures[kk]),
                    static_cast<long long>(s.beyondFailures[kk]), s.outOfTable[kk], s.extended[kk], s.largestDrive[kk],
                    s.worstBandBlock[kk], s.worstBlockIterations[kk], s.worstBlockNs[kk], hist.c_str());
    }
    for (const std::string& p : s.trustRegionOffFailures) std::printf("TRUST REGION OFF FAILURE %s\n", p.c_str());
    for (const std::string& p : s.beyondRangeFindings) std::printf("BEYOND-RANGE FINDING %s\n", p.c_str());
    for (const std::string& p : s.problems) std::printf("PROBLEM %s\n", p.c_str());
}

void runAndCheck(const char* title, const std::vector<cmp::GroupResult>& results) {
    Summary s;
    report(results, s);
    printSummary(title, s);
    CHECK(s.problems.empty());
}

}  // namespace

TEST_SUITE("a-type-encoder real-time fidelity") {

TEST_CASE("a non-finite difference is a fidelity violation, not a skipped comparison (review, 2026-12-16)") {
    const double nan = std::nan("");
    // ε and the control ratio count a NaN or infinite difference, and a length mismatch, as unbounded.
    CHECK_FALSE(cmp::epsilonOf({1.0, nan, 2.0}, {1.0, 1.0, 2.0}) <= kBound);
    CHECK_FALSE(cmp::epsilonOf({1.0, 1.0}, {1.0, 1.0, 2.0}) <= kBound);
    CHECK_FALSE(cmp::controlRatioOf(1, 48000.0, {0.0, nan}, {0.0, 0.01}, sharedLimiterTables()) <= 1.0);
    // The mutant: an engine run that ended ok against a reference, with a NaN ε, must be a problem.
    cmp::GroupResult r;
    r.group.name = "NaN-injected mutant";
    cmp::BandRun b;
    b.band = 1;
    b.labStatus = lab::SolveStatus{lab::SolveFailure::none, 1, 0, 0, -1, lab::ResidualCheck{}, 0.0};
    b.lab13Status = b.labStatus;
    b.reference = cmp::Reference::lab;
    b.eps13 = 0.0;
    b.control13 = 0.0;
    for (cmp::EngineBand& e : b.engine) {
        e.status = b.labStatus;
        e.epsY = nan;
        e.controlRatio = 0.0;
    }
    r.bands.push_back(b);
    Summary s;
    report({r}, s);
    CHECK_FALSE(s.problems.empty());
    // And a band set's taps.
    cmp::GroupResult t;
    t.group.name = "NaN-injected mutant set";
    cmp::SetRun set;
    set.on = cmp::kStock;
    set.labStatus = lab::EncoderStatus{lab::SolveStatus{lab::SolveFailure::none, 0, 0, 0, -1, lab::ResidualCheck{}, 0.0}};
    set.lab13Status = set.labStatus;
    set.reference = cmp::Reference::lab;
    set.eps13 = {0.0, 0.0, 0.0};
    for (cmp::EngineSet& e : set.engine) {
        e.status = set.labStatus;
        e.eps = {0.0, nan, 0.0};
    }
    t.sets.push_back(set);
    Summary st;
    report({t}, st);
    CHECK_FALSE(st.problems.empty());
}

// The fixture's bursts and step on one engine path.
std::vector<cmp::GroupResult> fixtureResults(lab::RealtimeEnginePath path);

TEST_CASE("the fixture's bursts and step against the lab, trust region on and off") {
    runAndCheck("fixture bursts and step (48 kHz)", fixtureResults(lab::RealtimeEnginePath::scalar));
}

TEST_CASE("the vector path: the fixture's bursts and step against the lab") {
    if (!lab::vectorPathAvailable()) {
        std::printf("SKIPPED: the AVX2 four-band path is not available here\n");
        return;
    }
    runAndCheck("vector path: fixture bursts and step (48 kHz)", fixtureResults(lab::RealtimeEnginePath::vector));
}

std::vector<cmp::GroupResult> fixtureResults(lab::RealtimeEnginePath path) {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    const js::Document& traces = js::asArray(js::member(js::member(doc, "bursts", "fixture"), "traces", "bursts"), "bursts.traces");
    REQUIRE(traces.size() == 24);
    std::vector<cmp::GroupResult> results;
    for (std::size_t t = 0; t < traces.size(); ++t) {
        const std::string ctx = "bursts.traces[" + std::to_string(t) + "]";
        const int band = static_cast<int>(js::integerMember(traces[t], "band", ctx));
        const double level = js::doubleMember(traces[t], "levelDbv", ctx);
        const std::vector<double> x = js::asDoubleArray(js::member(traces[t], "x", ctx), ctx + ".x");
        cmp::GroupResult r;
        r.group.name = "fixture burst " + cmp::levelName(level);
        r.group.rateHz = 48000.0;
        // The burst's x is the band's input itself: within range by construction (a fixture level).
        r.bands.push_back(cmp::runBand(band, 48000.0, x, std::numeric_limits<double>::infinity(), sharedLimiterTables(),
                                       sharedStringTables(), path));
        results.push_back(r);
    }
    const js::Document& step = js::member(doc, "step", "fixture");
    const std::vector<double> pin10 = js::asDoubleArray(js::member(step, "pin10", "step"), "step.pin10");
    REQUIRE(pin10.size() == 36000);
    cmp::Group g{"fixture step", 48000.0, {}, {cmp::kStock}};
    results.push_back(cmp::runGroupOn(g, pin10, sharedLimiterTables(), sharedStringTables(), path));
    return results;
}

TEST_CASE("the edge cases, level steps and toggles at 48 kHz, trust region on and off") {
    std::vector<cmp::Group> groups = cmp::edgeCases(48000.0, sharedLimiterTables());
    for (const cmp::Group& g : cmp::stepsAndToggles(48000.0)) groups.push_back(g);
    runAndCheck("edges, steps and toggles (48 kHz)", cmp::runGroups(groups, sharedLimiterTables(), sharedStringTables(), threadCount()));
}

TEST_CASE("the vector path: the edge cases, level steps and toggles at 48 kHz") {
    if (!lab::vectorPathAvailable()) {
        std::printf("SKIPPED: the AVX2 four-band path is not available here\n");
        return;
    }
    std::vector<cmp::Group> groups = cmp::edgeCases(48000.0, sharedLimiterTables());
    for (const cmp::Group& g : cmp::stepsAndToggles(48000.0)) groups.push_back(g);
    runAndCheck("vector path: edges, steps and toggles (48 kHz)",
                cmp::runGroups(groups, sharedLimiterTables(), sharedStringTables(), threadCount(), lab::RealtimeEnginePath::vector));
}

// The whole comparison set's groups.
std::vector<cmp::Group> wholeSet() {
    std::vector<cmp::Group> groups;
    for (double rate : cmp::kComparisonRatesHz) {
        for (const cmp::Group& g : cmp::edgeCases(rate, sharedLimiterTables())) groups.push_back(g);
        for (const cmp::Group& g : cmp::stepsAndToggles(rate)) groups.push_back(g);
        for (const cmp::Group& g : cmp::loudStress(rate)) groups.push_back(g);
        for (const cmp::Group& g : cmp::toneBursts(rate)) groups.push_back(g);
    }
    return groups;
}

TEST_CASE("the whole comparison set at 44.1, 48, 96 and 192 kHz" * doctest::skip()) {
    const std::vector<cmp::Group> groups = wholeSet();
    std::printf("whole comparison set: %zu groups on %u threads\n", groups.size(), threadCount());
    runAndCheck("the whole comparison set (44.1, 48, 96, 192 kHz)",
                cmp::runGroups(groups, sharedLimiterTables(), sharedStringTables(), threadCount()));
}

TEST_CASE("the vector path: the whole comparison set at 44.1, 48, 96 and 192 kHz" * doctest::skip()) {
    REQUIRE_MESSAGE(lab::vectorPathAvailable(), "the AVX2 four-band path is not available here");
    const std::vector<cmp::Group> groups = wholeSet();
    std::printf("vector path, whole comparison set: %zu groups on %u threads\n", groups.size(), threadCount());
    runAndCheck("vector path: the whole comparison set (44.1, 48, 96, 192 kHz)",
                cmp::runGroups(groups, sharedLimiterTables(), sharedStringTables(), threadCount(), lab::RealtimeEnginePath::vector));
}

}  // TEST_SUITE
