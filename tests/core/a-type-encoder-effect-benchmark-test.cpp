// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-benchmark-test.cpp: the A-type encoder effect's ceilings and cost (core
// effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5, R4, R5).
//
// Models, run on purpose in the shipping-flag measurement targets (tests/a-type-encoder-tests.cmake;
// each skipped by default, -tc=<name> --no-skip, ACFX_REALTIME_ENGINE_PATH = scalar or vector):
//   - "write the effect's ceilings": the effect's real-time ceiling (measureConfirmedCeiling,
//     a-type-encoder-realtime-benchmark-support.h: the highest level at which every 32-sample block
//     of the stock engine stays within its budget, median of 5), for one channel and for a stereo
//     instance unlinked and linked (two engines run per sample as the effect runs them, the same
//     input; operator amendments to R5, 2026-12-17), each failing level counted only when it fails
//     again: it is measured twice more and fails when at least 2 of the 3 runs fail ("confirm
//     before counting", operator, 2026-12-17; every vote is logged), at each rate the effect
//     supports, written into core/primitives/a-type-encoder/a-type-encoder-ceilings.h as this
//     build's, path's, channel count's and link's rows (every other row kept), with the machine,
//     the load and the date in the row's comment. The one-minute load is checked (refused above
//     1.5) and recorded just before each rate and layout is measured (M5). ACFX_CEILING_RATES
//     (comma-separated rates in Hz) and ACFX_CEILING_LAYOUTS (mono, stereo, linked,
//     linked-differing; all when unset) limit a run, so a build and path can be measured row by
//     row (the other rows are kept). A linked row holds two measurements, "linked" (the same
//     signal on both channels) and "linked-differing" (the same sine, the right channel 10 dB
//     lower), both recorded in its comment, and pins the lower (operator decision M-g,
//     2026-12-18); measuring one keeps the other from the row's comment;
//   - "the effect's ceilings hold": a fresh confirmed measurement per rate and layout is not lower
//     than the pinned row minus 1 dB (as the engine's ceiling test); a row at or below the floor is
//     not judged;
//   - "the effect's cost": at 48 kHz, mean time per sample of the effect (mono, defaults, blocks of
//     32 and of 512) against the bare engine's (process() in blocks of 32) on the same 10 s input
//     (a 1 kHz sine ramp from −40 to +10 dBV, then −20 dBV noise), median of 5 runs; the overhead
//     is reported against the design's target (under 5% of the engine's mean; a report, not a
//     gate). Also a stereo instance's worst 32-sample block against a mono one's (R5).
//   - "the measurement build is the build it measures" (not skipped): the compiler-derived build
//     identity is the target's variant (operator decisions "detect and use", "only the measured
//     flags", 2026-12-17); the writer checks it too.
// Omits: the warning's state at the design §5 rows (a-type-encoder-effect-ceilings-test.cpp, in
//   the regular tests, from the pinned table).

#include <doctest/doctest.h>

#include "core/a-type-encoder-realtime-benchmark-support.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <limits>
#include <regex>
#include <utility>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace acfx::test_support::a_type_encoder_realtime_benchmark;
using acfx::ATypeEncoderEffect;

constexpr double kMaxLoad = 1.5;

double loadAverage() {
    std::FILE* f = std::fopen("/proc/loadavg", "r");
    if (f == nullptr) return std::numeric_limits<double>::quiet_NaN();
    double load = std::numeric_limits<double>::quiet_NaN();
    if (std::fscanf(f, "%lf", &load) != 1) load = std::numeric_limits<double>::quiet_NaN();
    std::fclose(f);
    return load;
}

std::string cpuName() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("model name", 0) == 0) return line.substr(line.find(':') + 2);
    return "unknown CPU";
}

// The rates to measure: ACFX_CEILING_RATES (comma-separated Hz), or every supported rate.
std::vector<double> ratesToMeasure() {
    const char* env = std::getenv("ACFX_CEILING_RATES");
    std::vector<double> out;
    if (env == nullptr) {
        out.assign(ATypeEncoderEffect::kSupportedRatesHz.begin(), ATypeEncoderEffect::kSupportedRatesHz.end());
        return out;
    }
    std::stringstream in(env);
    for (std::string item; std::getline(in, item, ',');) {
        const double r = std::stod(item);
        bool supported = false;
        for (double s : ATypeEncoderEffect::kSupportedRatesHz) supported = supported || s == r;
        REQUIRE_MESSAGE(supported, "ACFX_CEILING_RATES: " << item << " Hz is not a supported rate");
        out.push_back(r);
    }
    return out;
}

// The linked rows' differing-level material: the second channel this many dB below the first
// (operator decision M-g, 2026-12-18).
constexpr double kDifferingLevelDb = -10.0;

// The layouts to measure: ACFX_CEILING_LAYOUTS (comma-separated: mono, stereo, linked,
// linked-differing), or all.
std::vector<Layout> layoutsToMeasure() {
    const char* env = std::getenv("ACFX_CEILING_LAYOUTS");
    const std::string list = env == nullptr ? "mono,stereo,linked,linked-differing" : env;
    std::vector<Layout> out;
    std::stringstream in(list);
    for (std::string item; std::getline(in, item, ',');) {
        REQUIRE_MESSAGE((item == "mono" || item == "stereo" || item == "linked" || item == "linked-differing"),
                        "ACFX_CEILING_LAYOUTS: " << item << " is not mono, stereo, linked or linked-differing");
        if (item == "mono") out.push_back(Layout{1, false});
        if (item == "stereo") out.push_back(Layout{2, false});
        if (item == "linked") out.push_back(Layout{2, true});
        if (item == "linked-differing") out.push_back(Layout{2, true, kDifferingLevelDb});
    }
    return out;
}

const char* layoutName(Layout l) {
    if (l.channels == 1) return "mono";
    if (!l.linked) return "stereo";
    return l.secondChannelDb == 0.0 ? "stereo linked" : "stereo linked, right 10 dB lower";
}

// A linked row holds two measurements, the same signal on both channels and the differing-level
// material, and pins the lower (operator decision M-g, 2026-12-18); its comment records both:
//   // same-signal +34 dBV (load 1.35, 2026-12-17), differing-level +30 dBV (load 1.20, 2026-12-18); <CPU>
// A row from before M-g (comment "<CPU>, load L, D") holds the same-signal measurement alone.
struct LinkedMeasurement {
    bool present = false;
    double dbv = 0.0;
    std::string load, date;
};

std::string ceilingWord(double v) {
    if (std::isinf(v)) return "floor";
    char t[16];
    std::snprintf(t, sizeof t, "%+.0f dBV", v);
    return t;
}

double rowValue(const std::string& line) {
    const std::size_t close = line.find("},");
    const std::size_t comma = line.rfind(", ", close);
    const std::string v = line.substr(comma + 2, close - comma - 2);
    return v == "kAtOrBelowFloor" ? -std::numeric_limits<double>::infinity() : std::stod(v);
}

LinkedMeasurement parseMeasurement(const std::string& line, const std::string& tag) {
    const std::regex re(tag + R"( (floor|[+-]\d+ dBV) \(load ([0-9.]+), ([0-9-]+)\))");
    std::smatch m;
    if (!std::regex_search(line, m, re)) return {};
    const double v = m[1] == "floor" ? -std::numeric_limits<double>::infinity() : std::stod(m[1].str());
    return {true, v, m[2].str(), m[3].str()};
}

// The same-signal and differing-level measurements an existing linked row holds.
std::pair<LinkedMeasurement, LinkedMeasurement> linkedMeasurements(const std::string& line) {
    if (line.empty()) return {};
    if (line.find("same-signal ") != std::string::npos || line.find("differing-level ") != std::string::npos)
        return {parseMeasurement(line, "same-signal"), parseMeasurement(line, "differing-level")};
    std::smatch m;
    const std::regex legacy(R"(load ([0-9.]+), ([0-9-]+)$)");
    LinkedMeasurement same;
    if (std::regex_search(line, m, legacy)) same = {true, rowValue(line), m[1].str(), m[2].str()};
    return {same, {}};
}

std::string measurementText(const char* tag, const LinkedMeasurement& m) {
    return std::string(tag) + " " + ceilingWord(m.dbv) + " (load " + m.load + ", " + m.date + ")";
}

// The one-minute load, required at or below kMaxLoad just before a measurement.
double loadBeforeMeasuring() {
    const double load = loadAverage();
    REQUIRE_MESSAGE(load <= kMaxLoad, "the one-minute load is " << load << ": ceilings are not measured on a busy machine");
    return load;
}

// One confirmation vote, logged (a level whose first run failed).
void logVote(double level, const acfx::test_support::a_type_encoder_ceiling_search::LevelVerdict& v) {
    std::printf("  confirm %+.0f dBV: %d of %d runs failed: %s\n", level, v.failures, v.runs, v.passes ? "passes" : "fails");
    std::fflush(stdout);
}

bool measuredVectorPath() {
    const lab::RealtimeEnginePath p = enginePath();
    REQUIRE_MESSAGE(p != lab::RealtimeEnginePath::automatic, "set ACFX_REALTIME_ENGINE_PATH to scalar or vector");
    if (p == lab::RealtimeEnginePath::vector) REQUIRE(lab::vectorPathAvailable());
    return p == lab::RealtimeEnginePath::vector;
}

const char* ceilingsHeader() { return ACFX_SOURCE_DIR "/core/primitives/a-type-encoder/a-type-encoder-ceilings.h"; }

std::string dbvText(double v) {
    if (std::isinf(v)) return "kAtOrBelowFloor";
    char t[32];
    std::snprintf(t, sizeof t, "%.1f", v);
    return t;
}

// The 10 s cost input in volts at pin 10: a 1 kHz sine ramping −40 to +10 dBV over 5 s, then 5 s
// of −20 dBV uniform noise.
std::vector<double> costInput(double rate) {
    constexpr double kPi = 3.14159265358979323846;
    std::vector<double> x;
    const long half = std::lround(5.0 * rate);
    for (long i = 0; i < half; ++i) {
        const double dbv = -40.0 + 50.0 * static_cast<double>(i) / static_cast<double>(half);
        x.push_back(std::sqrt(2.0) * std::pow(10.0, dbv / 20.0) * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / rate));
    }
    std::uint64_t s = 0x9E3779B97F4A7C15ull;
    for (long i = 0; i < half; ++i) {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        const double u = static_cast<double>(s >> 11) * (1.0 / 9007199254740992.0);
        x.push_back(0.1 * std::sqrt(3.0) * (2.0 * u - 1.0));
    }
    return x;
}

struct EffectCost {
    double meanNsPerSample = 0.0, worstBlockNs = 0.0;
};

// The effect over the input (as float units at the default Reference), channels 1 or 2 (both the
// same input), in blocks of `block`; each block timed; the median of 5 runs of the total and of the
// worst block.
EffectCost timeEffect(const std::vector<double>& pin10, double rate, int channels, std::size_t block) {
    const double k = acfx::a_type_encoder_effect::voltsPerUnit(-18.0);
    std::vector<float> units(pin10.size());
    for (std::size_t i = 0; i < pin10.size(); ++i) units[i] = static_cast<float>(pin10[i] / k);
    std::array<double, kRepeats> totals{}, worsts{};
    for (int r = 0; r < kRepeats; ++r) {
        ATypeEncoderEffect fx;
        fx.setEnginePath(enginePath());
        fx.prepare(acfx::ProcessContext{rate, static_cast<int>(block), channels});
        std::vector<float> l = units, rr = units;
        double total = 0.0, worst = 0.0;
        for (std::size_t at = 0; at < units.size(); at += block) {
            const int n = static_cast<int>(std::min(block, units.size() - at));
            float* chans[2] = {l.data() + at, rr.data() + at};
            acfx::AudioBlock io(chans, channels, n);
            const Clock::time_point start = Clock::now();
            fx.process(io);
            const double ns = nsSince(start);
            total += ns;
            worst = std::max(worst, ns);
        }
        REQUIRE_FALSE(fx.status().failed);
        totals[static_cast<std::size_t>(r)] = total;
        worsts[static_cast<std::size_t>(r)] = worst;
    }
    return {median(totals) / static_cast<double>(pin10.size()), median(worsts)};
}

}  // namespace

TEST_SUITE("a-type-encoder effect benchmark") {

// Not skipped: the effect in this target must carry the identity of the build it measures, as the
// compiler derives it (a-type-encoder-build-identity.h), or its rows would be another build's.
TEST_CASE("the measurement build is the build it measures") {
    const char* identity = acfx::a_type_encoder::thisBuild();
    REQUIRE_MESSAGE(identity != nullptr, "this measurement build (" << buildName() << ") has no build identity");
    CHECK(std::string(identity) == buildName());
    // And the effect, at its defaults, reads this build's row for its path.
    ATypeEncoderEffect effect;
    effect.prepare(acfx::ProcessContext{48000.0, 512, 1});
    CHECK(effect.status().ceilingDbv == acfx::a_type_encoder::realtimeCeilingDbv(identity, 48000.0, effect.status().vectorPath, 1, false));
}

TEST_CASE("write the effect's ceilings" * doctest::skip()) {
    REQUIRE(acfx::a_type_encoder::thisBuild() != nullptr);
    REQUIRE(std::string(acfx::a_type_encoder::thisBuild()) == buildName());
    const bool vector = measuredVectorPath();
    std::time_t now = std::time(nullptr);
    char date[16];
    std::strftime(date, sizeof date, "%Y-%m-%d", std::localtime(&now));
    std::vector<std::string> rows;
    const std::vector<double> rates = ratesToMeasure();
    std::vector<std::string> rateKeys;
    const std::string mine = std::string("    {\"") + buildName() + "\", ";
    std::ifstream in(ceilingsHeader());
    REQUIRE(in);
    std::stringstream whole;
    whole << in.rdbuf();
    const std::string text = whole.str();
    // This build's existing row for a key, or "" (rows already rewritten in this run first).
    auto existingRow = [&](const std::string& key) {
        for (auto r = rows.rbegin(); r != rows.rend(); ++r)
            if (r->find(key) != std::string::npos) return *r;
        std::istringstream lines(text);
        for (std::string line; std::getline(lines, line);)
            if (line.rfind(mine, 0) == 0 && line.find(key) != std::string::npos) return line;
        return std::string();
    };
    for (double rate : rates) {
        for (const Layout layout : layoutsToMeasure()) {
            const double load = loadBeforeMeasuring();
            std::printf("  load %.2f before %s %.1f kHz\n", load, layoutName(layout), rate / 1000.0);
            const Clock::time_point t0 = Clock::now();
            const Ceiling c = measureConfirmedCeiling(rate, layout, logVote);
            std::printf("  (%.0f s)\n", nsSince(t0) * 1e-9);
            std::printf("%s %s %s %.1f kHz: %s\n", buildName(), vector ? "vector" : "scalar", layoutName(layout), rate / 1000.0, ceilingText(c).c_str());
            std::fflush(stdout);
            char key[64];
            std::snprintf(key, sizeof key, ", %.1f, %s, %d, %s, ", rate, vector ? "true" : "false", layout.channels, layout.linked ? "true" : "false");
            char loadText[16];
            std::snprintf(loadText, sizeof loadText, "%.2f", load);
            double value = c.levelDbv;
            std::string comment = cpuName() + ", load " + loadText + ", " + date;
            if (layout.linked) {
                auto [same, differing] = linkedMeasurements(existingRow(key));
                LinkedMeasurement& measured = layout.secondChannelDb == 0.0 ? same : differing;
                measured = {true, c.levelDbv, loadText, date};
                value = same.present && differing.present ? std::min(same.dbv, differing.dbv) : c.levelDbv;
                comment.clear();
                if (same.present) comment += measurementText("same-signal", same);
                if (differing.present) comment += (comment.empty() ? "" : ", ") + measurementText("differing-level", differing);
                comment += "; " + cpuName();
                std::printf("  linked row: %s, pinned %s\n", comment.c_str(), ceilingWord(value).c_str());
            }
            char row[384];
            std::snprintf(row, sizeof row, "    {\"%s\", %.1f, %s, %d, %s, %s},  // %s", buildName(), rate, vector ? "true" : "false",
                          layout.channels, layout.linked ? "true" : "false", dbvText(value).c_str(), comment.c_str());
            for (auto r = rows.begin(); r != rows.end();) r = r->find(key) != std::string::npos ? rows.erase(r) : r + 1;
            rows.emplace_back(row);
            rateKeys.emplace_back(key);
        }
    }
    // Rewrite the table: the measured rows replaced, the others kept, in text order.
    const std::string open = "// BEGIN PINNED CEILINGS\n", close = "// END PINNED CEILINGS\n";
    const std::size_t a = text.find(open), b = text.find(close);
    REQUIRE(a != std::string::npos);
    REQUIRE(b != std::string::npos);
    std::vector<std::string> kept;
    std::istringstream body(text.substr(a + open.size(), b - a - open.size()));
    for (std::string line; std::getline(body, line);) {
        if (line.rfind("    {\"", 0) != 0) continue;
        bool replaced = false;
        for (const std::string& k : rateKeys) replaced = replaced || line.find(k) != std::string::npos;
        if (line.rfind(mine, 0) == 0 && replaced) continue;
        kept.push_back(line);
    }
    for (const std::string& r : rows) kept.push_back(r);
    std::sort(kept.begin(), kept.end());
    std::string table;
    for (const std::string& r : kept) table += r + "\n";
    std::string out = text.substr(0, a + open.size()) + table + text.substr(b);
    const std::string countKey = "std::array<RealtimeCeiling, ";
    const std::size_t ck = out.find(countKey);
    REQUIRE(ck != std::string::npos);
    const std::size_t ce = out.find('>', ck);
    out = out.substr(0, ck + countKey.size()) + std::to_string(kept.size()) + out.substr(ce);
    std::ofstream(ceilingsHeader()) << out;
    std::printf("wrote %zu rows to %s\n", kept.size(), ceilingsHeader());
}

TEST_CASE("the effect's ceilings hold" * doctest::skip()) {
    const bool vector = measuredVectorPath();
    for (double rate : ratesToMeasure()) {
        for (const Layout layout : layoutsToMeasure()) {
            CAPTURE(rate);
            CAPTURE(layoutName(layout));
            const double pinned = acfx::a_type_encoder::realtimeCeilingDbv(buildName(), rate, vector, layout.channels, layout.linked);
            REQUIRE_MESSAGE(!std::isnan(pinned), "no pinned ceiling for " << buildName() << " at " << rate << " Hz, " << layoutName(layout));
            if (std::isinf(pinned)) continue;
            (void)loadBeforeMeasuring();
            const Ceiling c = measureConfirmedCeiling(rate, layout, logVote);
            std::printf("%.1f kHz, %s: ceiling %s (pinned %+.0f dBV)\n", rate / 1000.0, layoutName(layout), ceilingText(c).c_str(), pinned);
            CHECK(c.levelDbv >= pinned - 1.0);
        }
    }
}

TEST_CASE("the effect's cost against the bare engine, and a stereo instance's worst block" * doctest::skip()) {
    (void)measuredVectorPath();
    constexpr double kRate = 48000.0;
    const std::vector<double> pin10 = costInput(kRate);
    std::printf("build %s, path %s, %s, load %.2f\n", buildName(), pathName(), cpuName().c_str(), loadAverage());
    const InputCost engine = timeEncoder(kRate, pin10);
    REQUIRE(engine.ok);
    const double engineMean = engine.totalNs / static_cast<double>(pin10.size());
    std::printf("bare engine (blocks of 32): mean %.1f ns per sample, worst block %.0f ns\n", engineMean, engine.worstBlockNs);
    for (std::size_t block : {std::size_t{32}, std::size_t{512}}) {
        const EffectCost e = timeEffect(pin10, kRate, 1, block);
        std::printf("effect mono (blocks of %zu): mean %.1f ns per sample, overhead %+.2f%% of the engine's mean (target under 5%%)\n",
                    block, e.meanNsPerSample, 100.0 * (e.meanNsPerSample / engineMean - 1.0));
    }
    const EffectCost mono = timeEffect(pin10, kRate, 1, 32), stereo = timeEffect(pin10, kRate, 2, 32);
    std::printf("worst 32-sample block: mono %.0f ns, stereo %.0f ns (%.2fx), budget %.0f ns\n", mono.worstBlockNs, stereo.worstBlockNs,
                stereo.worstBlockNs / mono.worstBlockNs, 32e9 / kRate);
    std::fflush(stdout);
}

}  // TEST_SUITE
