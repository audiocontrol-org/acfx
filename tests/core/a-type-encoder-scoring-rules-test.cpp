// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-scoring-rules-test.cpp: the C1-C5 scoring rules in tools/a-type-encoder-scoring
// on hand-built inputs with analytic answers (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, Task 1).
//
// Models: wrapDegrees; summarise under P9 and under the every-cell convention, with a missing
//   value as the worst; cycleRms on sines and a constant; the stops and the settling rule on a
//   rendered envelope; the P10 level rule on hand-built magnitudes, an unsettled run a
//   mismatch; P9's cut-offs from the lab's generated band limits against validation-method.md's
//   table, and which C1 and C2 grid points lie above them; the vendored C1-C6 fixtures through the JSON reader, and the reader's
//   refusals.
// Omits: the band-limited level and the sine fit (a-type-encoder-scoring-measurement-test.cpp);
//   anything that needs the encoder (plan B, Tasks 2-4).
// Reference: validation-method.md; docs/a-type-encoder/research/README.md rows P9 and P10.

#include <doctest/doctest.h>

#include "a-type-encoder-scoring/band-limit-rule.h"
#include "a-type-encoder-scoring/cell-checks.h"
#include "a-type-encoder-scoring/fixtures.h"
#include "a-type-encoder-scoring/settling.h"
#include "a-type-encoder-scoring/small-signal.h"
#include "primitives/a-type-encoder/a-type-encoder-filter-tables.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace sc = acfx::tools::a_type_encoder_scoring;
const std::string kReferenceDir = ACFX_A_TYPE_ENCODER_REFERENCE_DIR;
constexpr double kPi = 3.14159265358979323846;

sc::CellCheck cell(const std::string& id, std::optional<double> error, std::optional<double> tolerance, bool above) {
    return {id, 0.0, 0.0, error, tolerance, above, ""};
}

std::vector<double> sine(double amplitude, double frequencyHz, double sampleRateHz, double phase, std::size_t n) {
    std::vector<double> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = amplitude * std::sin(2 * kPi * frequencyHz * static_cast<double>(i) / sampleRateHz + phase);
    }
    return out;
}

sc::FilterBandLimits generatedLimits48k() {
    namespace gen = acfx::a_type_encoder::generated;
    const auto& g = gen::kBandLimit48kHz;
    return {g.inputLowPass, {g.band[0], g.band[1], g.band[2], g.band[3]}};
}

// Equal to a value printed to 0.01 kHz in validation-method.md's table.
void checkKiloHertz(double hz, double printedKhz) {
    CHECK(std::fabs(hz / 1000.0 - printedKhz) <= 0.005);
}

// A scratch directory of its own, unique to this test run, removed afterwards.
class ScratchDirectory {
public:
    ScratchDirectory() {
        std::random_device entropy;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("acfx-scoring-" + std::to_string(stamp) + "-" + std::to_string(entropy()));
        std::filesystem::create_directory(path_);
    }
    ~ScratchDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }
    ScratchDirectory(const ScratchDirectory&) = delete;
    ScratchDirectory& operator=(const ScratchDirectory&) = delete;

    std::string write(const std::string& name, const std::string& text) const {
        const auto file = path_ / (name + ".json");
        std::ofstream(file) << text;
        return file.string();
    }

private:
    std::filesystem::path path_;
};

// A 1 kHz sine at 48 kHz (48 samples per cycle) whose amplitude is multiplied by `ratio` at every
// 20-cycle boundary (each 20 ms): any two adjacent 20-cycle windows ending at a boundary hold pure
// sines whose RMS differ by exactly that ratio.
struct StaircaseRun {
    double ratio;
    std::vector<double> rendered;
    std::span<const double> operator()(std::size_t n) {
        for (std::size_t i = rendered.size(); i < n; ++i) {
            const double amplitude = std::pow(ratio, static_cast<double>(i / 960));
            rendered.push_back(amplitude * std::sin(2 * kPi * 1000.0 * static_cast<double>(i) / 48000.0 + 0.4));
        }
        return rendered;
    }
};

}  // namespace

TEST_SUITE("a-type-encoder scoring") {

TEST_CASE("wrapDegrees wraps into the interval above -180 up to 180") {
    CHECK(sc::wrapDegrees(-180.0) == 180.0);
    CHECK(sc::wrapDegrees(540.0) == 180.0);
    CHECK(sc::wrapDegrees(-190.0) == doctest::Approx(170.0).epsilon(1e-15));
    CHECK(sc::wrapDegrees(10.0) == doctest::Approx(10.0).epsilon(1e-15));
}

TEST_CASE("summarise counts under P9 and with every cell judged, a missing value the worst") {
    sc::CurveCheck check{"C1", "magnitude", "dB",
                         {cell("pass", 0.3, 0.5, false), cell("fail", -0.7, 0.5, false),
                          cell("missing", std::nullopt, 0.5, false), cell("above", 2.0, 0.5, true),
                          cell("reported", 9.0, std::nullopt, false)}};
    const sc::CheckSummary s = sc::summarise(check);
    CHECK(s.bandLimitRule.judged == 3);
    CHECK(s.bandLimitRule.passed == 1);
    CHECK(s.bandLimitRule.failed == 2);
    REQUIRE(s.bandLimitRule.worst.has_value());
    CHECK(check.cells[*s.bandLimitRule.worst].id == "missing");
    CHECK(s.everyCellJudged.judged == 4);
    CHECK(s.everyCellJudged.passed == 1);
    CHECK(s.everyCellJudged.failed == 3);
    CHECK(check.cells[*s.everyCellJudged.worst].id == "missing");
    CHECK(s.aboveBandLimit == 1);
    CHECK(s.reportedOnly == 1);

    check.cells.erase(check.cells.begin() + 2);
    const sc::CheckSummary t = sc::summarise(check);
    CHECK(check.cells[*t.bandLimitRule.worst].id == "fail");
    CHECK(check.cells[*t.everyCellJudged.worst].id == "above");
    CHECK_THROWS_AS(sc::passes(check.cells.back()), std::logic_error);
}

TEST_CASE("cycleRms of a sine is A over root 2 and of a constant 0") {
    const double a = 0.7;
    // 1 kHz at 48 kHz (48 samples per cycle) and 5 kHz at 320 kHz (64 per cycle, C6's rate).
    for (const auto& [f, fs] : {std::pair{1000.0, 48000.0}, std::pair{5000.0, 320000.0}}) {
        const std::vector<double> x = sine(a, f, fs, 0.3, static_cast<std::size_t>(fs / f * 30));
        for (long k = 3; k < 20; ++k) {
            CHECK(sc::cycleRms(x, fs, f, k) == doctest::Approx(a / std::sqrt(2.0)).epsilon(1e-4));
        }
    }
    const std::vector<double> c(2000, 0.25);
    CHECK(std::fabs(sc::cycleRms(c, 48000.0, 5000.0, 10)) < 1e-15);
    // Samples before 0 s are the rest, 0; a sample past the end throws.
    CHECK(sc::cycleRms(std::vector<double>(100, 0.0), 48000.0, 5000.0, 0) == 0.0);
    CHECK_THROWS_AS(sc::cycleRms(std::vector<double>(10, 0.0), 48000.0, 5000.0, 1), std::out_of_range);
}

TEST_CASE("cycleRms at 5 kHz and 48 kHz reads the Catmull-Rom interpolant at the 64 phases") {
    // 9.6 samples per cycle: the window reads the interpolant, not the sine. The expectation is the
    // interpolant's RMS from its weight form, w(-1) = (-u + 2u^2 - u^3)/2, w(0) = (2 - 5u^2 + 3u^3)/2,
    // w(1) = (u + 4u^2 - 3u^3)/2, w(2) = (-u^2 + u^3)/2, applied to the analytic sine.
    const double a = 0.7, f = 5000.0, fs = 48000.0, phase = 0.3;
    const std::vector<double> x = sine(a, f, fs, phase, 500);
    const long k = 12;
    double values[64];
    double mean = 0;
    for (int j = 0; j < 64; ++j) {
        const double pos = (static_cast<double>(k) / f + (j + 0.5) / (64.0 * f)) * fs;
        const double i = std::floor(pos), u = pos - i;
        const double w[4] = {(-u + 2 * u * u - u * u * u) / 2, (2 - 5 * u * u + 3 * u * u * u) / 2,
                             (u + 4 * u * u - 3 * u * u * u) / 2, (-u * u + u * u * u) / 2};
        double v = 0;
        for (int m = -1; m <= 2; ++m) {
            v += w[m + 1] * a * std::sin(2 * kPi * f * (i + m) / fs + phase);
        }
        values[j] = v;
        mean += v / 64;
    }
    double sq = 0;
    for (double v : values) sq += (v - mean) * (v - mean);
    CHECK(sc::cycleRms(x, fs, f, k) == doctest::Approx(std::sqrt(sq / 64)).epsilon(1e-12));
}

TEST_CASE("the stops: at 40 Hz the first stop tried is 1 s") {
    CHECK(sc::stopsFor(40.0) == std::vector<double>{1.0, 2.0, 4.0});
    CHECK(sc::stopsFor(1000.0) == std::vector<double>{0.5, 1.0, 2.0, 4.0});
    CHECK_THROWS_AS(sc::stopsFor(9.0), std::invalid_argument);
}

TEST_CASE("a signal whose envelope settles at 1.5 s is reported settled at 2 s") {
    const double f = 1000.0, fs = 48000.0;
    std::vector<double> rendered;
    std::vector<std::size_t> asked;
    auto renderTo = [&](std::size_t n) -> std::span<const double> {
        asked.push_back(n);
        for (std::size_t i = rendered.size(); i < n; ++i) {
            const double t = static_cast<double>(i) / fs;
            const double amplitude = 1.0 + std::min(t, 1.5) / 1.5;
            rendered.push_back(amplitude * std::sin(2 * kPi * f * t));
        }
        return rendered;
    };
    sc::BandLimitedWindowMeter meter(fs, f);
    const sc::SettledLevel s = sc::settleOverStops(meter, renderTo);
    CHECK(s.settled);
    CHECK(s.stopSeconds == 2.0);
    CHECK(s.relativeChange < 1e-9);
    // The band-limited level is exact for the steady sine; the baseline's Catmull-Rom figure reads
    // it to its own 3.7e-6 relative at 48 samples per cycle.
    CHECK(s.outputRms == doctest::Approx(2.0 / std::sqrt(2.0)).epsilon(1e-10));
    CHECK(s.catmullRomRms == doctest::Approx(2.0 / std::sqrt(2.0)).epsilon(1e-4));
    CHECK(asked == std::vector<std::size_t>{24004, 48004, 96004});
    // A level whose pin 10 RMS is root 2 V: gain 0 dB.
    CHECK(std::fabs(sc::gainDbOnTestScale(s.outputRms, 20.0 * std::log10(std::sqrt(2.0)))) < 1e-9);
}

namespace {
struct LevelRun {
    double magnitudeDb;
    bool settled;
    double relativeChange;
    double stopSeconds;
};
}  // namespace

TEST_CASE("the small-signal level rule moves a pair that differs by 0.02 dB down 10 dB") {
    std::vector<double> measured;
    auto measure = [&](double level) {
        measured.push_back(level);
        return LevelRun{level >= -80.0 ? 1.02 : 1.0, true, 0.0, 0.5};
    };
    const auto out = sc::applySmallSignalLevelRule<LevelRun>(measure);
    CHECK(out.accepted);
    CHECK(*out.levelDbv == -90.0);
    REQUIRE(out.pairs.size() == 2);
    CHECK(out.pairs[0].differenceDb == doctest::Approx(0.02).epsilon(1e-9));
    CHECK(out.pairs[1].lowerDbv == -100.0);
    CHECK(measured == std::vector<double>{-80.0, -90.0, -100.0});

    auto agreeing = [](double) { return LevelRun{0.5, true, 0.0, 0.5}; };
    const auto first = sc::applySmallSignalLevelRule<LevelRun>(agreeing);
    CHECK(*first.levelDbv == -80.0);
    CHECK(first.pairs.size() == 1);
}

TEST_CASE("a frequency never within 0.01 dB by -140 dBV is a small-signal mismatch") {
    std::vector<double> measured;
    auto drifting = [&](double level) {
        measured.push_back(level);
        return LevelRun{0.002 * level, true, 0.0, 0.5};  // every pair 10 dB apart differs by 0.02 dB
    };
    const auto out = sc::applySmallSignalLevelRule<LevelRun>(drifting);
    CHECK_FALSE(out.accepted);
    CHECK_FALSE(out.levelDbv.has_value());
    REQUIRE(out.pairs.size() == 6);
    CHECK(out.pairs.back().upperDbv == -130.0);
    CHECK(out.pairs.back().lowerDbv == -140.0);
    CHECK(measured.size() == 7);
    CHECK(out.reason.find("by −140 dBV") != std::string::npos);
}

TEST_CASE("an unsettled small-signal run is a mismatch with its reason") {
    std::vector<double> measured;
    auto unsettledBelow = [&](double level) {
        measured.push_back(level);
        return LevelRun{level >= -80.0 ? 1.02 : 1.0, level > -95.0, 0.004, 4.0};
    };
    const auto out = sc::applySmallSignalLevelRule<LevelRun>(unsettledBelow);
    CHECK_FALSE(out.accepted);
    CHECK(out.pairs.size() == 1);
    CHECK(measured == std::vector<double>{-80.0, -90.0, -100.0});
    CHECK(out.reason.find("the run at -100 dBV did not settle (relative change 0.004 at the 4 s stop)") != std::string::npos);
}

TEST_CASE("the settling rule: adjacent windows 0.19% apart settle at the first stop") {
    StaircaseRun run{1.0019, {}};
    sc::BandLimitedWindowMeter meter(48000.0, 1000.0);
    const sc::SettledLevel s = sc::settleOverStops(meter, run);
    CHECK(s.settled);
    CHECK(s.stopSeconds == 0.5);
    // The last window (0.48-0.5 s) has amplitude 1.0019^24, the earlier (0.46-0.48 s) 1.0019^23.
    CHECK(s.relativeChange == doctest::Approx(0.0019).epsilon(1e-9));
    CHECK(s.outputRms == doctest::Approx(std::pow(1.0019, 24) / std::sqrt(2.0)).epsilon(1e-10));
}

TEST_CASE("the settling rule: adjacent windows 0.21% apart never settle and end at the last stop") {
    StaircaseRun run{1.0021, {}};
    sc::BandLimitedWindowMeter meter(48000.0, 1000.0);
    const sc::SettledLevel s = sc::settleOverStops(meter, run);
    CHECK_FALSE(s.settled);
    CHECK(s.stopSeconds == 4.0);
    CHECK(s.relativeChange == doctest::Approx(0.0021).epsilon(1e-9));
}

TEST_CASE("the settling test is inclusive at 0.2%") {
    CHECK(sc::settledBy(0.002));
    CHECK_FALSE(sc::settledBy(std::nextafter(0.002, 1.0)));
    CHECK(sc::settledBy(0.0));
}

TEST_CASE("the Catmull-Rom companion figure is the 20 cycles ending at the stop") {
    // A ramped amplitude makes windows a cycle apart differ.
    std::vector<double> rendered;
    auto ramp = [&](std::size_t n) -> std::span<const double> {
        for (std::size_t i = rendered.size(); i < n; ++i) {
            const double t = static_cast<double>(i) / 48000.0;
            rendered.push_back((1.0 + 2.0 * t) * std::sin(2 * kPi * 1000.0 * t));
        }
        return rendered;
    };
    sc::BandLimitedWindowMeter meter(48000.0, 1000.0);
    const sc::SettledLevel s = sc::settleOverStops(meter, ramp);
    REQUIRE_FALSE(s.settled);
    CHECK(s.catmullRomRms == sc::windowRms(rendered, 48000.0, 1000.0, s.stopSeconds, 20));
    CHECK(s.catmullRomRms != sc::windowRms(rendered, 48000.0, 1000.0, s.stopSeconds - 1e-3, 20));
}

TEST_CASE("P9: each band's limit maps to its own band, on both paths") {
    // Distinct, unordered limits, the input low-pass above two of them.
    const sc::FilterBandLimits limits{16000.0, {15000.0, 12500.0, 17000.0, 13500.0}};
    using P = sc::MeasuredPath;
    const sc::BandsOn b1{true, false, false, false}, b2{false, true, false, false}, b3{false, false, true, false},
        b4{false, false, false, true}, studio{false, false, true, true}, stock{true, true, true, true},
        allOff{false, false, false, false};
    CHECK(sc::bandLimitCutoffHz(P::pin10ToPin4, b1, limits) == 15000.0);
    CHECK(sc::bandLimitCutoffHz(P::pin10ToPin4, b2, limits) == 12500.0);
    CHECK(sc::bandLimitCutoffHz(P::pin10ToPin4, b3, limits) == 16000.0);
    CHECK(sc::bandLimitCutoffHz(P::pin10ToPin4, b4, limits) == 13500.0);
    CHECK(sc::bandLimitCutoffHz(P::pin10ToPin4, studio, limits) == 13500.0);
    CHECK(sc::bandLimitCutoffHz(P::pin10ToPin4, stock, limits) == 12500.0);
    CHECK(sc::bandLimitCutoffHz(P::pin10ToPin4, allOff, limits) == 16000.0);
    CHECK(sc::bandLimitCutoffHz(P::correctionTaps, b1, limits) == 15000.0);
    CHECK(sc::bandLimitCutoffHz(P::correctionTaps, b2, limits) == 12500.0);
    CHECK(sc::bandLimitCutoffHz(P::correctionTaps, b3, limits) == 17000.0);
    CHECK(sc::bandLimitCutoffHz(P::correctionTaps, b4, limits) == 13500.0);
    CHECK(sc::bandLimitCutoffHz(P::correctionTaps, studio, limits) == 13500.0);
    // At the cut-off a cell is judged; just above it, reported.
    CHECK_FALSE(sc::aboveBandLimit(12500.0, 12500.0));
    CHECK(sc::aboveBandLimit(std::nextafter(12500.0, 2e4), 12500.0));
}

TEST_CASE("the small-signal level rule accepts an agreement of exactly 0.01 dB") {
    // "agrees within 0.01 dB" (validation-method.md, C1) is inclusive.
    auto exact = [](double level) { return LevelRun{level >= -80.0 ? 0.01 : 0.0, true, 0.0, 0.5}; };
    const auto out = sc::applySmallSignalLevelRule<LevelRun>(exact);
    REQUIRE(out.pairs.size() == 1);
    CHECK(out.pairs[0].differenceDb == 0.01);
    CHECK(out.accepted);
    CHECK(*out.levelDbv == -80.0);
}

TEST_CASE("P9: the 48 kHz cut-offs from the generated band limits equal validation-method.md's table") {
    const sc::FilterBandLimits limits = generatedLimits48k();
    const sc::BandsOn stock{true, true, true, true}, studio{false, false, true, true}, allOff{false, false, false, false};
    using P = sc::MeasuredPath;
    for (const sc::BandsOn& on : {stock, studio, allOff, sc::BandsOn{true, false, false, false},
                                  sc::BandsOn{false, true, false, false}, sc::BandsOn{false, false, true, false},
                                  sc::BandsOn{false, false, false, true}}) {
        checkKiloHertz(sc::bandLimitCutoffHz(P::pin10ToPin4, on, limits), 12.20);
    }
    checkKiloHertz(sc::bandLimitCutoffHz(P::correctionTaps, stock, limits), 13.00);
    checkKiloHertz(sc::bandLimitCutoffHz(P::correctionTaps, studio, limits), 13.67);
    CHECK_THROWS_AS(sc::bandLimitCutoffHz(P::correctionTaps, allOff, limits), std::invalid_argument);
    CHECK(sc::bandLimitRuleApplies(48000.0));
    CHECK(sc::bandLimitRuleApplies(44100.0));
    CHECK_FALSE(sc::bandLimitRuleApplies(96000.0));
    CHECK_THROWS_AS(sc::bandLimitRuleApplies(64000.0), std::invalid_argument);
}

TEST_CASE("P9: a 15.9 kHz C2 stock cell and a 12.6 kHz C1 cell are reported, not judged") {
    const sc::FilterBandLimits limits = generatedLimits48k();
    const double c2Stock = sc::bandLimitCutoffHz(sc::MeasuredPath::correctionTaps, {true, true, true, true}, limits);
    const double c1 = sc::bandLimitCutoffHz(sc::MeasuredPath::pin10ToPin4, {true, true, true, true}, limits);
    CHECK(sc::aboveBandLimit(15886.6, c2Stock));
    CHECK(sc::aboveBandLimit(12619.1, c1));
    CHECK_FALSE(sc::aboveBandLimit(12619.1, c2Stock));
    sc::CurveCheck check{"C2", "relDeg", "deg",
                         {cell("stock 15886.6 Hz", 5.0, 3.0, sc::aboveBandLimit(15886.6, c2Stock)),
                          cell("stock 1000.0 Hz", 1.0, 3.0, false)}};
    const sc::CheckSummary s = sc::summarise(check);
    CHECK(s.bandLimitRule.judged == 1);
    CHECK(s.bandLimitRule.failed == 0);
    CHECK(s.aboveBandLimit == 1);
    CHECK(s.everyCellJudged.failed == 1);

    // The grid points above the cut-offs, read from the C1 grid: 12.6, 15.9 and 20 kHz for C1;
    // 15.9 and 20 kHz for C2 at 48 kHz (validation-method.md's table).
    const sc::Fixture f = sc::loadFixture(kReferenceDir + "/C1.json");
    const std::vector<double> hz = sc::numbers(f.series.at(0), "hz");
    std::vector<long> aboveC1, aboveC2;
    for (double h : hz) {
        if (sc::aboveBandLimit(h, c1)) aboveC1.push_back(std::lround(h / 100.0));
        if (sc::aboveBandLimit(h, c2Stock)) aboveC2.push_back(std::lround(h / 100.0));
    }
    CHECK(aboveC1 == std::vector<long>{126, 159, 200});
    CHECK(aboveC2 == std::vector<long>{159, 200});
}

TEST_CASE("the vendored C1-C6 fixtures read through the JSON reader") {
    const std::pair<const char*, std::pair<std::size_t, std::size_t>> expected[] = {
        {"C1", {7, 31}}, {"C2", {2, 31}}, {"C3", {24, 71}}, {"C4", {15, 31}}, {"C5", {2, 31}}, {"C6", {4, 8}}};
    for (const auto& [curve, shape] : expected) {
        const sc::Fixture f = sc::loadFixture(kReferenceDir + "/" + curve + ".json");
        CHECK(f.curve == curve);
        REQUIRE(f.series.size() == shape.first);
        for (const auto& s : f.series) {
            CHECK(s.rows.size() == shape.second);
        }
    }
    const sc::Fixture c3 = sc::loadFixture(kReferenceDir + "/C3.json");
    CHECK(sc::coordinate(c3.series.at(0), "frequencyHz") == 40.0);
    CHECK(sc::plusMinus(&c3.tolerances.at(0), "C3") == 0.5);
    CHECK(sc::booleans(c3.series.at(0), "boostValid").size() == 71);
    CHECK_THROWS_AS(sc::column(c3.series.at(0), "noSuchColumn"), std::runtime_error);
    CHECK_THROWS_AS(sc::numbers(c3.series.at(0), "settled"), std::runtime_error);
    const sc::Fixture c1 = sc::loadFixture(kReferenceDir + "/C1.json");
    CHECK_THROWS_AS(sc::plusMinus(&c1.tolerances.at(1), "C1 own phase"), std::runtime_error);
}

TEST_CASE("the fixture reader refuses an unknown format, a curve outside C1-C6 and a missing member") {
    const ScratchDirectory dir;
    const auto writeScratchJson = [&](const std::string& name, const std::string& text) { return dir.write(name, text); };
    const std::string body = R"("quantity": "q", "provenance": {}, "tolerances": [], "series": [], "notes": [])";
    CHECK_NOTHROW(sc::loadFixture(writeScratchJson("good", R"({"format": "cat22-reference-curve", "curve": "C1", )" + body + "}")));
    CHECK_THROWS_WITH_AS(sc::loadFixture(writeScratchJson("format", R"({"format": "other", "curve": "C1", )" + body + "}")),
                         doctest::Contains("format"), std::runtime_error);
    CHECK_THROWS_AS(sc::loadFixture(writeScratchJson("curve", R"({"format": "cat22-reference-curve", "curve": "gain-stage", )" + body + "}")),
                    std::runtime_error);
    CHECK_THROWS_WITH_AS(
        sc::loadFixture(writeScratchJson("missing", R"({"format": "cat22-reference-curve", "curve": "C1", "quantity": "q", "provenance": {}, "tolerances": [], "notes": []})")),
        doctest::Contains("series"), std::runtime_error);
    CHECK_THROWS_AS(
        sc::loadFixture(writeScratchJson("width", R"({"format": "cat22-reference-curve", "curve": "C1", "quantity": "q", "provenance": {}, "tolerances": [], "notes": [],
            "series": [{"variant": "stock", "label": "s", "coordinates": {}, "columns": ["hz", "x"], "rows": [[1]], "internalCorrectnessOnly": false}]})")),
        std::runtime_error);
}

}  // TEST_SUITE
