// a-type-encoder-realtime-benchmark-test.cpp: the real-time engine's cost and its gate (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 7; design
// docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md decisions 1, 4, 6).
//
// Models: measurements on one thread (run it on an otherwise idle machine), the whole four-band
//   stock encoder (RealtimeEncoder) at 44.1, 48, 96 and 192 kHz, each as a share of one core
//   (cost ÷ sample period; a block's against 32 sample periods):
//   - every input runs 5 times, each from a fresh encoder through process() in blocks of 32, each
//     block timed (steady_clock); a block's cost is the median of its 5 repeats (OS jitter
//     suppressed), and the raw maximum is kept beside it;
//   - the mean: the comparison set's tone bursts (a-type-encoder-comparison-set.h toneBursts:
//     every frequency and level, 50 ms on and 25 ms off), stock: Σ block medians ÷ Σ samples;
//   - two material classes (operator, 2026-12-16): up to +15 dBV (the card's top characterised
//     level plus 5.5 dB), and above it, measured by the ceiling below;
//   - up to +15 dBV: the loudest case, the largest per-input mean among the +9.5 dBV 15 kHz tone
//     burst and the loud bursts at +9.5 and +15 dBV (loudStress, octave points, 100 ms on, 50 ms
//     off), stock; the worst 32-sample block, the largest block median over the tone bursts and
//     those (and the raw maximum beside it);
//   - the real-time ceiling (operator, 2026-12-16, replacing the above-+15 dBV rule): the highest
//     input level, in 1 dB steps, at which every 32-sample block stays ≤ 100% of its budget (median
//     of 5), over sines at the octave points and the edge frequencies (edgeCases' frequencies),
//     each an onset from silence (50 ms of silence, then 100 ms of the sine), stock. Every level
//     from −40 to +70 dBV is scanned (review, 2026-12-16); the ceiling is the highest level from
//     which every lower level passes, and levels above it that pass again are reported. When −40
//     dBV itself fails the ceiling is at or below the floor and is not pinned. A level passes when every input's raw worst block is within budget, or, for an input whose raw
//     worst is not, its 5-repeat median worst block is;
//   - the engine path from ACFX_REALTIME_ENGINE_PATH: scalar (the default), vector or automatic
//     (the AVX2 dispatch); the build from the target (ACFX_REALTIME_BUILD);
//   - the guaranteed worst single sample: 4 bands × (the cap (100) × the worst per-iteration cost +
//     the rescue to its own cap (200) × its worst per-iteration cost + its start's three exact string
//     recoveries; design §4b), plus the rest of the encoder:
//     - the worst in-table iteration: each band's compressor alone on its input (the lab's own
//       filters), on the bursts at +20 dBV and the +9.5 dBV 15 kHz burst (a subsample of the loud
//       material: +15 dBV and +30 to +60 dBV omitted), 5 repeats of each step() timed, the median per sample ÷ its
//       iterations, the largest over samples of at least 10 iterations (a step's own overhead,
//       the law at the root, the commit and the make-up, is in it: conservative). It is the
//       engine's whole iteration: the drive law, corner snapping, the trust region, the 6×6 solve,
//       the junction limits and the three table reads;
//     - the out-of-range string path (review, 2026-12-16): each string's exact law
//       (exactStringLaw: a seriesCurrent solve of up to 500 iterations and, for the attack string,
//       the junction-voltage recovery of up to 100) timed at 400 voltages per sign from the
//       fine table's edge (40 V) to 1e4 V (beyond the coarse grids' 700 V it is the path taken), log-spaced, the median of 5 each, the worst per string; the
//       worst iteration then adds all three strings' worst (three strings out of range in one
//       iteration), stated beside the in-table cost;
//     - the worst rescue iteration: each band alone on the same inputs with the reduced solve capped
//       at 1 (so every sample needing more is rescued), 5 repeats, the median per sample ÷ its rescue
//       iterations, the largest over samples of at least 3; the start's recovery is bounded by the
//       three exact string laws' worst (above);
//     - the rest of the encoder: the worst block median on silence (stock, 100 ms) ÷ 32 — the
//       filters, the summing networks and four one-iteration solves (conservative);
//   - the iteration totals over the timed inputs (mean and max per band-sample) for the record.
// Gate (decisions 1, 4 and 6, amended by the operator 2026-12-16): for material up to +15 dBV, at
//   44.1 and 48 kHz the mean and the loudest case each ≤ 50% and the worst block ≤ 50% of its
//   budget; at 96 and 192 kHz each < 100% and the worst block ≤ 100%. The ceiling is reported,
//   and pinned by its own test ("the real-time ceiling holds", skipped by default): the measured
//   ceiling is not lower than the recorded figure for the build, path and rate minus 1 dB (a
//   figure at or below the floor is not pinned); the test refuses to judge when the one-minute
//   load is above 1.5 or unreadable. The
//   guaranteed worst sample is reported, not gated (its per-iteration cost is the scalar path's).
// Skipped by default: -tc="*real-time engine's cost*" --no-skip. It is built into the shipping-flag
//   measurement targets (tests/a-type-encoder-tests.cmake): acfx_a_type_encoder_realtime_x86_64
//   (-O3, baseline) and acfx_a_type_encoder_realtime_x86_64_v3 (-O3 -march=x86-64-v3, FMA).
// Omits: the lab's cost (a-type-encoder-cost-benchmark-test.cpp); SIMD (decision 4's estimate is
//   the design's).
// Reference: core/labs/a-type-encoder/realtime-encoder.h, string-tables.h.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/encoder.h"
#include "labs/a-type-encoder/realtime-encoder.h"
#include "support/a-type-encoder-comparison-set.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// The card's top characterised level plus 5.5 dB: the material class boundary (operator, 2026-12-16).
constexpr double kCardTopPlusDbv = 15.0;

namespace lab = acfx::labs::a_type_encoder;
namespace gen = acfx::labs::a_type_encoder::generated;
namespace cmp = acfx::test_support::a_type_encoder_comparison;
using Clock = std::chrono::steady_clock;

constexpr int kRepeats = 5;
constexpr std::size_t kBlock = 32;

// The engine path under measurement (ACFX_REALTIME_ENGINE_PATH; scalar when unset).
lab::RealtimeEnginePath enginePath() {
    const char* v = std::getenv("ACFX_REALTIME_ENGINE_PATH");
    const std::string s = v == nullptr ? "scalar" : v;
    if (s == "scalar") return lab::RealtimeEnginePath::scalar;
    if (s == "vector") return lab::RealtimeEnginePath::vector;
    if (s == "automatic") return lab::RealtimeEnginePath::automatic;
    throw std::invalid_argument("ACFX_REALTIME_ENGINE_PATH must be scalar, vector or automatic, not " + s);
}

const char* buildName() {
#ifdef ACFX_REALTIME_BUILD
    return ACFX_REALTIME_BUILD;
#else
    return "lab";
#endif
}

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

double nsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::nano>(Clock::now() - start).count();
}

double median(std::array<double, kRepeats> v) {
    std::sort(v.begin(), v.end());
    return v[kRepeats / 2];
}

// One input's timing: Σ block medians, the worst block median, the raw maximum, the iterations.
struct InputCost {
    double totalNs = 0.0, worstBlockNs = 0.0, rawMaxBlockNs = 0.0;
    std::size_t samples = 0;
    std::int64_t iterations = 0, bandSamples = 0;
    int maxIterations = 0;
    bool ok = true;
};

InputCost timeEncoder(double rate, const std::vector<double>& pin10, int repeats = kRepeats) {
    const std::size_t blocks = (pin10.size() + kBlock - 1) / kBlock;
    std::vector<std::array<double, kRepeats>> ns(blocks);
    std::vector<double> tp33(pin10.size()), pin8(pin10.size()), pin4(pin10.size());
    InputCost out;
    out.samples = pin10.size();
    for (int r = 0; r < repeats; ++r) {
        lab::RealtimeEncoder enc;
        enc.prepare(rate, cmp::kStock, sharedLimiterTables(), sharedStringTables(), lab::RealtimeNewtonOptions{}, enginePath());
        for (std::size_t b = 0; b < blocks; ++b) {
            const std::size_t at = b * kBlock, len = std::min(kBlock, pin10.size() - at);
            const Clock::time_point start = Clock::now();
            const bool processed = enc.process(acfx::span<const double>(pin10.data() + at, len), acfx::span<double>(tp33.data() + at, len),
                        acfx::span<double>(pin8.data() + at, len), acfx::span<double>(pin4.data() + at, len));
            ns[b][static_cast<std::size_t>(r)] = nsSince(start);
            out.ok = out.ok && processed;
        }
        out.ok = out.ok && enc.status().ok();
        if (r == 0) {
            for (int band = 1; band <= 4; ++band) {
                const lab::RealtimeLoopStats& s = enc.compressor(band).stats();
                out.iterations += s.totalIterations;
                out.bandSamples += s.samples;
                out.maxIterations = std::max(out.maxIterations, s.maxIterations);
            }
        }
    }
    for (auto& b : ns) {
        for (int r = repeats; r < kRepeats; ++r) b[static_cast<std::size_t>(r)] = b[0];  // fewer repeats: the first's
        const double m = median(b);
        out.totalNs += m;
        out.worstBlockNs = std::max(out.worstBlockNs, m);
        out.rawMaxBlockNs = std::max(out.rawMaxBlockNs, *std::max_element(b.begin(), b.end()));
    }
    return out;
}

// The worst per-iteration cost of one band's compressor on an input (samples of ≥ 10 iterations).
double worstIterationNs(int band, double rate, const std::vector<double>& pin10, int& samplesUsed) {
    const std::vector<double> x = [&] {
        const gen::RateFilterTables& r = cmp::filtersAt(rate);
        lab::GeneratedFilter lowPass, bandFilter;
        lowPass.prepare(r.inputLowPass);
        bandFilter.prepare(r.bandFilter[band - 1]);
        std::vector<double> v(pin10.size());
        for (std::size_t n = 0; n < pin10.size(); ++n) v[n] = bandFilter.step(lowPass.step(pin10[n]));
        return v;
    }();
    std::vector<std::array<double, kRepeats>> ns(x.size());
    std::vector<int> its(x.size());
    for (int r = 0; r < kRepeats; ++r) {
        lab::RealtimeBandCompressor<> comp;
        comp.prepare(band, rate, sharedLimiterTables(), sharedStringTables());
        for (std::size_t n = 0; n < x.size(); ++n) {
            const std::int64_t before = comp.stats().totalIterations;
            const Clock::time_point start = Clock::now();
            comp.step(x[n]);
            ns[n][static_cast<std::size_t>(r)] = nsSince(start);
            its[n] = static_cast<int>(comp.stats().totalIterations - before);
        }
        REQUIRE(comp.status().ok());
    }
    double worst = 0.0;
    for (std::size_t n = 0; n < x.size(); ++n) {
        if (its[n] < 10) continue;
        ++samplesUsed;
        worst = std::max(worst, median(ns[n]) / its[n]);
    }
    return worst;
}

// The worst cost of one rescue iteration (header): the reduced solve capped at 1, so every sample that
// needs more is rescued; the median of kRepeats per sample ÷ its rescue iterations, the largest over
// samples of at least 3 (the capped reduced iteration and the start's recovery are in it: conservative).
double worstRescueIterationNs(int band, double rate, const std::vector<double>& pin10, int& samplesUsed) {
    const gen::RateFilterTables& r = cmp::filtersAt(rate);
    lab::GeneratedFilter lowPass, bandFilter;
    lowPass.prepare(r.inputLowPass);
    bandFilter.prepare(r.bandFilter[band - 1]);
    std::vector<double> x(pin10.size());
    for (std::size_t n = 0; n < pin10.size(); ++n) x[n] = bandFilter.step(lowPass.step(pin10[n]));
    lab::RealtimeNewtonOptions capped;
    capped.maxIterations = 1;
    std::vector<std::array<double, kRepeats>> ns(x.size());
    std::vector<int> its(x.size());
    for (int rep = 0; rep < kRepeats; ++rep) {
        lab::RealtimeBandCompressor<> comp;
        comp.prepare(band, rate, sharedLimiterTables(), sharedStringTables(), capped);
        for (std::size_t n = 0; n < x.size(); ++n) {
            const std::int64_t before = comp.stats().rescueIterations;
            const Clock::time_point start = Clock::now();
            comp.step(x[n]);
            ns[n][static_cast<std::size_t>(rep)] = nsSince(start);
            its[n] = static_cast<int>(comp.stats().rescueIterations - before);
        }
        REQUIRE(comp.status().ok());
    }
    double worst = 0.0;
    for (std::size_t n = 0; n < x.size(); ++n) {
        if (its[n] < 3) continue;
        ++samplesUsed;
        worst = std::max(worst, median(ns[n]) / its[n]);
    }
    return worst;
}

// The worst exact-law cost of a string beyond its table (header).
double worstExactLawNs(const lab::JunctionString& s, double& atVolts) {
    double worst = 0.0;
    volatile double sink = 0.0;
    for (double sign : {1.0, -1.0}) {
        for (int k = 0; k < 400; ++k) {
            const double v = sign * lab::kStringRangeVolts * std::pow(1e4 / lab::kStringRangeVolts, k / 399.0);
            std::array<double, kRepeats> t{};
            for (int r = 0; r < kRepeats; ++r) {
                const Clock::time_point start = Clock::now();
                const lab::StringLawSample law = lab::exactStringLaw(s, v);
                t[static_cast<std::size_t>(r)] = nsSince(start);
                sink = sink + law.current;
            }
            const double m = median(t);
            if (m > worst) {
                worst = m;
                atVolts = v;
            }
        }
    }
    (void)sink;
    return worst;
}

const char* pathName() {
    switch (enginePath()) {
        case lab::RealtimeEnginePath::scalar: return "scalar";
        case lab::RealtimeEnginePath::vector: return "vector";
        case lab::RealtimeEnginePath::automatic: return lab::vectorPathAvailable() ? "automatic (vector)" : "automatic (scalar)";
    }
    return "?";
}

struct Ceiling {
    double levelDbv = 0.0;
    std::string failingInput;   // the first input over budget at the level above the ceiling
    double failingShare = 0.0;  // its worst block median's share of the budget
    int passingAbove = 0;       // levels above the first failing one that pass again
    double highestPassingAbove = 0.0;
};

// Whether every block of every onset input at this level stays within budget (header); the first
// failing input and its share otherwise.
bool levelPasses(double rate, double levelDbv, std::string& failing, double& share) {
    const double budget = kBlock * 1e9 / rate;
    std::set<double> freqs;
    for (double f : cmp::octavePoints(rate)) freqs.insert(f);
    for (const cmp::Group& g : cmp::edgeCases(rate, sharedLimiterTables())) freqs.insert(cmp::loudest(g.segments).frequencyHz);
    for (double f : freqs) {
        const std::vector<double> pin10 = cmp::render({{0.05, std::nan(""), f}, {0.1, levelDbv, f}}, rate);
        if (timeEncoder(rate, pin10, 1).rawMaxBlockNs <= budget) continue;
        const InputCost c = timeEncoder(rate, pin10);
        if (c.worstBlockNs <= budget) continue;
        failing = cmp::groupName("onset", rate, f, cmp::levelName(levelDbv));
        share = c.worstBlockNs / budget;
        return false;
    }
    return true;
}

// The search's floor and top (dBV), and the highest load the pin test judges at.
constexpr double kCeilingFloorDbv = -40.0, kCeilingTopDbv = 70.0, kMaxJudgingLoad = 1.5;

// The ceiling (header): every level from the floor to the top scanned in 1 dB steps; the ceiling is
// the highest level from which every lower level passes (−inf when the floor itself fails: at or
// below the floor, not pinned); the failing input is the first level's over it ("none" if every
// level passes). Levels above the ceiling that pass again are counted and the highest reported.
Ceiling measureCeiling(double rate) {
    Ceiling c{-std::numeric_limits<double>::infinity(), "none", 0.0};
    bool unbroken = true;
    for (double level = kCeilingFloorDbv; level <= kCeilingTopDbv; level += 1.0) {
        std::string failing;
        double share = 0.0;
        const bool passes = levelPasses(rate, level, failing, share);
        if (passes && unbroken) c.levelDbv = level;
        if (passes && !unbroken) {
            ++c.passingAbove;
            c.highestPassingAbove = level;
        }
        if (!passes && unbroken) {
            unbroken = false;
            c.failingInput = failing;
            c.failingShare = share;
        }
    }
    return c;
}

// The one-minute load average (Linux /proc/loadavg; NaN where it cannot be read).
double loadAverage() {
    std::FILE* f = std::fopen("/proc/loadavg", "r");
    if (f == nullptr) return std::numeric_limits<double>::quiet_NaN();
    double load = std::numeric_limits<double>::quiet_NaN();
    if (std::fscanf(f, "%lf", &load) != 1) load = std::numeric_limits<double>::quiet_NaN();
    std::fclose(f);
    return load;
}

std::string ceilingText(const Ceiling& c) {
    char t[160];
    if (std::isinf(c.levelDbv)) {
        std::snprintf(t, sizeof t, "at or below the floor (%+.0f dBV fails), not pinned", kCeilingFloorDbv);
    } else {
        std::snprintf(t, sizeof t, "%+.0f dBV", c.levelDbv);
    }
    std::string out = t;
    if (c.passingAbove > 0) {
        std::snprintf(t, sizeof t, "; %d level(s) above it pass again, the highest %+.0f dBV", c.passingAbove, c.highestPassingAbove);
        out += t;
    }
    return out;
}

// The recorded ceilings (dBV) per build, path and rate (44.1, 48, 96, 192 kHz): the re-gate's
// measurements (plan Task 7, 2026-12-16; AMD Ryzen 3 3100; re-measured after the review with the
// whole-range scan, load 1.1-1.6).
// −inf: at or below the search's floor (−40 dBV fails there), not pinned.
struct RecordedCeiling {
    const char* build;
    const char* path;
    std::array<double, 4> dbv;
};
constexpr double kBelowFloor = -std::numeric_limits<double>::infinity();
constexpr std::array<RecordedCeiling, 3> kRecordedCeilings{{
    {"x86_64", "scalar", {36.0, 32.0, -38.0, kBelowFloor}},
    {"x86_64_v3", "scalar", {37.0, 33.0, -36.0, kBelowFloor}},
    {"x86_64", "automatic (vector)", {41.0, 38.0, 37.0, -27.0}},
}};

}  // namespace

TEST_SUITE("a-type-encoder real-time benchmark") {

TEST_CASE("the real-time ceiling holds" * doctest::skip()) {
    const RecordedCeiling* recorded = nullptr;
    for (const RecordedCeiling& r : kRecordedCeilings)
        if (std::string(r.build) == buildName() && std::string(r.path) == pathName()) recorded = &r;
    REQUIRE_MESSAGE(recorded != nullptr, "no recorded ceiling for build " << buildName() << ", path " << pathName());
    const double load = loadAverage();
    REQUIRE_MESSAGE(load <= kMaxJudgingLoad, "the one-minute load is " << load << " (above " << kMaxJudgingLoad
                                                                     << ", or unreadable): the ceiling is not judged on a busy machine");
    for (std::size_t i = 0; i < cmp::kComparisonRatesHz.size(); ++i) {
        const double rate = cmp::kComparisonRatesHz[i];
        CAPTURE(rate);
        if (std::isinf(recorded->dbv[i])) {
            std::printf("%.1f kHz: recorded at or below the floor: not pinned\n", rate / 1000.0);
            continue;
        }
        const Ceiling c = measureCeiling(rate);
        std::printf("%.1f kHz: ceiling %s (recorded %+.0f dBV)\n", rate / 1000.0, ceilingText(c).c_str(), recorded->dbv[i]);
        CHECK(c.levelDbv >= recorded->dbv[i] - 1.0);
    }
}


TEST_CASE("the real-time engine's cost at 44.1, 48, 96 and 192 kHz" * doctest::skip()) {
    const lab::DetectorElements e = lab::detectorElementsForBand(1);
    double atPre = 0.0, atAttack = 0.0, atRelease = 0.0;
    const double exactPre = worstExactLawNs(e.preString, atPre);
    const double exactAttack = worstExactLawNs(e.attackString, atAttack);
    const double exactRelease = worstExactLawNs(e.releaseString, atRelease);
    const double exactSum = exactPre + exactAttack + exactRelease;
    std::printf("exact string law beyond the tables, worst median: pre %.0f ns (at %.4g V), attack %.0f ns (at %.4g V), "
                "release %.0f ns (at %.4g V); all three %.0f ns\n",
                exactPre, atPre, exactAttack, atAttack, exactRelease, atRelease, exactSum);
    std::printf("build %s, engine path %s\n", buildName(), pathName());
    for (double rate : cmp::kComparisonRatesHz) {
        CAPTURE(rate);
        const double periodNs = 1e9 / rate;
        // The mean over the tone bursts, stock.
        double toneNs = 0.0, worstBlock = 0.0, rawBlock = 0.0;
        std::size_t toneSamples = 0;
        std::int64_t iterations = 0, bandSamples = 0;
        int maxIterations = 0;
        bool allOk = true;
        const auto tally = [&](const InputCost& c) {
            worstBlock = std::max(worstBlock, c.worstBlockNs);
            rawBlock = std::max(rawBlock, c.rawMaxBlockNs);
            iterations += c.iterations;
            bandSamples += c.bandSamples;
            maxIterations = std::max(maxIterations, c.maxIterations);
            allOk = allOk && c.ok;
        };
        for (const cmp::Group& g : cmp::toneBursts(rate)) {
            const InputCost c = timeEncoder(rate, cmp::render(g.segments, rate));
            toneNs += c.totalNs;
            toneSamples += c.samples;
            tally(c);
        }
        // Material up to +15 dBV: the loudest case among the +9.5 dBV 15 kHz burst and the loud
        // bursts at +9.5 and +15 dBV.
        std::vector<cmp::Group> loud;
        for (const cmp::Group& g : cmp::toneBursts(rate)) {
            const cmp::Segment s = cmp::loudest(g.segments);
            if (s.frequencyHz == 15000.0 && s.levelDbv == 9.5) loud.push_back(g);
        }
        for (const cmp::Group& g : cmp::loudStress(rate))
            if (cmp::loudest(g.segments).levelDbv <= kCardTopPlusDbv) loud.push_back(g);
        double loudestNs = 0.0;
        std::string loudestName;
        for (const cmp::Group& g : loud) {
            const InputCost c = timeEncoder(rate, cmp::render(g.segments, rate));
            tally(c);
            const double perSample = c.totalNs / static_cast<double>(c.samples);
            if (perSample > loudestNs) {
                loudestNs = perSample;
                loudestName = g.name;
            }
        }
        // The guaranteed worst sample.
        double worstIteration = 0.0, worstRescueIteration = 0.0;
        int samplesUsed = 0, rescueSamplesUsed = 0;
        std::vector<cmp::Group> sampled = loud;
        for (double f : cmp::octavePoints(rate))
            sampled.push_back(cmp::Group{cmp::groupName("burst", rate, f, "+20 dBV"), rate, {{0.1, 20.0, f}, {0.05, std::nan(""), f}}, {cmp::kStock}});
        for (const cmp::Group& g : sampled) {
            const cmp::Segment s = cmp::loudest(g.segments);
            if (!(s.levelDbv == 9.5 || s.levelDbv == 20.0)) continue;
            const std::vector<double> pin10 = cmp::render(g.segments, rate);
            for (int band = 1; band <= 4; ++band) {
                worstIteration = std::max(worstIteration, worstIterationNs(band, rate, pin10, samplesUsed));
                worstRescueIteration = std::max(worstRescueIteration, worstRescueIterationNs(band, rate, pin10, rescueSamplesUsed));
            }
        }
        const InputCost silence = timeEncoder(rate, std::vector<double>(static_cast<std::size_t>(std::lround(0.1 * rate)), 0.0));
        const double restNs = silence.worstBlockNs / static_cast<double>(kBlock);
        // Per band: the reduced solve to its cap, then the rescue to its own (design §4b), its start's
        // three exact string recoveries bounded by the exact laws' worst.
        const double rescueNs = lab::kRealtimeRescueIterations * worstRescueIteration + exactSum;
        const double guaranteedInTable = 4.0 * (100.0 * worstIteration + rescueNs) + restNs;
        const double guaranteed = 4.0 * (100.0 * (worstIteration + exactSum) + rescueNs) + restNs;
        const double meanShare = toneNs / static_cast<double>(toneSamples) / periodNs;
        const double loudShare = loudestNs / periodNs;
        const double blockShare = worstBlock / (kBlock * periodNs);
        std::printf("\n== %.1f kHz (period %.0f ns, block budget %.0f ns) ==\n", rate / 1000.0, periodNs, kBlock * periodNs);
        std::printf("mean over the tone bursts: %.0f ns/sample = %.1f%% of a core\n", toneNs / static_cast<double>(toneSamples),
                    100.0 * meanShare);
        std::printf("up to +15 dBV: loudest case (%s): %.0f ns/sample = %.1f%%\n", loudestName.c_str(), loudestNs, 100.0 * loudShare);
        std::printf("up to +15 dBV: worst 32-sample block: median of 5 %.0f ns = %.1f%% of its budget; raw maximum %.0f ns = %.1f%%\n",
                    worstBlock, 100.0 * blockShare, rawBlock, 100.0 * rawBlock / (kBlock * periodNs));
        const Ceiling ceiling = measureCeiling(rate);
        std::printf("real-time ceiling (%s, %s path): %s; the first level over it fails on %s at %.1f%% of its budget\n",
                    buildName(), pathName(), ceilingText(ceiling).c_str(), ceiling.failingInput.c_str(), 100.0 * ceiling.failingShare);
        std::printf("worst iteration in the tables %.0f ns (%d samples of >= 10 iterations); with three exact strings %.0f ns; "
                    "rest of the encoder %.0f ns/sample\n",
                    worstIteration, samplesUsed, worstIteration + exactSum, restNs);
        std::printf("worst rescue iteration %.0f ns (%d samples of >= 3 rescue iterations); a rescue to its cap (%d) with its "
                    "start %.1f us per band\n",
                    worstRescueIteration, rescueSamplesUsed, lab::kRealtimeRescueIterations, rescueNs / 1000.0);
        std::printf("guaranteed worst sample: in the tables %.1f us = %.0f%% of a period; with the out-of-range path %.1f us = "
                    "%.0f%%\n",
                    guaranteedInTable / 1000.0, 100.0 * guaranteedInTable / periodNs, guaranteed / 1000.0, 100.0 * guaranteed / periodNs);
        std::printf("iterations over the timed inputs: mean %.3f per band-sample, max %d; every run ok: %s\n",
                    bandSamples > 0 ? static_cast<double>(iterations) / static_cast<double>(bandSamples) : 0.0, maxIterations,
                    allOk ? "yes" : "no");
        CHECK(allOk);
        const bool base = rate < 50000.0;
        if (base) {
            CHECK(meanShare <= 0.5);
            CHECK(loudShare <= 0.5);
            CHECK(blockShare <= 0.5);
        } else {
            CHECK(meanShare < 1.0);
            CHECK(loudShare < 1.0);
            CHECK(blockShare <= 1.0);
        }
    }
}

}  // TEST_SUITE
