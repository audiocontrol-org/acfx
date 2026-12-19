// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-cost-benchmark-test.cpp: the cost gate of the A-type encoder lab (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 9), measured once the detector
// step exists and before the gain stage, compressor and encoder are built.
//
// Models: measurements, printed, of
//   - µs per detector trial and per accept, splitter drive at 48 kHz, each sample's first trial (from
//     the committed solution) and a later one (WARM: from the first trial's solution, the drive
//     moved by 1e-3 relative, the loop's first bracket step) timed apart, bands 1-4 at each band's burst
//     frequency (decision 1: 40 Hz, 1 kHz, 5 kHz, 15 kHz) and at the six burst levels; and band 3 at
//     5 kHz, 320 kHz. With no compressor yet, the drive amplitude of a burst level is bounded on both
//     sides and both are timed: low, amplifierGain·gainCorrection·w_in·x̂ (the output term 0); high,
//     amplifierGain·gainCorrection·(w_in·x̂ + w_out·min(10^(baselineGainDb1k/20)·x̂, 0.8 V)) (the
//     output at the band's uncompressed gain, capped at the limiter table's 0.8 V node range), with
//     x̂ = √2·10^(L/20); the projection takes the dearer of the two;
//   - the detector's prepare() (its rest solve) per band;
//   - parallel throughput: one fixed workload of 48 independent detector instances on 1, 2, 4, 6 and
//     8 std::threads, the speed-up being the 1-thread wall time over each count's;
//   - plan B's band-limited C3/C4 measurement (tools/a-type-encoder-scoring/band-limited-rms.h, the
//     operator's ruling of 2026-12-16): per frequency, the first run's windows (the Cholesky
//     factorisation included, paid once per worker and frequency) and a later run's (one pass and two
//     triangular solves per window), three windows per stop tried.
//   and the projection of plan B's scored run per class from them: the run list from the vendored
//   C1, C3, C4 and C6 fixtures (P10's −80/−90 dBV pairs on C1's grid in its seven configurations;
//   C3 and C4 in stock, studio trick and all off; C6's four sequences per series at 48 kHz, and at
//   64 kHz (1 kHz) and 320 kHz (5 kHz)); band-samples per run from its length (the first stop the
//   settling rule allows: 0.5 s, doubled to 1, 2, 4 s until it holds 40 cycles; a second line with
//   every run at least 1 s; C6 6 s) × bands on (stock 4, studio trick 2 (bands 3, 4), one band 1,
//   all off 0); × trials per band-sample, 3.0 and 5.2 (plausibility-report.txt "Loop solve"), the
//   first at the first trial's cost and the rest at the later trials', plus one accept; + the four detectors' prepare() per run; + the band-limited windows; + 10% for the
//   gain stage, filters and summing networks, which are not built yet; then longest-first over the
//   job count with the best measured speed-up among 4, 6 and 8, the makespan divided by that count's
//   per-thread efficiency, plus every frequency's factorisation once per worker.
// Assumptions, stated: a run's trial cost is its band's at the measured level at or above the run's
//   level (−60 dBV for lower levels), at the band's own burst frequency whatever the run's frequency
//   (out of band the drive is smaller); 64 kHz trials cost as 48 kHz ones; 320 kHz trials, every band,
//   as band 3's; P10 counts its first pair only (a pair that moves down 10 dB adds two runs).
// Omits: the encoder's actual cost (Task 12); plan B's whole-run speed-up measurement (its Task 3);
//   the loop's own trials per sample (measured once the band compressor exists, Task 11).
// The gate is 1500 s (operator, 2026-12-16, after the speed-up investigation; it was 900 s).
// A second case measures the band compressor itself (Task 11), on decision 1's bursts (each band at
//   its burst frequency and the six levels, 30 ms on then 30 ms off, 48 kHz): the loop's
//   evaluations per sample (each one detector trial; the re-evaluation at the root is returned
//   without solving), µs per band-sample with its worst single
//   sample, and the whole four-band encoder's detector-and-loop share of one core at 48 kHz.
// The cases are skipped by default: -tc="a-type-encoder cost*" --no-skip.

#include <doctest/doctest.h>

#include "a-type-encoder-scoring/band-limited-rms.h"
#include "a-type-encoder-scoring/fixtures.h"
#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "labs/a-type-encoder/band-compressor.h"
#include "labs/a-type-encoder/detector-circuit.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;
namespace scoring = acfx::tools::a_type_encoder_scoring;
using Clock = std::chrono::steady_clock;

constexpr double kPi = 3.14159265358979323846;
constexpr std::array<double, 6> kLevelsDbv{-60.0, -45.0, -30.0, -15.0, 0.0, 9.5};
constexpr std::array<double, 4> kBurstHz{40.0, 1000.0, 5000.0, 15000.0};
const std::string kReferenceDir = ACFX_A_TYPE_ENCODER_REFERENCE_DIR;

double seconds(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double>(b - a).count();
}

std::array<double, 2> driveAmplitudes(int band, double levelDbv) {
    const gen::BandParameters& p = gen::kBandParameters[band - 1];
    const double peak = std::sqrt(2.0) * std::pow(10.0, levelDbv / 20.0);
    const double g = p.amplifierGain * p.gainCorrection;
    const double output = std::min(std::pow(10.0, p.baselineGainDb1k / 20.0) * peak, 0.8);
    return {g * p.detectorWeightInput * peak, g * (p.detectorWeightInput * peak + p.detectorWeightOutput * output)};
}

struct TrialCost {
    double firstUs, laterUs, acceptUs;
};

TrialCost timeTrials(int band, double rateHz, double frequencyHz, double amplitude, int samples) {
    lab::DetectorCircuit<lab::DriveNode::splitter> det;
    det.prepare(band, rateHz, eng::kReferenceSolverTolerances);
    double first = 0.0;
    double later = 0.0;
    double accept = 0.0;
    for (int n = 0; n < samples; ++n) {
        const double a = amplitude * std::sin(2.0 * kPi * frequencyHz * n / rateHz);
        const Clock::time_point t0 = Clock::now();
        det.trial(1.001 * a);
        const Clock::time_point t1 = Clock::now();
        det.trial(a);
        const Clock::time_point t2 = Clock::now();
        det.accept();
        const Clock::time_point t3 = Clock::now();
        first += seconds(t0, t1);
        later += seconds(t1, t2);
        accept += seconds(t2, t3);
    }
    REQUIRE(det.status().ok());
    return {1e6 * first / samples, 1e6 * later / samples, 1e6 * accept / samples};
}

// The dearer of the two drive bounds at each level.
std::array<TrialCost, 6> trialCosts(int band, double rateHz, double frequencyHz, int samples) {
    std::array<TrialCost, 6> out{};
    for (std::size_t k = 0; k < kLevelsDbv.size(); ++k) {
        const std::array<double, 2> amp = driveAmplitudes(band, kLevelsDbv[k]);
        const TrialCost lo = timeTrials(band, rateHz, frequencyHz, amp[0], samples);
        const TrialCost hi = timeTrials(band, rateHz, frequencyHz, amp[1], samples);
        std::printf("  band %d, %6.0f Hz at %3.0f kHz, %5.1f dBV: drive %.3g V %.2f/%.2f us + %.2f us; drive %.3g V %.2f/%.2f us + %.2f us\n",
                    band, frequencyHz, rateHz / 1000.0, kLevelsDbv[k], amp[0], lo.firstUs, lo.laterUs, lo.acceptUs, amp[1],
                    hi.firstUs, hi.laterUs, hi.acceptUs);
        out[k] = lo.firstUs + lo.laterUs >= hi.firstUs + hi.laterUs ? lo : hi;
    }
    return out;
}

std::size_t levelIndex(double levelDbv) {
    for (std::size_t k = 0; k < kLevelsDbv.size(); ++k) {
        if (kLevelsDbv[k] >= levelDbv) return k;
    }
    return kLevelsDbv.size() - 1;
}

double firstStopSeconds(double frequencyHz) {
    for (double stop : {0.5, 1.0, 2.0, 4.0}) {
        if (stop * frequencyHz >= 40.0) return stop;
    }
    return 4.0;
}

struct Run {
    std::string cls;
    double frequencyHz, levelDbv, rateHz;
    std::array<bool, 4> bandsOn;
    bool bandLimited;
    double firstLengthS, longLengthS;
    int stopsFirst, stopsLong;
};

std::array<bool, 4> bandsFor(const std::string& variant) {
    if (variant == "stock") return {true, true, true, true};
    if (variant == "studio-trick") return {false, false, true, true};
    if (variant == "direct-path") return {false, false, false, false};
    for (int b = 1; b <= 4; ++b) {
        if (variant == "band-" + std::to_string(b)) {
            std::array<bool, 4> on{};
            on[b - 1] = true;
            return on;
        }
    }
    throw std::runtime_error("cost benchmark: unknown configuration " + variant);
}

std::string configName(const std::string& variant) {
    return variant == "direct-path" ? "all off" : variant == "studio-trick" ? "studio trick" : variant;
}

Run settledRun(const std::string& cls, double f, double level, const std::string& variant, bool bandLimited) {
    const double first = firstStopSeconds(f);
    const double longer = std::max(first, 1.0);
    return Run{cls, f, level, 48000.0, bandsFor(variant), bandLimited, first, longer, 1, longer > first ? 2 : 1};
}

std::vector<Run> runList() {
    std::vector<Run> runs;
    const scoring::Fixture c1 = scoring::loadFixture(kReferenceDir + "/C1.json");
    for (const scoring::FixtureSeries& s : c1.series) {
        for (double f : scoring::numbers(s, "hz")) {
            for (double level : {-80.0, -90.0}) runs.push_back(settledRun("P10 rendered", f, level, s.variant, false));
        }
    }
    const scoring::Fixture c3 = scoring::loadFixture(kReferenceDir + "/C3.json");
    for (const scoring::FixtureSeries& s : c3.series) {
        const double f = scoring::coordinate(s, "frequencyHz");
        for (double level : scoring::numbers(s, "inputDbv")) {
            runs.push_back(settledRun("C3 " + configName(s.variant), f, level, s.variant, true));
        }
    }
    const scoring::Fixture c4 = scoring::loadFixture(kReferenceDir + "/C4.json");
    for (const scoring::FixtureSeries& s : c4.series) {
        const double level = scoring::coordinate(s, "inputDbv");
        for (double f : scoring::numbers(s, "hz")) runs.push_back(settledRun("C4 " + configName(s.variant), f, level, s.variant, true));
    }
    const scoring::Fixture c6 = scoring::loadFixture(kReferenceDir + "/C6.json");
    for (const scoring::FixtureSeries& s : c6.series) {
        const double f = scoring::coordinate(s, "frequencyHz");
        const std::vector<scoring::Cell> sequences = scoring::column(s, "sequence");
        const std::vector<double> from = scoring::numbers(s, "fromDbv");
        const std::vector<double> to = scoring::numbers(s, "toDbv");
        std::map<std::string, double> loudest;
        for (std::size_t i = 0; i < sequences.size(); ++i) {
            const std::string name = std::get<std::string>(sequences[i]);
            const double level = std::max(from[i], to[i]);
            loudest[name] = loudest.count(name) ? std::max(loudest[name], level) : level;
        }
        for (const auto& [name, level] : loudest) {
            for (double rate : {48000.0, f == 1000.0 ? 64000.0 : 320000.0}) {
                const std::string cls = rate == 48000.0 ? "C6 48 kHz" : rate == 64000.0 ? "C6 64 kHz" : "C6 320 kHz";
                runs.push_back(Run{cls, f, level, rate, bandsFor(s.variant), false, 6.0, 6.0, 0, 0});
            }
        }
    }
    return runs;
}

struct Measured {
    std::array<std::array<TrialCost, 6>, 4> at48;  // per band, per level
    std::array<TrialCost, 6> at320;                // band 3, 5 kHz
    std::array<double, 4> prepareS;
    std::map<double, double> factorisationS, windowsPerStopS;  // per band-limited frequency
};

double runCost(const Run& r, const Measured& m, bool longLine, double trials) {
    const double length = longLine ? r.longLengthS : r.firstLengthS;
    const double samples = length * r.rateHz;
    double detector = 0.0;
    for (int b = 0; b < 4; ++b) {
        if (!r.bandsOn[b]) continue;
        const TrialCost& c = r.rateHz == 320000.0 ? m.at320[levelIndex(r.levelDbv)] : m.at48[b][levelIndex(r.levelDbv)];
        detector += samples * (c.firstUs + (trials - 1.0) * c.laterUs + c.acceptUs) * 1e-6;
    }
    double prepare = 0.0;
    for (double p : m.prepareS) prepare += p;
    const double windows = r.bandLimited ? m.windowsPerStopS.at(r.frequencyHz) * (longLine ? r.stopsLong : r.stopsFirst) : 0.0;
    return 1.10 * (detector + prepare + windows);
}

double longestFirstMakespan(std::vector<double> costs, int jobs) {
    std::sort(costs.begin(), costs.end(), std::greater<double>());
    std::vector<double> load(static_cast<std::size_t>(jobs), 0.0);
    for (double c : costs) *std::min_element(load.begin(), load.end()) += c;
    return *std::max_element(load.begin(), load.end());
}

// The fixed workload: 48 detector instances, each band (i mod 4) + 1 prepared and stepped for 0.1 s
// at 48 kHz at its burst frequency, −30 dBV's high drive bound.
double parallelWall(int threads) {
    constexpr int kInstances = 48;
    std::atomic<int> next{0};
    std::atomic<bool> allOk{true};
    const auto worker = [&]() {
        for (int i = next++; i < kInstances; i = next++) {
            const int band = i % 4 + 1;
            const double amplitude = driveAmplitudes(band, -30.0)[1];
            lab::DetectorCircuit<lab::DriveNode::splitter> det;
            det.prepare(band, 48000.0, eng::kReferenceSolverTolerances);
            for (int n = 0; n < 4800; ++n) {
                det.trial(amplitude * std::sin(2.0 * kPi * kBurstHz[band - 1] * n / 48000.0));
                det.accept();
            }
            if (!det.status().ok()) allOk = false;
        }
    };
    const Clock::time_point t0 = Clock::now();
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t) pool.emplace_back(worker);
    for (std::thread& t : pool) t.join();
    const double wall = seconds(t0, Clock::now());
    REQUIRE(allOk.load());
    return wall;
}

}  // namespace

TEST_SUITE("a-type-encoder cost") {

TEST_CASE("a-type-encoder cost: the detector and the projected scoring run" * doctest::skip()) {
    Measured m{};
    std::printf("Detector first/later trial and accept (us), the two drive bounds of each burst level:\n");
    for (int band = 1; band <= 4; ++band) m.at48[band - 1] = trialCosts(band, 48000.0, kBurstHz[band - 1], 12000);
    m.at320 = trialCosts(3, 320000.0, 5000.0, 80000);

    std::printf("Detector prepare() (the rest solve), mean of 20:\n");
    for (int band = 1; band <= 4; ++band) {
        const Clock::time_point t0 = Clock::now();
        for (int k = 0; k < 20; ++k) {
            lab::DetectorCircuit<lab::DriveNode::splitter> det;
            det.prepare(band, 48000.0, eng::kReferenceSolverTolerances);
        }
        m.prepareS[band - 1] = seconds(t0, Clock::now()) / 20.0;
        std::printf("  band %d: %.1f us\n", band, 1e6 * m.prepareS[band - 1]);
    }

    const std::vector<Run> runs = runList();
    std::set<double> bandLimitedHz;
    for (const Run& r : runs) {
        if (r.bandLimited) bandLimitedHz.insert(r.frequencyHz);
    }
    std::printf("Band-limited C3/C4 windows at 48 kHz (three windows of 20 cycles at the first stop):\n");
    double factorisationTotal = 0.0;
    for (double f : bandLimitedHz) {
        const double stop = firstStopSeconds(f);
        std::vector<double> x(static_cast<std::size_t>(stop * 48000.0) + 8);
        for (std::size_t n = 0; n < x.size(); ++n) x[n] = 0.3 * std::sin(2.0 * kPi * f * n / 48000.0) + 0.01;
        scoring::BandLimitedWindowMeter meter(48000.0, f);
        const auto windows = [&]() {
            meter.windowRms(x, stop, 20);
            meter.windowRms(x, stop - 20.0 / f, 20);
            meter.windowRms(x, stop, 20);
        };
        const Clock::time_point t0 = Clock::now();
        windows();
        const Clock::time_point t1 = Clock::now();
        windows();
        const Clock::time_point t2 = Clock::now();
        m.windowsPerStopS[f] = seconds(t1, t2);
        m.factorisationS[f] = std::max(0.0, seconds(t0, t1) - seconds(t1, t2));
        factorisationTotal += m.factorisationS[f];
        std::printf("  %8.2f Hz: factorisation %.4f s, windows per stop %.6f s\n", f, m.factorisationS[f], m.windowsPerStopS[f]);
    }
    std::printf("  every frequency's factorisation, once per worker: %.3f s\n", factorisationTotal);

    std::printf("Parallel throughput (48 detector instances, 0.1 s each at 48 kHz; best of 3):\n");
    std::map<int, double> speedUp;
    double wall1 = 0.0;
    for (int threads : {1, 2, 4, 6, 8}) {
        double best = 1e300;
        for (int rep = 0; rep < 3; ++rep) best = std::min(best, parallelWall(threads));
        if (threads == 1) wall1 = best;
        speedUp[threads] = wall1 / best;
        std::printf("  %d threads: %.3f s, speed-up %.2f, per-thread efficiency %.2f\n", threads, best, speedUp[threads],
                    speedUp[threads] / threads);
    }
    int jobs = 4;
    for (int j : {6, 8}) {
        if (speedUp[j] > speedUp[jobs]) jobs = j;
    }
    const double efficiency = speedUp[jobs] / jobs;
    std::printf("Job count: %d (best measured speed-up among 4, 6, 8: %.2f)\n", jobs, speedUp[jobs]);

    std::map<std::string, std::array<double, 3>> perClass;  // runs, low serial, high serial
    std::vector<double> lowCosts, highCosts;
    for (const Run& r : runs) {
        const double low = runCost(r, m, false, 3.0);
        const double high = runCost(r, m, true, 5.2);
        std::array<double, 3>& c = perClass[r.cls];
        c[0] += 1.0;
        c[1] += low;
        c[2] += high;
        lowCosts.push_back(low);
        highCosts.push_back(high);
    }
    std::printf("Per class (serial seconds; low: first stop, 3.0 trials per band-sample; high: at least 1 s, 5.2):\n");
    double lowSerial = 0.0, highSerial = 0.0;
    for (const auto& [cls, c] : perClass) {
        std::printf("  %-18s %5.0f runs  low %8.1f s  high %8.1f s\n", cls.c_str(), c[0], c[1], c[2]);
        lowSerial += c[1];
        highSerial += c[2];
    }
    const double lowWall = (longestFirstMakespan(lowCosts, jobs) + factorisationTotal) / efficiency;
    const double highWall = (longestFirstMakespan(highCosts, jobs) + factorisationTotal) / efficiency;
    std::printf("Serial: low %.1f s, high %.1f s (%zu runs)\n", lowSerial, highSerial, runs.size());
    std::printf("Projected wall time at %d jobs, longest first: low %.1f s, high %.1f s (gate 1500 s): %s\n", jobs, lowWall,
                highWall, std::max(lowWall, highWall) > 1500.0 ? "OVER THE GATE" : "within the gate");
    CHECK(std::isfinite(highWall));
}

TEST_CASE("a-type-encoder cost: the band compressor's loop on the bursts" * doctest::skip()) {
    lab::LimiterTables tables;
    tables.build();
    std::printf("Band compressor on decision 1's bursts (30 ms on, 30 ms off, 48 kHz):\n");
    double meanUsSum = 0.0;
    double worstSampleUs = 0.0;
    double evaluationsSum = 0.0;
    int cases = 0;
    std::array<double, 4> bandUs{};
    for (int band = 1; band <= 4; ++band) {
        for (double level : kLevelsDbv) {
            lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
            comp.prepare(band, 48000.0, tables, eng::kReferenceSolverTolerances);
            const double peak = std::sqrt(2.0) * std::pow(10.0, level / 20.0);
            constexpr int kRepeats = 4;
            constexpr int kSamples = 2880;
            double total = 0.0;
            double worst = 0.0;
            for (int n = 0; n < kRepeats * kSamples; ++n) {
                const int k = n % kSamples;
                const double x = k < 1440 ? peak * std::sin(2.0 * kPi * kBurstHz[band - 1] * k / 48000.0) : 0.0;
                const Clock::time_point t0 = Clock::now();
                comp.step(x);
                const double us = 1e6 * seconds(t0, Clock::now());
                total += us;
                worst = std::max(worst, us);
            }
            REQUIRE(comp.status().ok());
            const lab::LoopStats& st = comp.stats();
            const double evaluations = static_cast<double>(st.totalEvaluations) / static_cast<double>(st.samples);
            const double meanUs = total / (kRepeats * kSamples);
            std::printf("  band %d, %5.1f dBV: %.2f evaluations per sample (max %d), %.2f us per band-sample, worst sample %.1f us\n",
                        band, level, evaluations, st.maxEvaluations, meanUs, worst);
            meanUsSum += meanUs;
            bandUs[static_cast<std::size_t>(band - 1)] += meanUs / kLevelsDbv.size();
            worstSampleUs = std::max(worstSampleUs, worst);
            evaluationsSum += evaluations;
            ++cases;
        }
    }
    const double encoderUs = bandUs[0] + bandUs[1] + bandUs[2] + bandUs[3];
    std::printf("Mean over the %d cases: %.2f evaluations per sample, %.2f us per band-sample; worst single sample %.1f us\n",
                cases, evaluationsSum / cases, meanUsSum / cases, worstSampleUs);
    std::printf("Four bands (each band's mean over its levels): %.1f us per sample = %.0f%% of one core at 48 kHz (budget 20.83 us; target 50%%)\n",
                encoderUs, 100.0 * encoderUs * 48000.0 * 1e-6);
    CHECK(std::isfinite(encoderUs));
}

}  // TEST_SUITE
