// FROZEN COPY of core/labs/a-type-encoder/detector-rest.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// detector-rest.h: the A-type encoder lab's detector rest, its DC operating point at zero drive
// with every capacitor open, per band and drive.
//
// Models (tools/a-type-encoder-research/src/detector-rest.ts detectorRest, detectorRestFor):
//   Newton (detector-newton.h) in "rest" mode from the reference's fixed start: anodes at the
//   3.8 V rail, tp67 at 3.4 V, tp66 = tp67 (or the imposed tp66), tp65 = tp66 − 0.55 V,
//   line = tp65 − 0.05 V, d1 = d2 = 3.8 V − tp67, vj = (tp67 − tp66)/2, vbe = tp66 − tp65,
//   a1 = a2 = (tp65 − line)/2, r = line − tp65; then the residual check (detector-system.h). The
//   rest reports the absolute node volts, d₀ = tp65 − line, Vbe0 = tp66 − tp65, Qn09's I_E0 and
//   I_B0 at Vbe0, the largest |KCL residual|, the check and the solution x (the step's start).
//   The tp66 drive's rest imposes the splitter rest's tp66 of the same band, as detectorRestFor.
// Omits: the anode drops and branch currents the reference also reports (not read by the lab);
//   the PWL region search. The anodes and tp67 are absent under the tp66 drive: quiet NaN there
//   (the reference's null).
// Runs in prepare(), not in the audio path: on failure it throws std::runtime_error naming the band,
//   the drive and the failure (the Newton outcome, or each residual against its limit), and never
//   returns a fabricated rest.

#include "core/frozen/a-type-encoder-engine-dec968a/detector-newton.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

template <DriveNode D>
struct DetectorRest {
    int band;
    double anode1, anode2, tp67, tp66, tp65, line;  // absolute volts; NaN where absent
    double d0, iE0, iB0, vbe0;
    double maxKclResidualA;
    ResidualCheck check;
    NewtonOutcome newton;
    std::array<double, DetectorLayout<D>::size> x;
};

namespace detector_rest_detail {

inline const char* driveName(DriveNode d) {
    return d == DriveNode::splitter ? "splitter" : "tp66";
}

inline const char* resultName(NewtonResult r) {
    switch (r) {
        case NewtonResult::converged:
            return "converged";
        case NewtonResult::notConverged:
            return "not converged";
        case NewtonResult::singular:
            return "singular Jacobian";
        case NewtonResult::nonFinite:
            return "non-finite iterate";
    }
    return "unknown outcome";
}

template <std::size_t K>
std::string listOf(const std::array<double, K>& v) {
    std::ostringstream out;
    out.precision(17);
    for (std::size_t i = 0; i < K; ++i) {
        out << (i == 0 ? "" : ", ") << v[i];
    }
    return out.str();
}

template <DriveNode D>
void putStart(std::array<double, DetectorLayout<D>::size>& x, const DetectorElements& e, double tp66) {
    using L = DetectorLayout<D>;
    const double p = 3.4;
    const double q = tp66;
    const double t = q - 0.55;
    const double l = t - 0.05;
    if constexpr (D == DriveNode::splitter) {
        x[L::anode1] = e.rail38;
        x[L::anode2] = e.rail38;
        x[L::tp67] = p;
        x[L::tp66] = q;
        x[L::d1] = e.rail38 - p;
        x[L::d2] = e.rail38 - p;
        x[L::vj] = 0.5 * (p - q);
    }
    x[L::tp65] = t;
    x[L::line] = l;
    x[L::vbe] = q - t;
    x[L::a1] = 0.5 * (t - l);
    x[L::a2] = 0.5 * (t - l);
    x[L::r] = l - t;
}

template <DriveNode D>
DetectorRest<D> solveRestAt(const DetectorElements& e, const SolverTolerances& tolerances, double imposedTp66) {
    using L = DetectorLayout<D>;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double drive = D == DriveNode::splitter ? 0.0 : imposedTp66;
    DetectorRest<D> rest{};
    rest.band = e.band;
    putStart<D>(rest.x, e, D == DriveNode::splitter ? 3.4 : imposedTp66);
    Workspace<D> ws{};
    const StepMode mode{true, {}, {}, {}, {}};
    rest.newton = newtonSolve<D>(ws, e, mode, drive, rest.x, tolerances);
    const std::string where =
        "a-type encoder detector rest (band " + std::to_string(e.band) + ", drive " + driveName(D) + ")";
    if (rest.newton.result != NewtonResult::converged) {
        throw std::runtime_error(where + ": Newton " + resultName(rest.newton.result) + " after " +
                                 std::to_string(rest.newton.iterations) + " iterations" +
                                 (rest.newton.result == NewtonResult::singular
                                      ? " (pivot column " + std::to_string(rest.newton.column) + ")"
                                      : std::string()) +
                                 "; last iterate [" + listOf(rest.x) + "]");
    }
    rest.check = checkSolution<D>(ws, e, mode, drive, rest.x.data());
    if (!rest.check.within()) {
        throw std::runtime_error(where + ": KCL residuals [" + listOf(rest.check.kclA) + "] A against limits [" +
                                 listOf(rest.check.kclLimitA) + "] A");
    }
    rest.maxKclResidualA = 0.0;
    for (std::size_t k = 0; k < rest.check.kclA.size(); ++k) {
        if (!std::isnan(rest.check.kclA[k])) {
            rest.maxKclResidualA = std::max(rest.maxKclResidualA, std::fabs(rest.check.kclA[k]));
        }
    }
    const auto at = [&](int i) { return i == kAbsent ? nan : rest.x[i]; };
    rest.anode1 = at(L::anode1);
    rest.anode2 = at(L::anode2);
    rest.tp67 = at(L::tp67);
    rest.tp66 = D == DriveNode::splitter ? at(L::tp66) : imposedTp66;
    rest.tp65 = rest.x[L::tp65];
    rest.line = rest.x[L::line];
    rest.d0 = rest.tp65 - rest.line;
    rest.vbe0 = rest.tp66 - rest.tp65;
    const BjtSample qn = e.qn09.evaluate(rest.vbe0);
    rest.iE0 = qn.iE;
    rest.iB0 = qn.iB;
    return rest;
}

}  // namespace detector_rest_detail

// The detector's own rest for this drive (header); throws naming band, drive and failure.
template <DriveNode D>
DetectorRest<D> solveDetectorRest(const DetectorElements& e, const SolverTolerances& tolerances) {
    if constexpr (D == DriveNode::splitter) {
        return detector_rest_detail::solveRestAt<D>(e, tolerances, 0.0);
    } else {
        const DetectorRest<DriveNode::splitter> splitter =
            detector_rest_detail::solveRestAt<DriveNode::splitter>(e, tolerances, 0.0);
        return detector_rest_detail::solveRestAt<D>(e, tolerances, splitter.tp66);
    }
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a
