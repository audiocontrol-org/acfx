// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-rescue-test.cpp: the real-time engine's one rescue
// (operator, 2026-12-16, after Task 9's stop; design
// docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md §4b; plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 9 amendment).
//
// Models, each expectation from the operator's decision or derived here:
//   - the joint rows (evaluateJointSystem): the lab's 13 rows at the drive D(l), with the drive's
//     slope in the anode rows' line column; their Jacobian against central finite differences of
//     the rows themselves (the drive law included), at a mid-transient state of band 2 (the failing
//     input's) and at a synthetic drive law whose slope is large, every entry within 1e-6 relative
//     (or 1e-9 absolute);
//   - the full unknowns recovered from the reduced solution satisfy the lab's string rows (vj, a1,
//     a2, r) to 1e-12 A or V, and carry the reduced nodes and junctions unchanged;
//   - the regression inputs: every failure of the neighbourhood scan (onsets from rest, 9-20 kHz,
//     −40 to +10 dBV, stock and studio trick, 44.1, 48 and 96 kHz, 0.1 s; plan Task 9's diagnosis)
//     runs ok on both paths; a compact representative set runs by default (the scored cell, C3
//     stock 15 kHz −17 dBV at 48 kHz, and six more across the rates, bands 2-4 and both
//     configurations: the cases the measured start rule left at the cap), the full list
//     skip-by-default. Each against the lab (the 1e-12 V loop): every tap
//     within decision 2's bound (ε ≤ 8.7e-4, the fidelity test's).
//   - the rescue's counter: on the scored cell band 2 is rescued once (the
//     rescue counted, its iterations counted, the most on one sample equal to them, within its cap,
//     and the reduced solve in the histogram's cap bin), and the result equals the lab's
//     within decision 2;
//   - the rescue's start: from the committed state, not the capped reduced solve's last iterate
//     (one rescue iteration equals realtimeJointRescue's own from the committed state); a start
//     whose string recovery is not finite ends the rescue as nonFiniteIterate after 0 iterations;
//   - decision 7 when both fail: with the rescue's cap at 1, the scored cell's band 2 records
//     notConverged by value at sample 8 and every output after is NaN.
// Omits: the cost (the benchmark), the comparison set (the fidelity test).
// Reference: core/primitives/a-type-encoder/realtime-joint-rescue.h, realtime-band-compressor.h,
//   realtime-detector-newton.h.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/encoder.h"
#include "primitives/a-type-encoder/realtime-encoder.h"
#include "primitives/a-type-encoder/realtime-joint-rescue.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
using F = lab::DetectorLayout<lab::DriveNode::splitter>;

constexpr double kPi = 3.14159265358979323846;
constexpr double kBound = 8.7e-4;

const lab::LimiterTables& sharedLimiterTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

const eng::StringTables& sharedStringTables() {
    static const eng::StringTables tables = [] {
        eng::StringTables t;
        t.build();
        return t;
    }();
    return tables;
}

struct Onset {
    double rateHz;
    bool studio;
    double frequencyHz;
    double levelDbv;
};

std::array<bool, 4> bandsOf(const Onset& o) {
    return o.studio ? std::array<bool, 4>{false, false, true, true} : std::array<bool, 4>{true, true, true, true};
}

double input(const Onset& o, long n) {
    return std::sqrt(2.0) * std::pow(10.0, o.levelDbv / 20.0) * std::sin(2.0 * kPi * o.frequencyHz * static_cast<double>(n) / o.rateHz);
}

std::string nameOf(const Onset& o) {
    return std::to_string(o.rateHz) + " Hz rate, " + (o.studio ? "studio" : "stock") + " " + std::to_string(o.frequencyHz) + " Hz " +
           std::to_string(o.levelDbv) + " dBV";
}

// The scored cell: C3 stock 15 kHz −17 dBV at 48 kHz (Task 9's stop).
constexpr Onset kScoredCell{48000.0, false, 15000.0, -17.0};

// The scored cell and six more across the rates, bands and configurations (the cases a measured start
// rule left at the cap; scratch, 2026-12-16).
const std::vector<Onset>& representativeOnsets() {
    static const std::vector<Onset> v{
        kScoredCell,
        {44100.0, false, 11500.0, -24.5},  // band 3
        {44100.0, false, 15000.0, -10.5},  // band 3
        {48000.0, false, 10500.0, -11.0},  // band 2
        {48000.0, true, 19000.0, -29.0},   // band 3
        {96000.0, false, 12500.0, -16.5},  // band 3
        {96000.0, true, 17000.0, -20.0},   // band 4
    };
    return v;
}

// Every failure of the neighbourhood scan before the fix (85; plan Task 9's diagnosis), from
// tests/fixtures/a-type-encoder/realtime-neighbourhood-failures.inc.
const std::vector<Onset>& neighbourhoodFailures() {
    static const std::vector<Onset> v{
#include "fixtures/a-type-encoder/realtime-neighbourhood-failures.inc"
    };
    return v;
}

struct Run {
    lab::EncoderStatus status{};
    std::array<std::vector<double>, 3> taps;
    std::int64_t rescues = 0;
};

Run runEngine(const Onset& o, eng::RealtimeEnginePath path, const eng::RealtimeNewtonOptions& options = {}) {
    eng::RealtimeEncoder enc;
    enc.prepare(o.rateHz, bandsOf(o), sharedLimiterTables(), sharedStringTables(), options, path);
    Run r;
    const long count = std::lround(0.1 * o.rateHz);
    for (long n = 0; n < count; ++n) {
        const lab::EncoderTaps t = enc.processSample(input(o, n));
        r.taps[0].push_back(t.tp33);
        r.taps[1].push_back(t.pin8);
        r.taps[2].push_back(t.pin4);
    }
    r.status = enc.status();
    for (int b = 1; b <= 4; ++b)
        if (bandsOf(o)[static_cast<std::size_t>(b - 1)]) r.rescues += enc.compressor(b).stats().rescues;
    return r;
}

Run runLab(const Onset& o) {
    lab::Encoder enc;
    enc.prepare(o.rateHz, bandsOf(o), sharedLimiterTables(), eng::kReferenceSolverTolerances);
    Run r;
    const long count = std::lround(0.1 * o.rateHz);
    for (long n = 0; n < count; ++n) {
        const lab::EncoderTaps t = enc.processSample(input(o, n));
        r.taps[0].push_back(t.tp33);
        r.taps[1].push_back(t.pin8);
        r.taps[2].push_back(t.pin4);
    }
    r.status = enc.status();
    return r;
}

double epsilonOf(const std::vector<double>& a, const std::vector<double>& ref) {
    if (a.size() != ref.size()) return INFINITY;
    double peak = 0.0, worst = 0.0;
    for (std::size_t n = 0; n < ref.size(); ++n) {
        const double d = std::fabs(a[n] - ref[n]);
        if (!std::isfinite(d)) return INFINITY;
        peak = std::fmax(peak, std::fabs(ref[n]));
        worst = std::fmax(worst, d);
    }
    return peak > 0.0 ? worst / peak : (worst == 0.0 ? 0.0 : INFINITY);
}

void checkAgainstLab(const Onset& o, eng::RealtimeEnginePath path) {
    CAPTURE(nameOf(o));
    const Run e = runEngine(o, path);
    const lab::SolveStatus& s = e.status.first;
    CHECK_MESSAGE(e.status.ok(), "band " << s.band << " " << std::string(eng::solveFailureName(s.failure)) << " at sample "
                                         << s.sampleIndex);
    const Run l = runLab(o);
    REQUIRE(l.status.ok());
    for (std::size_t c = 0; c < 3; ++c) {
        CAPTURE(c);
        CHECK(epsilonOf(e.taps[c], l.taps[c]) <= kBound);
    }
}

// A drive law with a large slope, for the Jacobian test.
struct SyntheticDrive {
    eng::DriveSample operator()(double line) const noexcept {
        return eng::DriveSample{0.8 + 2.5 * std::tanh(4.0 * (line - 3.4)), 10.0 / std::pow(std::cosh(4.0 * (line - 3.4)), 2.0)};
    }
};

}  // namespace

TEST_SUITE("a-type-encoder real-time rescue") {

TEST_CASE("the joint rows' Jacobian matches central finite differences, the drive's slope in the line column") {
    // A mid-transient committed state of band 2: the scored cell's input to sample 7.
    eng::RealtimeEncoder enc;
    enc.prepare(kScoredCell.rateHz, bandsOf(kScoredCell), sharedLimiterTables(), sharedStringTables(), eng::RealtimeNewtonOptions{},
                eng::RealtimeEnginePath::scalar);
    for (long n = 0; n < 8; ++n) enc.processSample(input(kScoredCell, n));
    REQUIRE(enc.status().ok());
    const eng::RealtimeDetectorCore& core = enc.compressor(2).core();
    std::array<double, F::size> x{};
    REQUIRE(eng::fullUnknownsFromReduced(core.elements(), core.committed(), x));
    // Move the line into the synthetic law's steep part and the rectifier off its solution.
    x[F::line] = 3.45;
    x[F::d1] += 0.05;
    SyntheticDrive drive;
    lab::Workspace<lab::DriveNode::splitter> ws{};
    eng::evaluateJointSystem(ws, core.elements(), core.mode(), drive, x.data());
    const std::array<double, F::size * F::size> jac = ws.jac;
    for (int c = 0; c < F::size; ++c) {
        const double h = 1e-7 * (1.0 + std::fabs(x[static_cast<std::size_t>(c)]));
        std::array<double, F::size> xp = x, xm = x;
        xp[static_cast<std::size_t>(c)] += h;
        xm[static_cast<std::size_t>(c)] -= h;
        eng::evaluateJointSystem(ws, core.elements(), core.mode(), drive, xp.data());
        const std::array<double, F::size> fp = ws.f;
        eng::evaluateJointSystem(ws, core.elements(), core.mode(), drive, xm.data());
        const std::array<double, F::size> fm = ws.f;
        for (int r = 0; r < F::size; ++r) {
            CAPTURE(r);
            CAPTURE(c);
            const double fd = (fp[static_cast<std::size_t>(r)] - fm[static_cast<std::size_t>(r)]) / (2.0 * h);
            const double an = jac[static_cast<std::size_t>(r * F::size + c)];
            CHECK(std::fabs(fd - an) <= 1e-6 * std::fmax(std::fabs(an), std::fabs(fd)) + 1e-9);
        }
    }
    // The line column of the anode rows carries the drive's slope (here 10/cosh² at 3.45, large).
    eng::evaluateJointSystem(ws, core.elements(), core.mode(), drive, x.data());
    const double slope = drive(x[F::line]).slope;
    CHECK(slope > 5.0);
    CHECK(ws.jac[F::anode1 * F::size + F::line] != 0.0);
}

TEST_CASE("the full unknowns from the reduced solution satisfy the lab's string rows") {
    eng::RealtimeEncoder enc;
    enc.prepare(kScoredCell.rateHz, bandsOf(kScoredCell), sharedLimiterTables(), sharedStringTables(), eng::RealtimeNewtonOptions{},
                eng::RealtimeEnginePath::scalar);
    for (long n = 0; n < 200; ++n) {
        enc.processSample(input(kScoredCell, n));
        REQUIRE(enc.status().ok());
        for (int b = 1; b <= 4; ++b) {
            const eng::RealtimeDetectorCore& core = enc.compressor(b).core();
            std::array<double, F::size> x{};
            REQUIRE(eng::fullUnknownsFromReduced(core.elements(), core.committed(), x));
            for (int i = 0; i < 6; ++i) CHECK(x[static_cast<std::size_t>(i)] == core.committed().node[static_cast<std::size_t>(i)]);
            CHECK(x[F::d1] == core.committed().junction[0]);
            CHECK(x[F::d2] == core.committed().junction[1]);
            CHECK(x[F::vbe] == core.committed().junction[2]);
            lab::Workspace<lab::DriveNode::splitter> ws{};
            eng::evaluateInto<lab::DriveNode::splitter>(ws, core.elements(), core.mode(), 0.0, x.data(), false);
            for (int r : {F::vj, F::a1, F::a2, F::r}) {
                CAPTURE(b);
                CAPTURE(r);
                CHECK(std::fabs(ws.f[static_cast<std::size_t>(r)]) <= 1e-12);
            }
        }
    }
}

TEST_CASE("the rescue counts each rescued sample and matches the lab on the scored cell") {
    eng::RealtimeNewtonOptions options;
    const Run e = runEngine(kScoredCell, eng::RealtimeEnginePath::scalar, options);
    REQUIRE(e.status.ok());
    CHECK(e.rescues >= 1);
    eng::RealtimeEncoder enc;
    enc.prepare(kScoredCell.rateHz, bandsOf(kScoredCell), sharedLimiterTables(), sharedStringTables(), options,
                eng::RealtimeEnginePath::scalar);
    for (long n = 0; n < 9; ++n) enc.processSample(input(kScoredCell, n));
    const eng::RealtimeLoopStats& s = enc.compressor(2).stats();
    CHECK(s.rescues == 1);
    CHECK(s.rescueIterations >= 1);
    CHECK(s.maxRescueIterations == s.rescueIterations);  // one rescue: its iterations are the most
    CHECK(s.maxRescueIterations <= eng::kRealtimeRescueIterations);
    // The rescued sample's reduced solve is counted in the histogram at its cap (100).
    CHECK(s.iterationHistogram[eng::RealtimeLoopStats::kHistogramTop] == 1);
    const Run l = runLab(kScoredCell);
    for (std::size_t c = 0; c < 3; ++c) CHECK(epsilonOf(e.taps[c], l.taps[c]) <= kBound);
}

TEST_CASE("the rescue starts from the committed state, not the capped solve's last iterate") {
    // Band 2's core alone under the synthetic law: three samples committed (out of rest), then a
    // reduced solve capped at 1 that moves the iterate, then a rescue of one iteration. Expected:
    // one joint iteration from the committed state, by realtimeJointRescue itself.
    eng::RealtimeNewtonOptions options;
    options.maxIterations = 1;
    options.rescueMaxIterations = 1;
    eng::RealtimeDetectorCore core;
    core.prepare(2, kScoredCell.rateHz, sharedStringTables(), options);
    SyntheticDrive drive;
    const eng::LineCorners corners{};
    for (int n = 0; n < 3; ++n) {
        core.solve(drive, corners);
        core.commit(drive(core.solvedLine()).drive);
    }
    eng::RealtimeUnknowns expected = core.committed();
    const lab::StepMode mode = core.mode();
    core.solve(drive, corners);
    REQUIRE(core.solvedLine() != core.committed().node[eng::RealtimeLayout::line]);  // the capped solve moved the iterate
    const eng::RealtimeNewtonOutcome got = core.rescue(drive);
    eng::RealtimeRescueWorkspace w;
    const eng::RealtimeNewtonOutcome want =
        eng::realtimeJointRescue(w, core.elements(), mode, drive, expected, options.stepToleranceV, 1);
    CHECK(got.iterations == want.iterations);
    CHECK(got.iterations == 1);
    CHECK(core.solvedLine() == expected.node[eng::RealtimeLayout::line]);
}

TEST_CASE("the rescue's start recovery failing ends it as nonFiniteIterate after 0 iterations") {
    eng::RealtimeEncoder enc;
    enc.prepare(kScoredCell.rateHz, bandsOf(kScoredCell), sharedLimiterTables(), sharedStringTables(), eng::RealtimeNewtonOptions{},
                eng::RealtimeEnginePath::scalar);
    for (long n = 0; n < 8; ++n) enc.processSample(input(kScoredCell, n));
    REQUIRE(enc.status().ok());
    const eng::RealtimeDetectorCore& core = enc.compressor(2).core();
    eng::RealtimeUnknowns x = core.committed();
    x.node[eng::RealtimeLayout::tp65] = std::numeric_limits<double>::quiet_NaN();  // the attack and release strings' recovery
    SyntheticDrive drive;
    eng::RealtimeRescueWorkspace w;
    const eng::RealtimeNewtonOutcome out = eng::realtimeJointRescue(w, core.elements(), core.mode(), drive, x, 1e-7);
    CHECK(out.result == eng::RealtimeNewtonResult::nonFiniteIterate);
    CHECK(out.iterations == 0);
}

TEST_CASE("decision 7 when both fail: the rescue's cap at 1 records notConverged by value, NaN after") {
    eng::RealtimeNewtonOptions options;
    options.rescueMaxIterations = 1;
    const Run e = runEngine(kScoredCell, eng::RealtimeEnginePath::scalar, options);
    const lab::SolveStatus& s = e.status.first;
    CHECK(s.failure == lab::SolveFailure::notConverged);
    CHECK(s.band == 2);
    CHECK(s.sampleIndex == 8);
    CHECK(s.newtonIterations == 1);
    CHECK(s.rescueSystem);  // the iterations (and a pivot column) are the 13-unknown system's
    for (std::size_t n = 8; n < e.taps[2].size(); ++n) CHECK(std::isnan(e.taps[2][n]));
    for (std::size_t n = 0; n < 8; ++n) CHECK(std::isfinite(e.taps[2][n]));
}

TEST_CASE("the representative onsets run ok and match the lab, scalar path") {
    for (const Onset& o : representativeOnsets()) checkAgainstLab(o, eng::RealtimeEnginePath::scalar);
}

TEST_CASE("the representative onsets run ok and match the lab, vector path") {
    if (!eng::vectorPathAvailable()) {
        MESSAGE("the vector path is not available on this machine: skipped");
        return;
    }
    for (const Onset& o : representativeOnsets()) checkAgainstLab(o, eng::RealtimeEnginePath::vector);
}

TEST_CASE("every neighbourhood failure runs ok and matches the lab, both paths" * doctest::skip()) {
    for (const Onset& o : neighbourhoodFailures()) {
        checkAgainstLab(o, eng::RealtimeEnginePath::scalar);
        if (eng::vectorPathAvailable()) checkAgainstLab(o, eng::RealtimeEnginePath::vector);
    }
}

}  // TEST_SUITE
