// a-type-encoder-harness.cpp
// Host-only lab harness: never included by portable code.
//
// Runs the A-type encoder lab outside the test framework (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 16), as a readable check
// that the lab builds and runs on its own:
//   - each band's detector rest (splitter drive): the six node voltages, d0, Qn09's Vbe0, I_E0 and
//     I_B0, the largest KCL residual and the Newton iterations;
//   - each band compressor on a −30 dBV 1 kHz burst at 48 kHz (1440 samples on, 1440 off, the
//     reference fixture's burst shape): the control voltage's minimum, maximum and final value,
//     and the loop's evaluations per sample.
// It exits non-zero on any failure: a rest that throws (detector-rest.h refuses a failed solve),
// a compressor status that is not clear, or a non-finite output.
// Omits: the equivalence with the TypeScript reference, the allocation check and the cost (the
//   tests in tests/core/a-type-encoder-*-test.cpp); the whole encoder (the tests drive it).
//
// Include root: core/ (see the acfx_lab_a_type_encoder_harness CMake target, built with
// -ffp-contract=off as the lab's tests are, decision 3). Compile with -std=c++20.

#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "labs/a-type-encoder/band-compressor.h"
#include "labs/a-type-encoder/detector-circuit.h"
#include "primitives/a-type-encoder/detector-rest.h"
#include "primitives/a-type-encoder/limiter-tables.h"

#include <cmath>
#include <cstdio>
#include <exception>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;

constexpr double kRateHz = 48000.0;
constexpr int kOnSamples = 1440;
constexpr int kOffSamples = 1440;
constexpr double kPi = 3.14159265358979323846;

bool printRest(int band) {
    try {
        const lab::DetectorRest<lab::DriveNode::splitter> r =
            lab::solveDetectorRest<lab::DriveNode::splitter>(lab::detectorElementsForBand(band), eng::kReferenceSolverTolerances);
        std::printf("  band %d  anode1 %.9f  anode2 %.9f  tp67 %.9f  tp66 %.9f  tp65 %.9f  line %.9f V\n", band, r.anode1,
                    r.anode2, r.tp67, r.tp66, r.tp65, r.line);
        std::printf("          d0 %.9f V  Vbe0 %.9f V  I_E0 %.6e A  I_B0 %.6e A  KCL residual %.3e A  Newton %d iterations\n",
                    r.d0, r.vbe0, r.iE0, r.iB0, r.maxKclResidualA, r.newton.iterations);
        return true;
    } catch (const std::exception& e) {
        std::printf("  band %d  FAIL: %s\n", band, e.what());
        return false;
    }
}

bool runBurst(int band, const lab::LimiterTables& tables) {
    lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
    comp.prepare(band, kRateHz, tables, eng::kReferenceSolverTolerances);
    const double peak = std::sqrt(2.0) * std::pow(10.0, -30.0 / 20.0);
    double least = HUGE_VAL, most = -HUGE_VAL, last = 0.0;
    bool finite = true;
    for (int n = 0; n < kOnSamples + kOffSamples; ++n) {
        const double x = n < kOnSamples ? peak * std::sin(2.0 * kPi * 1000.0 * n / kRateHz) : 0.0;
        const double y = comp.step(x);
        last = comp.controlVolts();
        finite = finite && std::isfinite(y) && std::isfinite(last);
        least = last < least ? last : least;
        most = last > most ? last : most;
    }
    const lab::SolveStatus& s = comp.status();
    const bool ok = s.ok() && finite;
    const lab::LoopStats& st = comp.stats();
    std::printf("  band %d  baseline %.9f V  control min %.9f  max %.9f  final %.9f V  evaluations/sample %.2f (max %d)  %s\n",
                band, lab::generated::kBandParameters[band - 1].baselineControlV, least, most, last,
                static_cast<double>(st.totalEvaluations) / static_cast<double>(st.samples), st.maxEvaluations,
                ok ? "ok" : (finite ? "FAIL: status set" : "FAIL: non-finite output"));
    return ok;
}

}  // namespace

int main() {
    bool allPassed = true;
    std::puts("Detector rests (splitter drive):");
    for (int band = 1; band <= 4; ++band) allPassed = printRest(band) && allPassed;

    std::puts("\nBand compressors, -30 dBV 1 kHz burst at 48 kHz (1440 samples on, 1440 off):");
    try {
        lab::LimiterTables tables;
        tables.build();
        for (int band = 1; band <= 4; ++band) allPassed = runBurst(band, tables) && allPassed;
    } catch (const std::exception& e) {
        std::printf("  FAIL: %s\n", e.what());
        allPassed = false;
    }

    std::puts(allPassed ? "\na-type-encoder-harness: ALL CHECKS PASSED" : "\na-type-encoder-harness: FAILURES DETECTED");
    return allPassed ? 0 : 1;
}
