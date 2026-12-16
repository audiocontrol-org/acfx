// a-type-encoder-equivalence-compressor-test.cpp: the C++ lab's band compressor against the
// TypeScript reference fixture's tone bursts (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 14).
//
// Models: every burst trace (four bands × six levels, 48 kHz, 1440 samples on then 1440 off)
//   driven with the fixture's x through BandCompressor<DetectorCircuit<splitter>> at the reference
//   solver tolerances, compared at every sample on y, the control voltage, tp67, tp66, tp65 and
//   line, each within the approved tolerance of its trace and channel
//   (support/a-type-encoder-reference.h; a proposal of 0 takes the band's minimum). Every
//   channel's worst difference is printed, pass or fail.
// Omits: the summing networks and the encoder's ordering (the encoder test).

#include <doctest/doctest.h>

#include "labs/a-type-encoder/band-compressor.h"
#include "labs/a-type-encoder/detector-circuit.h"
#include "labs/a-type-encoder/limiter-tables.h"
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

TEST_CASE("equivalence: the band compressor's tone bursts against the fixture") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    const js::Document& bursts = js::member(doc, "bursts", "fixture");
    REQUIRE(js::doubleMember(bursts, "sampleRateHz", "bursts") == 48000.0);
    const js::Document& traces = js::asArray(js::member(bursts, "traces", "bursts"), "bursts.traces");
    REQUIRE(traces.size() == 24);
    lab::LimiterTables tables;
    tables.build();
    const std::array<const char*, 6> names{"y", "controlVolts", "tp67", "tp66", "tp65", "line"};
    std::printf("Bursts (48 kHz, every sample):\n");
    for (std::size_t t = 0; t < traces.size(); ++t) {
        const std::string ctx = "bursts.traces[" + std::to_string(t) + "]";
        const int band = static_cast<int>(js::integerMember(traces[t], "band", ctx));
        const double level = js::doubleMember(traces[t], "levelDbv", ctx);
        const ref::BurstTolerance& tol = ref::burstTolerance(band, level);
        const std::vector<double> x = js::asDoubleArray(js::member(traces[t], "x", ctx), ctx + ".x");

        lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
        comp.prepare(band, 48000.0, tables, lab::kReferenceSolverTolerances);
        std::array<std::vector<double>, 6> got;
        std::vector<long> index(x.size());
        for (std::size_t n = 0; n < x.size(); ++n) {
            const double y = comp.step(x[n]);
            const lab::DetectorSample& s = comp.lastSample();
            const std::array<double, 6> v{y, comp.controlVolts(), s.tp67, s.tp66, s.tp65, s.line};
            for (std::size_t c = 0; c < 6; ++c) got[c].push_back(v[c]);
            index[n] = static_cast<long>(n);
        }
        CHECK(comp.status().ok());
        char name[64];
        std::snprintf(name, sizeof name, "burst band %d %+.1f dBV", band, level);
        for (std::size_t c = 0; c < 6; ++c) {
            const std::vector<double> want = js::asDoubleArray(js::member(traces[t], names[c], ctx), ctx + "." + names[c]);
            ref::report(name, names[c], ref::worstOf(got[c], want, index), ref::approved(tol.channels[c], band));
        }
    }
}

}  // TEST_SUITE
