// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-scoring-runner-test.cpp: the C1-C6 run list and the run pool in
// tools/a-type-encoder-scoring (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md,
// Task 2).
//
// Models: the run list holds exactly the runs the fixtures need, the counts computed here from the
//   fixture files (C3 stock, studio trick and all off, each 8 frequencies × 71 levels; every C3
//   boost's matched all-off run; C4's and C6's rows; P10's jobs from C1's grid in every series);
//   the longest-first order is a permutation of the list, non-increasing in estimated cost, ties by
//   index; the pool stores each result at its run's index whatever the job count, and a failing job
//   stops the pool with its name; the report prints numbers as JavaScript's toPrecision(6) does, and
//   C1's and C3's agreement-only verdict counts the stock and studio-trick cells alone.
// Omits: running the encoder (the runner's determinism check, Task 2 Step 3).
// Reference: the vendored fixtures.

#include <doctest/doctest.h>

#include "a-type-encoder-scoring/report-writer.h"
#include "a-type-encoder-scoring/run-list.h"
#include "a-type-encoder-scoring/run-pool.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace {

namespace sc = acfx::tools::a_type_encoder_scoring;
const std::string kReferenceDir = ACFX_A_TYPE_ENCODER_REFERENCE_DIR;

std::size_t rowsOf(const sc::Fixture& f, const std::string& variant) {
    std::size_t n = 0;
    for (const auto& s : f.series) {
        if (s.variant == variant) n += s.rows.size();
    }
    return n;
}

}  // namespace

TEST_SUITE("a-type-encoder scoring runner") {

TEST_CASE("the run list holds exactly the runs the fixtures need") {
    const sc::ReferenceFixtures f = sc::loadReferenceFixtures(kReferenceDir);
    const std::vector<sc::Run> runs = sc::buildRunList(f);
    std::map<std::tuple<std::string, std::string>, std::size_t> count;
    std::size_t c6At48 = 0, c6PerCycle = 0;
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const sc::Run& r = runs[i];
        CHECK(r.index == i);
        CHECK(r.estimatedCost > 0);
        ++count[{r.criterion, r.variant}];
        if (r.kind == sc::RunKind::c6Step) {
            if (r.sampleRateHz == 48000.0) {
                ++c6At48;
            } else {
                CHECK(r.sampleRateHz == 64.0 * r.frequencyHz);
                ++c6PerCycle;
            }
        }
    }
    for (const std::string v : {"stock", "studio-trick", "direct-path"}) {
        CHECK(count[{"C3", v}] == rowsOf(f.c3, v));
        CHECK(count[{"C3", v}] == 8 * 71);
        CHECK(count[{"C4", v}] == rowsOf(f.c4, v));
    }
    CHECK(count[{"C4", "stock"}] + count[{"C4", "studio-trick"}] + count[{"C4", "direct-path"}] == 465);
    std::size_t c6Rows = rowsOf(f.c6, "stock") + rowsOf(f.c6, "studio-trick");
    CHECK(c6At48 == c6Rows);
    CHECK(c6PerCycle == c6Rows);
    std::size_t p10 = 0;
    for (const auto& s : f.c1.series) {
        CHECK(count[{"C1", s.variant}] == s.rows.size());
        p10 += s.rows.size();
    }
    CHECK(p10 == 7 * 31);
    CHECK(runs.size() == p10 + 3 * 8 * 71 + 465 + 2 * c6Rows);

    // Every C3 boost has its matched all-off run, and every P10 job starts at -80 dBV.
    std::set<std::pair<double, double>> allOff;
    for (const sc::Run& r : runs) {
        if (r.criterion == "C3" && r.variant == "direct-path") allOff.insert({r.frequencyHz, r.levelDbv});
    }
    for (const sc::Run& r : runs) {
        if (r.criterion == "C3" && r.variant != "direct-path") CHECK(allOff.count({r.frequencyHz, r.levelDbv}) == 1);
        if (r.kind == sc::RunKind::smallSignal) CHECK(r.levelDbv == -80.0);
    }
}

TEST_CASE("the longest-first order is a permutation, non-increasing in estimated cost, ties by index") {
    const std::vector<sc::Run> runs = sc::buildRunList(sc::loadReferenceFixtures(kReferenceDir));
    const std::vector<std::size_t> order = sc::longestFirstOrder(runs);
    std::vector<std::size_t> sorted = order;
    std::sort(sorted.begin(), sorted.end());
    for (std::size_t i = 0; i < sorted.size(); ++i) REQUIRE(sorted[i] == i);
    for (std::size_t k = 1; k < order.size(); ++k) {
        const sc::Run& a = runs[order[k - 1]];
        const sc::Run& b = runs[order[k]];
        CHECK(a.estimatedCost >= b.estimatedCost);
        if (a.estimatedCost == b.estimatedCost) CHECK(order[k - 1] < order[k]);
    }
    CHECK(sc::everyKth(10, 4) == std::vector<std::size_t>{0, 4, 8});
}

TEST_CASE("the pool stores each result at its index whatever the job count, and stops on a failure") {
    const std::vector<std::size_t> order{5, 3, 9, 0, 1, 2, 4, 6, 7, 8};
    for (std::size_t jobs : {1, 3, 8}) {
        std::vector<std::optional<int>> results(10);
        sc::runPool<int, int>(
            jobs, order, results, [] { return 0; }, [](int&, std::size_t i) { return static_cast<int>(i * i); },
            [](std::size_t i) { return std::to_string(i); });
        for (std::size_t i = 0; i < 10; ++i) CHECK(*results[i] == static_cast<int>(i * i));
    }
    std::vector<std::optional<int>> results(10);
    const auto failing = [&] {
        sc::runPool<int, int>(
            2, order, results, [] { return 0; },
            [](int&, std::size_t i) -> int {
                if (i == 9) throw std::runtime_error("encoder failure");
                return 1;
            },
            [](std::size_t i) { return "run " + std::to_string(i); });
    };
    CHECK_THROWS_WITH_AS(failing(), "run 9: encoder failure", std::runtime_error);
}

TEST_CASE("report numbers follow JavaScript toPrecision(6)") {
    using W = sc::ReportWriter;
    // Expected strings from ECMA-262 Number.prototype.toPrecision with precision 6.
    CHECK(W::precision6(14.4743) == "14.4743");
    CHECK(W::precision6(100.0) == "100.000");
    CHECK(W::precision6(-0.5) == "-0.500000");
    CHECK(W::precision6(0.0) == "0.00000");
    CHECK(W::precision6(0.000119752) == "0.000119752");
    CHECK(W::precision6(1e-6) == "0.00000100000");
    CHECK(W::precision6(1.23456789e-7) == "1.23457e-7");
    CHECK(W::precision6(123456.4) == "123456");
    CHECK(W::precision6(1234567.0) == "1.23457e+6");
    CHECK(W::precision6(999999.7) == "1.00000e+6");
    CHECK(W::precision6(std::nullopt) == "none");
}

TEST_CASE("the agreement-only verdict counts stock and studio-trick cells alone") {
    const std::optional<double> tol = 0.5;
    sc::CurveCheck c{"C3", "static gain, pin 4 / pin 10", "dB",
                     {{"stock 1000 Hz -30 dBV", 1.0, 1.0, 0.1, tol, false, ""},
                      {"studio-trick 1000 Hz -30 dBV", 1.0, 1.0, 0.2, tol, false, ""},
                      {"direct-path 1000 Hz -30 dBV", 1.0, 1.0, 0.9, tol, false, ""},
                      {"stock 15000 Hz -30 dBV", 1.0, 1.0, 2.0, tol, true, ""}}};
    const sc::CheckSummary a = sc::summarise(sc::ReportWriter::agreementSeries(c));
    CHECK(a.bandLimitRule.judged == 2);
    CHECK(a.bandLimitRule.failed == 0);
    CHECK(a.aboveBandLimit == 1);
    sc::ReportWriter w;
    w.check(c, true, true);
    w.summary();
    CHECK(w.text().find("C3 static gain, pin 4 / pin 10: PASS (agreement only, stock and studio trick: 2/2 judged cells "
                        "within tolerance; 1 above the band limit reported, not judged) | all series (comparable with "
                        "the TypeScript baseline): FAIL (2/3") != std::string::npos);
}

TEST_CASE("a mismatch as the worst judged cell is labelled, with the largest error with a value after it") {
    const std::optional<double> tol = 10.0;
    sc::CurveCheck c{"C6", "afterDrive t10/t90 (percent of the fixture time)", "%",
                     {{"a t10", 1.0, 1.0, 4.0, tol, false, ""},
                      {"b t10", 1.0, 1.0, std::nullopt, tol, false, "mismatch: resolution-limited"},
                      {"c t10", 1.0, 1.0, -30.0, tol, false, ""}}};
    sc::ReportWriter w;
    w.checkListingAll(c, "C6 at 48 kHz");
    CHECK(w.text().find("  worst judged (a mismatch, no value; the missing-result rule): b t10:") != std::string::npos);
    CHECK(w.text().find("  largest judged error with a value: c t10: acfx 1.00000, fixture 1.00000, error -30.000 %") !=
          std::string::npos);
}

}  // TEST_SUITE
