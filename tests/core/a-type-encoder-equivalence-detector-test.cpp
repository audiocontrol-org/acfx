// a-type-encoder-equivalence-detector-test.cpp: the C++ lab's detector against the TypeScript
// reference fixture, the rests and the 64 kHz replays (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 14).
//
// Models: the rest of each band (the six node voltages, d0, iE0, iB0, Vbe0) solved by the lab and
//   compared with the fixture's; each replay driven with the fixture's drive (its 1280-sample
//   period repeated for 128000 samples at 64 kHz, trial then accept per sample) and compared at
//   every recorded sample, the window and the strided samples, on tp67, tp66, tp65 and line.
//   Tolerances: the approved table (support/a-type-encoder-reference.h); the rests' floors are all
//   0, so they take the band's minimum (× gE, × gB at rest for the currents; 2 × for d0 and Vbe0).
//   Every channel's worst difference is printed, pass or fail.
// Omits: the gain stage and the loop (the compressor test); the fixture's anode drops, branch
//   currents and residuals (decision 1 does not compare them).

#include <doctest/doctest.h>

#include "labs/a-type-encoder/detector-circuit.h"
#include "labs/a-type-encoder/detector-rest.h"
#include "support/a-type-encoder-reference.h"

#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

}  // namespace

TEST_SUITE("a-type-encoder equivalence") {

TEST_CASE("equivalence: the detector's rest of every band against the fixture") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    const js::Document& rests = js::asArray(js::member(doc, "rests", "fixture"), "rests");
    REQUIRE(rests.size() == 4);
    std::printf("Rests (volts; amps for iE0 and iB0):\n");
    for (std::size_t i = 0; i < rests.size(); ++i) {
        const std::string ctx = "rests[" + std::to_string(i) + "]";
        const int band = static_cast<int>(js::integerMember(rests[i], "band", ctx));
        const js::Document& volts = js::member(rests[i], "volts", ctx);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const lab::DetectorRest<lab::DriveNode::splitter> r =
            lab::solveDetectorRest<lab::DriveNode::splitter>(e, lab::kReferenceSolverTolerances);
        REQUIRE(r.check.kclWithin);
        const auto q = e.qn09.evaluate(r.vbe0);
        const double node = ref::bandMinimum(band);
        struct Channel {
            const char* name;
            double lab, fixture, tolerance;
        };
        const std::array<Channel, 10> channels{{
            {"anode1", r.anode1, js::doubleMember(volts, "anode1", ctx), node},
            {"anode2", r.anode2, js::doubleMember(volts, "anode2", ctx), node},
            {"tp67", r.tp67, js::doubleMember(volts, "tp67", ctx), node},
            {"tp66", r.tp66, js::doubleMember(volts, "tp66", ctx), node},
            {"tp65", r.tp65, js::doubleMember(volts, "tp65", ctx), node},
            {"line", r.line, js::doubleMember(volts, "line", ctx), node},
            {"d0", r.d0, js::doubleMember(rests[i], "d0", ctx), 2.0 * node},
            {"iE0", r.iE0, js::doubleMember(rests[i], "iE0", ctx), node * q.gE},
            {"iB0", r.iB0, js::doubleMember(rests[i], "iB0", ctx), node * q.gB},
            {"vbe0", r.vbe0, js::doubleMember(rests[i], "vbe0", ctx), 2.0 * node},
        }};
        for (const Channel& c : channels) {
            ref::Worst w;
            ref::fold(w, 0, c.lab, c.fixture);
            ref::report("rest band " + std::to_string(band), c.name, w, c.tolerance);
        }
    }
}

TEST_CASE("equivalence: the detector's replays at 64 kHz against the fixture") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    const js::Document& replays = js::member(doc, "replays", "fixture");
    REQUIRE(js::doubleMember(replays, "sampleRateHz", "replays") == 64000.0);
    const long samples = static_cast<long>(js::integerMember(replays, "samples", "replays"));
    const long stride = static_cast<long>(js::integerMember(replays, "strideSamples", "replays"));
    const long firstStrided = static_cast<long>(js::integerMember(replays, "stridedFirstSample", "replays"));
    const js::Document& traces = js::asArray(js::member(replays, "traces", "replays"), "replays.traces");
    const std::array<const char*, 4> names{"tp67", "tp66", "tp65", "line"};
    std::printf("Replays (64 kHz; the window and the strided samples):\n");
    for (std::size_t t = 0; t < traces.size(); ++t) {
        const std::string ctx = "replays.traces[" + std::to_string(t) + "]";
        const int band = static_cast<int>(js::integerMember(traces[t], "band", ctx));
        const long windowStart = static_cast<long>(js::integerMember(traces[t], "windowStart", ctx));
        const js::Document& level = js::member(traces[t], "inputDbv", ctx);
        const ref::ReplayTolerance& tol = ref::replayTolerance(band, level);
        const std::vector<double> drive = js::asDoubleArray(js::member(traces[t], "drive", ctx), ctx + ".drive");
        const js::Document& window = js::member(traces[t], "window", ctx);
        const js::Document& strided = js::member(traces[t], "strided", ctx);

        std::array<std::vector<double>, 4> labWindow, labStrided;
        std::vector<long> windowSamples, stridedSamples;
        lab::DetectorCircuit<lab::DriveNode::splitter> det;
        det.prepare(band, 64000.0, lab::kReferenceSolverTolerances);
        for (long n = 0; n < samples; ++n) {
            det.trial(drive[static_cast<std::size_t>(n) % drive.size()]);
            det.accept();
            const lab::DetectorSample& s = det.sample();
            const std::array<double, 4> v{s.tp67, s.tp66, s.tp65, s.line};
            if (n >= windowStart) {
                for (std::size_t c = 0; c < 4; ++c) labWindow[c].push_back(v[c]);
                windowSamples.push_back(n);
            }
            if (n >= firstStrided && (n - firstStrided) % stride == 0) {
                for (std::size_t c = 0; c < 4; ++c) labStrided[c].push_back(v[c]);
                stridedSamples.push_back(n);
            }
        }
        REQUIRE(det.status().ok());
        const std::string name =
            "replay band " + std::to_string(band) + " " +
            (level.is_null() ? std::string("zero signal") : std::to_string(static_cast<int>(js::asDouble(level, ctx))) + " dBV");
        for (std::size_t c = 0; c < 4; ++c) {
            const std::vector<double> fw = js::asDoubleArray(js::member(window, names[c], ctx), ctx + ".window");
            const std::vector<double> fs = js::asDoubleArray(js::member(strided, names[c], ctx), ctx + ".strided");
            ref::Worst w = ref::worstOf(labWindow[c], fw, windowSamples);
            const ref::Worst ws = ref::worstOf(labStrided[c], fs, stridedSamples);
            ref::fold(w, ws.sample, ws.lab, ws.fixture);
            ref::report(name, names[c], w, ref::approved(tol.channels[c], band));
        }
    }
}

}  // TEST_SUITE
