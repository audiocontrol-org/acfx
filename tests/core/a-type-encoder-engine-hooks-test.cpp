// a-type-encoder-engine-hooks-test.cpp: the real-time engine's hooks for the core effect (plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 3; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.2, §6, §7, §8 and
// decisions 5-7).
//
// Models, each expectation from the plan or the design:
//   - all four compressors run (R6): an off band's compressor is prepared and stepped and only the
//     line network leaves it out, so its state (control voltage and detector nodes) equals, sample
//     for sample and bit for bit, that of a run in which the band is on (the compressor's input is
//     the band filter of the input low-pass, which no mask changes); pin 4 at the seven old masks
//     stays bit for bit with the frozen baseline (a-type-encoder-engine-baseline-test.cpp).
// Omits: the effect around the engine (Task 4 onwards).

#include <doctest/doctest.h>

#include "support/a-type-encoder-engine-baseline.h"

#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {

namespace base = acfx::test_support::a_type_encoder_engine_baseline;
namespace lab = acfx::labs::a_type_encoder;

constexpr std::array<bool, 4> kStudioTrick{false, false, true, true};

bool sameBits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// Each band's compressor state per sample: its control voltage and detector nodes.
struct CompressorTrace {
    std::array<std::vector<double>, 4> controlVolts, line, tp65;
};

template <class Configure>
CompressorTrace traceCompressors(double rate, const std::array<bool, 4>& mask, bool vector, const std::vector<double>& x,
                                 Configure configure) {
    lab::RealtimeEncoder enc;
    enc.prepare(rate, mask, base::liveLimiterTables(), base::liveStringTables(), lab::RealtimeNewtonOptions{},
                vector ? lab::RealtimeEnginePath::vector : lab::RealtimeEnginePath::scalar);
    configure(enc);
    CompressorTrace t;
    for (double v : x) {
        enc.processSample(v);
        for (int b = 1; b <= 4; ++b) {
            const auto& c = enc.compressor(b);
            t.controlVolts[static_cast<std::size_t>(b - 1)].push_back(c.controlVolts());
            t.line[static_cast<std::size_t>(b - 1)].push_back(c.lastSample().line);
            t.tp65[static_cast<std::size_t>(b - 1)].push_back(c.lastSample().tp65);
        }
    }
    REQUIRE(enc.status().ok());
    return t;
}
CompressorTrace traceCompressors(double rate, const std::array<bool, 4>& mask, bool vector, const std::vector<double>& x) {
    return traceCompressors(rate, mask, vector, x, [](lab::RealtimeEncoder&) {});
}

bool sameTrace(const std::vector<double>& a, const std::vector<double>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t n = 0; n < a.size(); ++n)
        if (!sameBits(a[n], b[n])) return false;
    return true;
}

std::vector<bool> paths() {
    std::vector<bool> p{false};
    if (lab::vectorPathAvailable()) p.push_back(true);
    return p;
}

}  // namespace

TEST_SUITE("a-type-encoder engine hooks") {

TEST_CASE("all four compressors run: an off band's state equals the state of a run with it on, both paths") {
    for (bool vector : paths()) {
        for (double rate : {48000.0, 96000.0}) {
            CAPTURE(vector);
            CAPTURE(rate);
            const std::vector<double> x = base::renderInput(base::BaselineInput::c6Step, rate);
            const CompressorTrace off = traceCompressors(rate, kStudioTrick, vector, x);
            const CompressorTrace on = traceCompressors(rate, base::kStock, vector, x);
            for (std::size_t b = 0; b < 2; ++b) {
                CAPTURE(b + 1);
                CHECK(std::isfinite(off.controlVolts[b].back()));
                CHECK(sameTrace(off.controlVolts[b], on.controlVolts[b]));
                CHECK(sameTrace(off.line[b], on.line[b]));
                CHECK(sameTrace(off.tp65[b], on.tp65[b]));
            }
        }
    }
}

}  // TEST_SUITE
