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
//     level plus 5.5 dB), and above +15 dBV to the input range's edge;
//   - up to +15 dBV: the loudest case, the largest per-input mean among the +9.5 dBV 15 kHz tone
//     burst and the loud bursts at +9.5 and +15 dBV (loudStress, octave points, 100 ms on, 50 ms
//     off), stock; the worst 32-sample block, the largest block median over the tone bursts and
//     those (and the raw maximum beside it);
//   - above +15 dBV: the loud bursts at +20 dBV and sines at +30, +40, +50 and +60 dBV at the octave
//     points (100 ms on, 50 ms off; inside the range at every rate, design §5a): the loudest
//     per-input mean and the worst block median (and the raw maximum), reported against 100%;
//   - the guaranteed worst single sample: 4 bands × the cap (100) × the worst per-iteration cost,
//     plus the rest of the encoder:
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
//     - the rest of the encoder: the worst block median on silence (stock, 100 ms) ÷ 32 — the
//       filters, the summing networks and four one-iteration solves (conservative);
//   - the iteration totals over the timed inputs (mean and max per band-sample) for the record.
// Gate (decisions 1, 4 and 6, amended by the operator 2026-12-16): for material up to +15 dBV, at
//   44.1 and 48 kHz the mean and the loudest case each ≤ 50% and the worst block ≤ 50% of its
//   budget; at 96 and 192 kHz each < 100% and the worst block ≤ 100%. Above +15 dBV, at every
//   rate, every block ≤ 100% of its budget (real time). The guaranteed worst sample is reported,
//   not gated.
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

InputCost timeEncoder(double rate, const std::vector<double>& pin10) {
    const std::size_t blocks = (pin10.size() + kBlock - 1) / kBlock;
    std::vector<std::array<double, kRepeats>> ns(blocks);
    std::vector<double> tp33(pin10.size()), pin8(pin10.size()), pin4(pin10.size());
    InputCost out;
    out.samples = pin10.size();
    for (int r = 0; r < kRepeats; ++r) {
        lab::RealtimeEncoder enc;
        enc.prepare(rate, cmp::kStock, sharedLimiterTables(), sharedStringTables());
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
    for (const auto& b : ns) {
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

}  // namespace

TEST_SUITE("a-type-encoder real-time benchmark") {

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
        // bursts at +9.5 and +15 dBV. Above +15 dBV to the input range's edge: the loud bursts at
        // +20 dBV and sines at +30 to +60 dBV (inside the range at every rate, design §5a).
        std::vector<cmp::Group> loud, above;
        for (const cmp::Group& g : cmp::toneBursts(rate)) {
            const cmp::Segment s = cmp::loudest(g.segments);
            if (s.frequencyHz == 15000.0 && s.levelDbv == 9.5) loud.push_back(g);
        }
        for (const cmp::Group& g : cmp::loudStress(rate)) {
            (cmp::loudest(g.segments).levelDbv <= kCardTopPlusDbv ? loud : above).push_back(g);
        }
        for (double f : cmp::octavePoints(rate)) {
            for (double level : {30.0, 40.0, 50.0, 60.0}) {
                above.push_back(cmp::Group{cmp::groupName("above", rate, f, cmp::levelName(level)), rate,
                                           {{0.1, level, f}, {0.05, std::nan(""), f}}, {cmp::kStock}});
            }
        }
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
        double aboveNs = 0.0, aboveBlock = 0.0, aboveRaw = 0.0;
        std::string aboveName, aboveBlockName;
        bool aboveOk = true;
        for (const cmp::Group& g : above) {
            const InputCost c = timeEncoder(rate, cmp::render(g.segments, rate));
            aboveOk = aboveOk && c.ok;
            const double perSample = c.totalNs / static_cast<double>(c.samples);
            if (perSample > aboveNs) {
                aboveNs = perSample;
                aboveName = g.name;
            }
            if (c.worstBlockNs > aboveBlock) {
                aboveBlock = c.worstBlockNs;
                aboveBlockName = g.name;
            }
            aboveRaw = std::max(aboveRaw, c.rawMaxBlockNs);
        }
        // The guaranteed worst sample.
        double worstIteration = 0.0;
        int samplesUsed = 0;
        std::vector<cmp::Group> sampled = loud;
        for (const cmp::Group& g : above) sampled.push_back(g);
        for (const cmp::Group& g : sampled) {
            const cmp::Segment s = cmp::loudest(g.segments);
            if (!(s.levelDbv == 9.5 || s.levelDbv == 20.0)) continue;
            const std::vector<double> pin10 = cmp::render(g.segments, rate);
            for (int band = 1; band <= 4; ++band) worstIteration = std::max(worstIteration, worstIterationNs(band, rate, pin10, samplesUsed));
        }
        const InputCost silence = timeEncoder(rate, std::vector<double>(static_cast<std::size_t>(std::lround(0.1 * rate)), 0.0));
        const double restNs = silence.worstBlockNs / static_cast<double>(kBlock);
        const double guaranteedInTable = 4.0 * 100.0 * worstIteration + restNs;
        const double guaranteed = 4.0 * 100.0 * (worstIteration + exactSum) + restNs;
        const double meanShare = toneNs / static_cast<double>(toneSamples) / periodNs;
        const double loudShare = loudestNs / periodNs;
        const double blockShare = worstBlock / (kBlock * periodNs);
        std::printf("\n== %.1f kHz (period %.0f ns, block budget %.0f ns) ==\n", rate / 1000.0, periodNs, kBlock * periodNs);
        std::printf("mean over the tone bursts: %.0f ns/sample = %.1f%% of a core\n", toneNs / static_cast<double>(toneSamples),
                    100.0 * meanShare);
        std::printf("up to +15 dBV: loudest case (%s): %.0f ns/sample = %.1f%%\n", loudestName.c_str(), loudestNs, 100.0 * loudShare);
        std::printf("up to +15 dBV: worst 32-sample block: median of 5 %.0f ns = %.1f%% of its budget; raw maximum %.0f ns = %.1f%%\n",
                    worstBlock, 100.0 * blockShare, rawBlock, 100.0 * rawBlock / (kBlock * periodNs));
        const double aboveShare = aboveNs / periodNs, aboveBlockShare = aboveBlock / (kBlock * periodNs);
        std::printf("above +15 dBV to the edge: loudest (%s) %.0f ns/sample = %.1f%%; worst block (%s) median of 5 %.0f ns = "
                    "%.1f%% of its budget; raw maximum %.1f%%; every run ok: %s\n",
                    aboveName.c_str(), aboveNs, 100.0 * aboveShare, aboveBlockName.c_str(), aboveBlock, 100.0 * aboveBlockShare,
                    100.0 * aboveRaw / (kBlock * periodNs), aboveOk ? "yes" : "no");
        std::printf("worst iteration in the tables %.0f ns (%d samples of >= 10 iterations); with three exact strings %.0f ns; "
                    "rest of the encoder %.0f ns/sample\n",
                    worstIteration, samplesUsed, worstIteration + exactSum, restNs);
        std::printf("guaranteed worst sample: in the tables %.1f us = %.0f%% of a period; with the out-of-range path %.1f us = "
                    "%.0f%%\n",
                    guaranteedInTable / 1000.0, 100.0 * guaranteedInTable / periodNs, guaranteed / 1000.0, 100.0 * guaranteed / periodNs);
        std::printf("iterations over the timed inputs: mean %.3f per band-sample, max %d; every run ok: %s\n",
                    bandSamples > 0 ? static_cast<double>(iterations) / static_cast<double>(bandSamples) : 0.0, maxIterations,
                    allOk ? "yes" : "no");
        CHECK(allOk);
        CHECK(aboveOk);
        // Above +15 dBV: real time, every block within its budget (operator, 2026-12-16).
        CHECK(aboveBlockShare <= 1.0);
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
