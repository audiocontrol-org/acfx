// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// realtime-detector-core.h: the reduced detector as the real-time band compressor's core (split
// from realtime-band-compressor.h, review of the core effect plan's Task 3, 2026-12-17; plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 4).
//
// Models:
//   - RealtimeDetectorCore: the reduced detector (realtime-detector-newton.h) from the band's
//     lab rest, at the sample rate's companions; solve() runs Newton from the last committed
//     solution; commit() advances the companions with the drive at the solved line.
//   - The timing factor (core effect design decision 7): Cn06 and Cn10's companions rescaled
//     between samples (setTimingFactor).
// Omits: the loop law (realtime-band-compressor.h).
// Real-time: prepare() throws (string tables not built, a rate not positive and finite); every
//   other member allocates, locks and throws nothing.
// Reference: realtime-detector-newton.h, realtime-joint-rescue.h, detector-rest.h.

#include "primitives/a-type-encoder/realtime-detector-newton.h"
#include "primitives/a-type-encoder/realtime-joint-rescue.h"
#include "primitives/a-type-encoder/solve-status.h"
#include "primitives/a-type-encoder/subnormal-flush.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace acfx::a_type_encoder {

// The reduced detector as the compressor's core (header).
class RealtimeDetectorCore {
public:
    void prepare(int band, double sampleRateHz, const StringTables& tables, const RealtimeNewtonOptions& options) {
        tables_ = nullptr;
        if (!tables.built()) {
            throw std::invalid_argument("a-type encoder real-time detector: band " + std::to_string(band) +
                                        " prepared with string tables not built");
        }
        if (!(sampleRateHz > 0.0) || !std::isfinite(sampleRateHz)) {
            throw std::invalid_argument("a-type encoder real-time detector: sample rate " + std::to_string(sampleRateHz) +
                                        " Hz is not positive and finite");
        }
        e_ = detectorElementsForBand(band);
        rest_ = solveDetectorRest<DriveNode::splitter>(e_, kReferenceSolverTolerances);
        mode_ = realtimeRestStepMode(e_, rest_, sampleRateHz);
        h_ = 1.0 / sampleRateHz;
        x_ = realtimeUnknownsFromRest(rest_);
        trial_ = x_;
        options_ = options;
        stats_ = StringTableStats{};
        tables_ = &tables;
    }

    // Newton from the committed solution under the drive law (see realtimeNewtonSolve).
    template <class DriveLaw>
    RealtimeNewtonOutcome solve(DriveLaw& drive, const LineCorners& corners) noexcept {
        trial_ = x_;
        return realtimeNewtonSolve(system_, e_, *tables_, stats_, mode_, drive, trial_, options_, corners);
    }

    // The rescue (realtime-joint-rescue.h) from the committed solution under the drive law; its
    // result is this core's last solve.
    template <class DriveLaw>
    RealtimeNewtonOutcome rescue(DriveLaw& drive) noexcept {
        trial_ = x_;
        return realtimeJointRescue(rescue_, e_, mode_, drive, trial_, options_.stepToleranceV, options_.rescueMaxIterations);
    }

    // The last solve's line (absolute volts).
    double solvedLine() const noexcept { return trial_.node[RealtimeLayout::line]; }

    // Commits the last solve with the drive at its line.
    void commit(double drive) noexcept {
        x_ = trial_;
        mode_ = commitRealtimeStep(mode_, e_, x_, drive);
    }

    // The timing factor t (core effect design decision 7): the smoothing capacitors Cn06 and Cn10
    // (the integrator and the pre-integrator, whose time constants make the attack and release,
    // detector.md) become C·t, so each companion's k = h/(2·C·t), as realtimeRestStepMode forms it
    // at t = 1. The capacitors' voltages and currents carry over; the coupling capacitors (Cn08,
    // Cn09) are untouched. The caller keeps t in its domain.
    void setTimingFactor(double t) noexcept {
        mode_.c06.k = h_ / (2.0 * (e_.c06 * t));
        mode_.c10.k = h_ / (2.0 * (e_.c10 * t));
    }

    double restLine() const noexcept { return rest_.line; }
    // The committed line relative to its rest.
    double line() const noexcept { return x_.node[RealtimeLayout::line] - rest_.line; }
    DetectorSample sample() const noexcept {
        using L = RealtimeLayout;
        return DetectorSample{x_.node[L::tp67] - rest_.tp67, x_.node[L::tp66] - rest_.tp66, x_.node[L::tp65] - rest_.tp65,
                              x_.node[L::line] - rest_.line};
    }
    const StringTableStats& tableStats() const noexcept { return stats_; }

    // For the four-lane solve (realtime-vector-newton.h): the band's elements, its step mode, the
    // committed solution and the options read; the stats it counts into; and its final iterate
    // set as this core's last solve.
    const DetectorElements& elements() const noexcept { return e_; }
    const StepMode& mode() const noexcept { return mode_; }
    const RealtimeUnknowns& committed() const noexcept { return x_; }
    const RealtimeNewtonOptions& options() const noexcept { return options_; }
    // The committed state's subnormal values to zero (subnormal-flush.h): the unknowns and the
    // capacitors' companions (the trial is rebuilt from the committed state at each solve).
    void flushSubnormalState() noexcept {
        flushSubnormals(x_.node);
        flushSubnormals(x_.junction);
        for (Companion* c : {&mode_.c08, &mode_.c09, &mode_.c10, &mode_.c06}) {
            flushSubnormal(c->v);
            flushSubnormal(c->i);
        }
    }
    // Every committed state value, read-only (the tests' check of the flush).
    template <class F>
    void visitState(F&& f) const {
        for (double v : x_.node) f(v);
        for (double v : x_.junction) f(v);
        for (const Companion* c : {&mode_.c08, &mode_.c09, &mode_.c10, &mode_.c06}) {
            f(c->v);
            f(c->i);
        }
    }
    StringTableStats& countingStats() noexcept { return stats_; }
    void setSolved(const RealtimeUnknowns& trial) noexcept { trial_ = trial; }

private:
    DetectorElements e_{};
    DetectorRest<DriveNode::splitter> rest_{};
    StepMode mode_{};
    RealtimeUnknowns x_{};
    RealtimeUnknowns trial_{};
    double h_ = 0.0;
    RealtimeSystem system_{};
    RealtimeRescueWorkspace rescue_{};
    RealtimeNewtonOptions options_{};
    StringTableStats stats_{};
    const StringTables* tables_ = nullptr;
};

}  // namespace acfx::a_type_encoder
