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
// Omits: the tolerance proposal (decision 2's 10 × floor, caps): the controller and the operator
//   set the tolerance from this table; any comparison with the fixture's outputs (Task 14).
// The case is skipped by default: -tc="a-type-encoder sensitivity floor*" --no-skip.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/detector-rest.h"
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
    {"input +1 ulp", lab::kReferenceSolverTolerances, 1},
    {"input -1 ulp", lab::kReferenceSolverTolerances, -1},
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

void printTrace(const std::string& name, const std::vector<const char*>& channels, const std::vector<ChannelFloor>& f,
                double& overall) {
    std::size_t worst = 0;
    for (std::size_t c = 1; c < f.size(); ++c) {
        if (!(f[c].floor <= f[worst].floor)) worst = c;
    }
    std::printf("  %-28s floor %9.3g V (%s, %s, sample %ld) |", name.c_str(), f[worst].floor, channels[worst],
                f[worst].perturbation, f[worst].sample);
    for (std::size_t c = 0; c < f.size(); ++c) std::printf(" %s %.2g", channels[c], f[c].floor);
    std::printf("\n");
    overall = std::max(overall, f[worst].floor);
}

Series runBurst(int band, const std::vector<double>& x, const lab::LimiterTables& tables, const Perturbation* p) {
    lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
    comp.prepare(band, 48000.0, tables, p != nullptr ? p->tolerances : lab::kReferenceSolverTolerances);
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
    det.prepare(band, 64000.0, p != nullptr ? p->tolerances : lab::kReferenceSolverTolerances);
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
    enc.prepare(48000.0, {true, true, true, true}, tables, p != nullptr ? p->tolerances : lab::kReferenceSolverTolerances);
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

    std::printf("Rests (Newton step tolerance 5e-15 V; floor in V, A for iE0 and iB0):\n");
    const std::vector<const char*> restChannels{"anode1", "anode2", "tp67", "tp66", "tp65", "line", "d0", "iE0", "iB0", "vbe0"};
    for (int band = 1; band <= 4; ++band) {
        const Series nominal = restSeries(band, lab::kReferenceSolverTolerances);
        std::vector<ChannelFloor> f(restChannels.size());
        fold(nominal, restSeries(band, kPerturbations[1].tolerances), kPerturbations[1].name, {0}, f);
        double ignored = 0.0;
        printTrace("rest band " + std::to_string(band), restChannels, f, ignored);
    }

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
        char name[64];
        std::snprintf(name, sizeof name, "burst band %d %+.1f dBV", band, level);
        printTrace(name, burstChannels, f, overall);
    }

    std::printf("Replays (64 kHz, the recorded window and strided samples):\n");
    const js::Document& replays = js::member(doc, "replays", "fixture");
    const long samples = static_cast<long>(js::integerMember(replays, "samples", "replays"));
    const long stride = static_cast<long>(js::integerMember(replays, "strideSamples", "replays"));
    const long firstStrided = static_cast<long>(js::integerMember(replays, "stridedFirstSample", "replays"));
    const js::Document& replayTraces = js::asArray(js::member(replays, "traces", "replays"), "replays.traces");
    const std::vector<const char*> replayChannels{"tp67", "tp66", "tp65", "line"};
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
        printTrace("replay band " + std::to_string(band) + " " + levelName, replayChannels, f, overall);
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
    printTrace("step", stepChannels, f, overall);

    std::printf("Largest voltage floor over the bursts, replays and step: %.3g V\n", overall);
    CHECK(std::isfinite(overall));
}

}  // TEST_SUITE
