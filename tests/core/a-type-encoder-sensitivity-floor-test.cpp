// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-sensitivity-floor-test.cpp: the C++ lab's own sensitivity floor per trace of the
// reference fixture (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 13,
// decision 2).
//
// Models: for every trace of decision 1 the lab runs on the fixture's INPUTS only (the burst x,
//   the replay drive, the step's pin 10; the fixture's outputs are not read), at the nominal
//   tolerances and then under four perturbations: loop tolerance 0.5e-12 V; Newton step
//   tolerance 5e-15 V; the input +1 ulp per sample; the input −1 ulp per sample
//   (std::nextafter). The floor of each output channel is the largest |difference| from the
//   nominal run over the four reruns, printed with the perturbation and the sample where it
//   occurs; the trace's floor is the largest over its channels. Channels are the outputs Task 14
//   compares: bursts y, controlVolts, tp67, tp66, tp65, line (every sample); replays tp67, tp66,
//   tp65, line (the recorded window and the strided samples); the step tp33, pin 8, pin 4 and the
//   four control voltages (every sample); rests the six node voltages, d0, iE0, iB0, Vbe0 (the
//   rest has no loop and no input, so only the Newton perturbation applies).
// The proposal (decision 2, Task 13 step 2), per trace and channel: 10 × floor, capped at 1% of the
//   tightest criterion tolerance the channel feeds:
//   - y, tp33, pin 8, pin 4: 0.005 dB as a relative amplitude, (1 − 10^(−0.005/20))·peak, and
//     0.02 deg of relative phase, sin(0.02 deg)·peak, the tighter of the two (the phase);
//     peak = the channel's largest |value| in the nominal run;
//   - control voltages: 0.005 dB through the attenuator's slope, 0.005/max|d(20·log10 H)/dVc|
//     over the nominal run's operating points (none where the slope is 0 throughout: both FETs
//     pinched off);
//   - the detector nodes tp67, tp66, tp65, line and the rest's node voltages feed no criterion
//     directly: no cap;
//   - the rest's iE0 and iB0: the rest's node tolerance (its largest node proposal) × gE, × gB at
//     rest; d0 and Vbe0: 2 × the larger of their two nodes' proposals.
//   Where a rest's floor is 0 its proposal is 0 (exact); a candidate minimum is printed beside it,
//   10 × the floor of the same band's zero-signal replay (its largest channel).
// Omits: the final tolerance (the operator's); any comparison with the fixture's outputs (Task 14).
// The case is skipped by default: -tc="a-type-encoder sensitivity floor*" --no-skip.

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/detector-rest.h"
#include "labs/a-type-encoder/encoder.h"
#include "support/a-type-encoder-json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace js = acfx::test_support::json;
using Series = std::vector<std::vector<double>>;  // per channel, per recorded sample

const std::string kFixture =
    std::string(ACFX_A_TYPE_ENCODER_FIXTURE_DIR) + "/adopted-model-reference.json";

struct Perturbation {
    const char* name;
    lab::SolverTolerances tolerances;
    int inputUlps;  // +1, −1 or 0
};

const std::array<Perturbation, 4> kPerturbations{{
    {"loop 0.5e-12", {0.5e-12, 100, 1e-14, 200}, 0},
    {"newton 5e-15", {1e-12, 100, 5e-15, 200}, 0},
    {"input +1 ulp", eng::kReferenceSolverTolerances, 1},
    {"input -1 ulp", eng::kReferenceSolverTolerances, -1},
}};

double perturbed(double x, int ulps) {
    if (ulps > 0) return std::nextafter(x, std::numeric_limits<double>::infinity());
    if (ulps < 0) return std::nextafter(x, -std::numeric_limits<double>::infinity());
    return x;
}

struct ChannelFloor {
    double floor = 0.0;
    const char* perturbation = "-";
    long sample = -1;
};

// Folds one rerun into each channel's floor. sampleIndex maps a recorded position to its sample.
void fold(const Series& nominal, const Series& rerun, const char* perturbation, const std::vector<long>& sampleIndex,
          std::vector<ChannelFloor>& floors) {
    for (std::size_t c = 0; c < nominal.size(); ++c) {
        for (std::size_t i = 0; i < nominal[c].size(); ++i) {
            const double d = std::fabs(rerun[c][i] - nominal[c][i]);
            if (!(d <= floors[c].floor)) {  // NaN counts as the largest
                floors[c].floor = d;
                floors[c].perturbation = perturbation;
                floors[c].sample = sampleIndex[i];
            }
        }
    }
}

constexpr double kNoCap = std::numeric_limits<double>::infinity();

double amplitudeCap(const std::vector<double>& v) {
    double peak = 0.0;
    for (double x : v) peak = std::max(peak, std::fabs(x));
    const double amplitude = (1.0 - std::pow(10.0, -0.005 / 20.0)) * peak;
    const double phase = std::sin(0.02 * 3.14159265358979323846 / 180.0) * peak;
    return std::min(amplitude, phase);
}

double controlCap(int band, const std::vector<double>& controlVolts, const lab::LimiterTables& tables) {
    lab::GainStage g;
    g.prepare(band, 48000.0, tables);
    double slope = 0.0;
    for (double vc : controlVolts) {
        const double d = 1e-6;
        const double up = 20.0 * std::log10(g.attenuatorFactor(vc + d));
        const double down = 20.0 * std::log10(g.attenuatorFactor(vc - d));
        slope = std::max(slope, std::fabs(up - down) / (2.0 * d));
    }
    return slope > 0.0 ? 0.005 / slope : kNoCap;
}

// Prints each channel: floor, 10 × floor, cap, proposal, whether the cap binds, and the floor at full
// precision (%.17g: the approved tolerance is 10 × it, support/a-type-encoder-reference.h). Returns
// the trace's floor.
double printTrace(const std::string& name, const std::vector<const char*>& channels, const std::vector<ChannelFloor>& f,
                  const std::vector<double>& caps, double& overall) {
    double traceFloor = 0.0;
    for (std::size_t c = 0; c < f.size(); ++c) {
        const double tenX = 10.0 * f[c].floor;
        const double proposal = std::min(tenX, caps[c]);
        const bool binds = caps[c] < tenX;
        std::printf("  %-26s %-12s floor %9.3g  10x %9.3g  cap %9.3g  proposal %9.3g  %s  (%s, sample %ld)  floor exactly %.17g\n",
                    name.c_str(), channels[c], f[c].floor, tenX, caps[c], proposal, binds ? "CAP BINDS" : "cap free ",
                    f[c].perturbation, f[c].sample, f[c].floor);
        traceFloor = std::max(traceFloor, f[c].floor);
    }
    overall = std::max(overall, traceFloor);
    return traceFloor;
}

Series runBurst(int band, const std::vector<double>& x, const lab::LimiterTables& tables, const Perturbation* p) {
    lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
    comp.prepare(band, 48000.0, tables, p != nullptr ? p->tolerances : eng::kReferenceSolverTolerances);
    Series out(6, std::vector<double>(x.size()));
    for (std::size_t n = 0; n < x.size(); ++n) {
        const double y = comp.step(perturbed(x[n], p != nullptr ? p->inputUlps : 0));
        const lab::DetectorSample& s = comp.lastSample();
        const double v[6] = {y, comp.controlVolts(), s.tp67, s.tp66, s.tp65, s.line};
        for (std::size_t c = 0; c < 6; ++c) out[c][n] = v[c];
    }
    REQUIRE(comp.status().ok());
    return out;
}

Series runReplay(int band, const std::vector<double>& drive, long samples, long windowStart, long stride, long firstStrided,
                 const Perturbation* p, std::vector<long>& recorded) {
    lab::DetectorCircuit<lab::DriveNode::splitter> det;
    det.prepare(band, 64000.0, p != nullptr ? p->tolerances : eng::kReferenceSolverTolerances);
    Series out(4);
    recorded.clear();
    for (long n = 0; n < samples; ++n) {
        det.trial(perturbed(drive[static_cast<std::size_t>(n) % drive.size()], p != nullptr ? p->inputUlps : 0));
        det.accept();
        if (n >= windowStart || (n >= firstStrided && (n - firstStrided) % stride == 0)) {
            const lab::DetectorSample& s = det.sample();
            const double v[4] = {s.tp67, s.tp66, s.tp65, s.line};
            for (std::size_t c = 0; c < 4; ++c) out[c].push_back(v[c]);
            recorded.push_back(n);
        }
    }
    REQUIRE(det.status().ok());
    return out;
}

Series runStep(const std::vector<double>& pin10, const lab::LimiterTables& tables, const Perturbation* p) {
    lab::Encoder enc;
    enc.prepare(48000.0, {true, true, true, true}, tables, p != nullptr ? p->tolerances : eng::kReferenceSolverTolerances);
    Series out(7, std::vector<double>(pin10.size()));
    for (std::size_t n = 0; n < pin10.size(); ++n) {
        const lab::EncoderTaps t = enc.processSample(perturbed(pin10[n], p != nullptr ? p->inputUlps : 0));
        const double v[7] = {t.tp33, t.pin8, t.pin4, enc.controlVolts(1), enc.controlVolts(2), enc.controlVolts(3),
                             enc.controlVolts(4)};
        for (std::size_t c = 0; c < 7; ++c) out[c][n] = v[c];
    }
    REQUIRE(enc.status().ok());
    return out;
}

Series restSeries(int band, const lab::SolverTolerances& tolerances) {
    const lab::DetectorRest<lab::DriveNode::splitter> r =
        lab::solveDetectorRest<lab::DriveNode::splitter>(lab::detectorElementsForBand(band), tolerances);
    const double v[10] = {r.anode1, r.anode2, r.tp67, r.tp66, r.tp65, r.line, r.d0, r.iE0, r.iB0, r.vbe0};
    Series out(10);
    for (std::size_t c = 0; c < 10; ++c) out[c].push_back(v[c]);
    return out;
}

}  // namespace

TEST_SUITE("a-type-encoder sensitivity floor") {

TEST_CASE("a-type-encoder sensitivity floor: every trace of the fixture, from its inputs" * doctest::skip()) {
    const js::Document doc = js::loadFile(kFixture);
    lab::LimiterTables tables;
    tables.build();
    double overall = 0.0;

    std::printf("Bursts (48 kHz, every sample):\n");
    const js::Document& bursts = js::member(doc, "bursts", "fixture");
    const js::Document& burstTraces = js::asArray(js::member(bursts, "traces", "bursts"), "bursts.traces");
    const std::vector<const char*> burstChannels{"y", "controlVolts", "tp67", "tp66", "tp65", "line"};
    for (std::size_t t = 0; t < burstTraces.size(); ++t) {
        const std::string ctx = "bursts.traces[" + std::to_string(t) + "]";
        const int band = static_cast<int>(js::integerMember(burstTraces[t], "band", ctx));
        const double level = js::doubleMember(burstTraces[t], "levelDbv", ctx);
        const std::vector<double> x = js::asDoubleArray(js::member(burstTraces[t], "x", ctx), ctx + ".x");
        std::vector<long> index(x.size());
        for (std::size_t n = 0; n < x.size(); ++n) index[n] = static_cast<long>(n);
        const Series nominal = runBurst(band, x, tables, nullptr);
        std::vector<ChannelFloor> f(burstChannels.size());
        for (const Perturbation& p : kPerturbations) fold(nominal, runBurst(band, x, tables, &p), p.name, index, f);
        const std::vector<double> caps{amplitudeCap(nominal[0]), controlCap(band, nominal[1], tables), kNoCap, kNoCap, kNoCap,
                                       kNoCap};
        char name[64];
        std::snprintf(name, sizeof name, "burst band %d %+.1f dBV", band, level);
        printTrace(name, burstChannels, f, caps, overall);
    }

    std::printf("Replays (64 kHz, the recorded window and strided samples):\n");
    const js::Document& replays = js::member(doc, "replays", "fixture");
    const long samples = static_cast<long>(js::integerMember(replays, "samples", "replays"));
    const long stride = static_cast<long>(js::integerMember(replays, "strideSamples", "replays"));
    const long firstStrided = static_cast<long>(js::integerMember(replays, "stridedFirstSample", "replays"));
    const js::Document& replayTraces = js::asArray(js::member(replays, "traces", "replays"), "replays.traces");
    const std::vector<const char*> replayChannels{"tp67", "tp66", "tp65", "line"};
    std::array<double, 4> zeroSignalFloor{};
    for (std::size_t t = 0; t < replayTraces.size(); ++t) {
        const std::string ctx = "replays.traces[" + std::to_string(t) + "]";
        const int band = static_cast<int>(js::integerMember(replayTraces[t], "band", ctx));
        const long windowStart = static_cast<long>(js::integerMember(replayTraces[t], "windowStart", ctx));
        const js::Document& level = js::member(replayTraces[t], "inputDbv", ctx);
        const std::vector<double> drive = js::asDoubleArray(js::member(replayTraces[t], "drive", ctx), ctx + ".drive");
        std::vector<long> recorded;
        const Series nominal = runReplay(band, drive, samples, windowStart, stride, firstStrided, nullptr, recorded);
        std::vector<ChannelFloor> f(replayChannels.size());
        for (const Perturbation& p : kPerturbations) {
            std::vector<long> again;
            fold(nominal, runReplay(band, drive, samples, windowStart, stride, firstStrided, &p, again), p.name, recorded, f);
        }
        const std::string levelName = level.is_null() ? "zero signal" : (std::to_string(static_cast<int>(js::asDouble(level, ctx))) + " dBV");
        const double traceFloor = printTrace("replay band " + std::to_string(band) + " " + levelName, replayChannels, f,
                                             std::vector<double>(4, kNoCap), overall);
        if (level.is_null()) zeroSignalFloor[static_cast<std::size_t>(band - 1)] = traceFloor;
    }

    std::printf("Step (stock, 48 kHz, every sample):\n");
    const js::Document& step = js::member(doc, "step", "fixture");
    const std::vector<double> pin10 = js::asDoubleArray(js::member(step, "pin10", "step"), "step.pin10");
    std::vector<long> index(pin10.size());
    for (std::size_t n = 0; n < pin10.size(); ++n) index[n] = static_cast<long>(n);
    const std::vector<const char*> stepChannels{"tp33", "pin8", "pin4", "ctl1", "ctl2", "ctl3", "ctl4"};
    const Series nominal = runStep(pin10, tables, nullptr);
    std::vector<ChannelFloor> f(stepChannels.size());
    for (const Perturbation& p : kPerturbations) fold(nominal, runStep(pin10, tables, &p), p.name, index, f);
    std::vector<double> stepCaps{amplitudeCap(nominal[0]), amplitudeCap(nominal[1]), amplitudeCap(nominal[2])};
    for (int band = 1; band <= 4; ++band) stepCaps.push_back(controlCap(band, nominal[static_cast<std::size_t>(2 + band)], tables));
    printTrace("step", stepChannels, f, stepCaps, overall);

    std::printf("Rests (Newton step tolerance 5e-15 V; volts, amps for iE0 and iB0):\n");
    const std::vector<const char*> restChannels{"anode1", "anode2", "tp67", "tp66", "tp65", "line", "d0", "iE0", "iB0", "vbe0"};
    for (int band = 1; band <= 4; ++band) {
        const Series restNominal = restSeries(band, eng::kReferenceSolverTolerances);
        std::vector<ChannelFloor> rf(restChannels.size());
        fold(restNominal, restSeries(band, kPerturbations[1].tolerances), kPerturbations[1].name, {0}, rf);
        // Node proposals (no cap); then the derived quantities from them, as decision 2 states.
        double nodeProposal = 0.0;
        for (std::size_t c = 0; c < 6; ++c) nodeProposal = std::max(nodeProposal, 10.0 * rf[c].floor);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const auto q = e.qn09.evaluate(restNominal[9][0]);
        const double candidate = 10.0 * zeroSignalFloor[static_cast<std::size_t>(band - 1)];
        const auto derived = [&](double node, std::size_t c) {
            const double pair = c == 6   ? std::max(10.0 * rf[4].floor, 10.0 * rf[5].floor)
                                : c == 9 ? std::max(10.0 * rf[3].floor, 10.0 * rf[4].floor)
                                         : node;
            return c == 7 ? node * q.gE : c == 8 ? node * q.gB : (c == 6 || c == 9) ? 2.0 * pair : 10.0 * rf[c].floor;
        };
        for (std::size_t c = 0; c < restChannels.size(); ++c) {
            const double proposal = derived(nodeProposal, c);
            const double minimum = c == 7 ? candidate * q.gE : c == 8 ? candidate * q.gB : (c == 6 || c == 9) ? 2.0 * candidate : candidate;
            std::printf("  rest band %d %-8s floor %9.3g  proposal %9.3g%s  candidate minimum %9.3g (10 x the zero-signal replay floor %.3g)\n",
                        band, restChannels[c], rf[c].floor, proposal, proposal == 0.0 ? " (exact)" : "        ", minimum,
                        zeroSignalFloor[static_cast<std::size_t>(band - 1)]);
        }
    }

    std::printf("Largest voltage floor over the bursts, replays and step: %.3g V\n", overall);
    CHECK(std::isfinite(overall));
}

}  // TEST_SUITE
