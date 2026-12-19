// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// realtime-band-compressor.h: one band compressor of the real-time engine, the loop's line solved
// jointly with the reduced detector, one Newton solve per sample (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 4; design
// docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md §4).
//
// Models:
//   - The loop law, the lab compressor's φ (band-compressor.h phi) as a law of the absolute line
//     l: c = l − l_rest; u = attenuatorFactor(baseline + c)·x; y = clip(g0·makeupTrial(u));
//     D(l) = driveGain·(w_in·x + w_out·y), driveGain = amplifierGain·gainCorrection. Its slope
//     D'(l) = driveGain·w_out·clip'(s)·g0·b0·x·A'(baseline + c) (s the clipper's input, b0 the
//     make-up section's direct gain), from the gain stage's slopes (RealtimeGainStage). The slope
//     only steers Newton: the solution is the root of the rows with the exact D.
//   - RealtimeGainStage (realtime-gain-stage.h): the lab's GainStage with the slopes, the limiter
//     extension and the attenuator's corners; RealtimeDetectorCore (realtime-detector-core.h):
//     the reduced detector, with the timing factor.
//   - step(x): the joint solve (iterates under clipIterate, snapped at the corners); on success the companions committed with D at the solution, the
//     make-up state advanced with u there (makeupAccept), y returned. controlVolts() =
//     baselineControlV + (l − l_rest); lastSample() the nodes relative to the lab's rest (tp67,
//     tp66, tp65, line), as the lab's DetectorSample.
//   - The rescue (operator, 2026-12-16; design §4b): when the reduced solve reaches its cap, the
//     sample is re-solved from the committed solution by the full joint system
//     (realtime-joint-rescue.h, the core's rescue()), in finishStep, so the vector path's lanes
//     take it too (in scalar code, after vzeroupper); its outcome decides the sample. Counted:
//     rescues, the rescue's iterations and its most on one sample. Its cap may be lowered (tests),
//     not raised above kRealtimeRescueIterations, which bounds the stated worst case (prepare refuses).
//   - Stats per sample: the reduced solve's Newton iterations (a histogram, the last bin counting 100 and over),
//     the limited iterations (trust region, corner snap or junction limit), the snapped
//     iterations, the iterate limiter evaluations beyond the table (the extension), the largest
//     converged |limiter drive|, and the string evaluations beyond
//     the tables (decision 5's exact law), the non-finite inputs and the non-finite exact laws, from
//     the core.
// Decision 7 (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md), as the lab's
//   compressor: the first failure is recorded by value (band, sample index, and the Newton's
//   iterations; the pivot's column for a singular pivot; value = the limiter drive, or the input x
//   for a solve failure). After a rescue the failure is the rescue's (its iterations, its pivot):
//   the reduced solve at its cap and a rescue that fails too; the record's rescueSystem is then
//   true, and its iterations and pivot column are the 13-unknown system's (DetectorLayout<splitter>),
//   otherwise the reduced 6×6 solve's (RealtimeLayout). A converged limiter drive beyond the table is limiterDriveBeyondTable
//   (operator, 2026-12-16: judged on the converged drive, where the lab records it at any trial);
//   iterationCap is notConverged, singularPivot and nonFiniteIterate their own (a NaN input gives
//   a NaN drive at the first iterate: nonFiniteIterate). From then on step() solves nothing and returns quiet NaN, and
//   controlVolts() and lastSample() are quiet NaN.
// The Core and Gain parameters are test seams (defaults RealtimeDetectorCore, RealtimeGainStage):
//   the tests close the joint solve over a linear detector and gain stage whose fixed point has a
//   closed form, as the lab's compressor test does.
// Omits: the lab's bracket and Illinois loop (replaced by the joint solve), WARM and the residual
//   check; the sample's mix and drive fields.
// Real-time: prepare() throws (a band outside 1-4, a rate the gain stage refuses, tables not
//   built, options out of range), leaving the compressor notPrepared until a prepare completes;
//   step() and the accessors allocate, lock and throw nothing. The tables are read by reference
//   and must outlive the compressor.
// Reference: band-compressor.h, realtime-gain-stage.h, realtime-detector-core.h.

#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "primitives/a-type-encoder/solve-status.h"
#include "primitives/a-type-encoder/realtime-detector-core.h"
#include "primitives/a-type-encoder/realtime-gain-stage.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace acfx::a_type_encoder {

// Per-sample solve counts (header). iterationHistogram[k]: samples solved in k iterations (the
// last bin: kHistogramTop and over).
struct RealtimeLoopStats {
    static constexpr int kHistogramTop = 100;
    std::array<std::int64_t, kHistogramTop + 1> iterationHistogram{};
    int maxIterations = 0;
    std::int64_t totalIterations = 0;
    std::int64_t limitedIterations = 0;
    std::int64_t snappedIterations = 0;
    std::int64_t samples = 0;
    // The rescue (design §4b): samples rescued (the reduced solve at its cap), the rescue's
    // iterations over them, and its most on one sample. A rescue that fails is counted too.
    std::int64_t rescues = 0;
    std::int64_t rescueIterations = 0;
    int maxRescueIterations = 0;
    long extendedLimiterEvaluations = 0;
    double largestConvergedLimiterDrive = 0.0;
    long outOfTableEvaluations = 0;
    long nonFiniteTableEvaluations = 0;
    long nonFiniteLawEvaluations = 0;
};

template <class Core = RealtimeDetectorCore, class Gain = RealtimeGainStage>
class RealtimeBandCompressor {
public:
    void prepare(int band, double sampleRateHz, const LimiterTables& limiterTables, const StringTables& stringTables,
                 const RealtimeNewtonOptions& options = RealtimeNewtonOptions{}) {
        status_ = SolveStatus{SolveFailure::notPrepared, band, 0, 0, -1, ResidualCheck{}, 0.0};
        if (!(options.stepToleranceV > 0.0) || !std::isfinite(options.stepToleranceV) || options.maxIterations < 1 ||
            options.rescueMaxIterations < 1) {
            throw std::invalid_argument("a-type encoder real-time compressor: band " + std::to_string(band) +
                                        " options need a positive finite step tolerance and at least one iteration"
                                        " for the solve and for the rescue");
        }
        // The stated worst case (the benchmark's guaranteed worst sample) is bounded by the default cap.
        if (options.rescueMaxIterations > kRealtimeRescueIterations) {
            throw std::invalid_argument("a-type encoder real-time compressor: band " + std::to_string(band) + " rescue cap " +
                                        std::to_string(options.rescueMaxIterations) + " is above " +
                                        std::to_string(kRealtimeRescueIterations) +
                                        ", the cap the stated worst case is bounded by (design §4b)");
        }
        core_.prepare(band, sampleRateHz, stringTables, options);
        law_.gain.prepare(band, sampleRateHz, limiterTables);
        const generated::BandParameters& p = generated::kBandParameters[band - 1];
        baseline_ = p.baselineControlV;
        law_.baseline = p.baselineControlV;
        law_.restLine = core_.restLine();
        law_.weightInput = p.detectorWeightInput;
        law_.weightOutput = p.detectorWeightOutput;
        law_.driveGain = p.amplifierGain * p.gainCorrection;
        law_.x = 0.0;
        law_.linked = std::numeric_limits<double>::quiet_NaN();
        const std::array<double, 2> vc = law_.gain.attenuatorCornerControlVolts();
        corners_ = LineCorners{};
        for (std::size_t i = 0; i < vc.size(); ++i) corners_.line[i] = law_.restLine + (vc[i] - law_.baseline);
        if (corners_.line[1] < corners_.line[0]) std::swap(corners_.line[0], corners_.line[1]);
        stats_ = RealtimeLoopStats{};
        sample_ = core_.sample();
        output_ = 0.0;
        const double nan = std::numeric_limits<double>::quiet_NaN();
        nanSample_ = DetectorSample{nan, nan, nan, nan};
        status_ = SolveStatus{SolveFailure::none, band, 0, 0, -1, ResidualCheck{}, 0.0};
    }

    double step(double x) noexcept {
        if (!beginStep(x)) return std::numeric_limits<double>::quiet_NaN();
        return finishStep(core_.solve(law_, corners_));
    }

    // step() in three parts, for the four-lane solve (realtime-vector-newton.h), which solves
    // between them: beginStep(x) sets the loop's input and says whether the band runs (false after
    // a failure); drive(line) is the loop law at an iterate; finishStep(outcome) takes the core's
    // last solve (Core::setSolved) and does the rest of step(): decision 7, the commit, the stats.
    bool beginStep(double x) noexcept {
        if (!status_.ok()) return false;
        law_.x = x;
        return true;
    }
    DriveSample drive(double line) noexcept { return law_(line); }
    // The linked control voltage (core effect design §7): the attenuator takes max(Vc_own,
    // Vc_other) from the next sample on; quiet NaN unlinks. Its kink is the corner
    // LineCorners::link for the corner snapping. The caller keeps it NaN or finite.
    void setLinkedControlVolts(double vcOther) noexcept {
        law_.linked = vcOther;
        corners_.link = std::isnan(vcOther) ? vcOther : law_.restLine + (vcOther - law_.baseline);
    }
    double linkedControlVolts() const noexcept { return law_.linked; }
    // The detector timing factor (RealtimeDetectorCore::setTimingFactor), between samples.
    void setTimingFactor(double t) noexcept { core_.setTimingFactor(t); }
    Core& mutableCore() noexcept { return core_; }

    double finishStep(const RealtimeNewtonOutcome& solved) noexcept {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double x = law_.x;
        // The rescue (design §4b): the reduced solve at its cap re-solves the sample with the full
        // joint system; its outcome decides the sample.
        RealtimeNewtonOutcome out = solved;
        const bool rescued = solved.result == RealtimeNewtonResult::iterationCap;
        if (rescued) {
            out = core_.rescue(law_);
            ++stats_.rescues;
            stats_.rescueIterations += out.iterations;
            stats_.maxRescueIterations = out.iterations > stats_.maxRescueIterations ? out.iterations : stats_.maxRescueIterations;
        }
        stats_.outOfTableEvaluations = core_.tableStats().outOfRange;
        stats_.nonFiniteTableEvaluations = core_.tableStats().nonFinite;
        stats_.nonFiniteLawEvaluations = core_.tableStats().nonFiniteLaw;
        stats_.extendedLimiterEvaluations = law_.gain.extendedEvaluations();
        double u = 0.0, y = 0.0, drive = 0.0, limiterDrive = 0.0;
        if (out.result == RealtimeNewtonResult::converged) {
            drive = law_.evaluate(core_.solvedLine(), u, limiterDrive, y);
        }
        if (law_.gain.limiterFailed()) {
            fail(SolveFailure::limiterDriveBeyondTable, out, law_.gain.failedDrive(), rescued);
            return nan;
        }
        switch (out.result) {
            case RealtimeNewtonResult::converged: break;
            case RealtimeNewtonResult::iterationCap: fail(SolveFailure::notConverged, out, x, rescued); return nan;
            case RealtimeNewtonResult::singularPivot: fail(SolveFailure::singularPivot, out, x, rescued); return nan;
            case RealtimeNewtonResult::nonFiniteIterate: fail(SolveFailure::nonFiniteIterate, out, x, rescued); return nan;
        }
        core_.commit(drive);
        law_.gain.makeupAccept(u);
        sample_ = core_.sample();
        output_ = y;
        const int bin = solved.iterations < RealtimeLoopStats::kHistogramTop ? solved.iterations : RealtimeLoopStats::kHistogramTop;
        ++stats_.iterationHistogram[static_cast<std::size_t>(bin)];
        stats_.maxIterations = solved.iterations > stats_.maxIterations ? solved.iterations : stats_.maxIterations;
        stats_.totalIterations += solved.iterations;
        stats_.limitedIterations += solved.limitedIterations;
        stats_.snappedIterations += solved.snappedIterations;
        stats_.largestConvergedLimiterDrive = std::fmax(stats_.largestConvergedLimiterDrive, std::fabs(limiterDrive));
        ++stats_.samples;
        return y;
    }

    // The band's state and last results with subnormal values set to zero (subnormal-flush.h):
    // the detector, the make-up section, y and the detector sample. The engine calls it per
    // sample; where no subnormal arises it changes nothing.
    void flushSubnormalState() noexcept {
        core_.flushSubnormalState();
        law_.gain.flushSubnormalState();
        flushSubnormal(output_);
        flushSubnormal(sample_.tp67);
        flushSubnormal(sample_.tp66);
        flushSubnormal(sample_.tp65);
        flushSubnormal(sample_.line);
    }
    // Every state value and last result, read-only (the tests' check of the flush).
    template <class F>
    void visitState(F&& f) const {
        core_.visitState(f);
        law_.gain.visitState(f);
        f(output_);
        f(sample_.tp67);
        f(sample_.tp66);
        f(sample_.tp65);
        f(sample_.line);
    }

    double controlVolts() const noexcept {
        return status_.ok() ? baseline_ + core_.line() : std::numeric_limits<double>::quiet_NaN();
    }
    const DetectorSample& lastSample() const noexcept { return status_.ok() ? sample_ : nanSample_; }
    // The last sample's output y (0 at rest; quiet NaN after a failure).
    double output() const noexcept { return status_.ok() ? output_ : std::numeric_limits<double>::quiet_NaN(); }
    const RealtimeLoopStats& stats() const noexcept { return stats_; }
    const SolveStatus& status() const noexcept { return status_; }
    // The gain stage's attenuator factor at control voltage controlV (read-only; for metering).
    double attenuatorFactor(double controlV) const noexcept { return law_.gain.attenuatorFactor(controlV); }
    // The attenuator's corners as absolute lines, ascending (set at prepare).
    const LineCorners& lineCorners() const noexcept { return corners_; }
    // The band's core (for the tests; read-only).
    const Core& core() const noexcept { return core_; }

private:
    // The loop law D(l) and its slope (header): iterates under the limiter extension; evaluate()
    // (the converged line) under the lab's clip, which records a drive beyond the limiter table.
    // Linked (linked above the band's own Vc; never for NaN), the attenuator is at `linked` and
    // flat in the line.
    struct LoopLaw {
        Gain gain{};
        double baseline = 0.0, restLine = 0.0, weightInput = 0.0, weightOutput = 0.0, driveGain = 0.0, x = 0.0;
        double linked = std::numeric_limits<double>::quiet_NaN();
        double evaluate(double line, double& u, double& s, double& y) noexcept {
            const double vc = baseline + (line - restLine);
            u = gain.attenuatorFactor(linked > vc ? linked : vc) * x;
            s = gain.g0() * gain.makeupTrial(u);
            y = gain.clip(s);
            return driveGain * (weightInput * x + weightOutput * y);
        }
        DriveSample operator()(double line) noexcept {
            const double vc = baseline + (line - restLine);
            const bool held = linked > vc;
            const double u = gain.attenuatorFactor(held ? linked : vc) * x;
            const double s = gain.g0() * gain.makeupTrial(u);
            const ClipSample clip = gain.clipIterateWithSlope(s);
            const double y = clip.value;
            const double slope = held ? 0.0
                                      : driveGain * weightOutput * clip.slope * gain.g0() * gain.makeupGain() * x *
                                            gain.attenuatorSlope(vc);
            return DriveSample{driveGain * (weightInput * x + weightOutput * y), slope};
        }
    };

    // The record, by value; rescued: out is the rescue's, so its iterations and pivot column index
    // the 13-unknown layout (SolveStatus::rescueSystem).
    void fail(SolveFailure failure, const RealtimeNewtonOutcome& out, double value, bool rescued) noexcept {
        status_.failure = failure;
        status_.sampleIndex = stats_.samples;
        status_.newtonIterations = out.iterations;
        status_.pivotColumn = failure == SolveFailure::singularPivot ? out.pivotRow : -1;
        status_.value = value;
        status_.rescueSystem = rescued;
    }

    Core core_{};
    LoopLaw law_{};
    LineCorners corners_{};
    double baseline_ = 0.0;
    RealtimeLoopStats stats_{};
    DetectorSample sample_{};
    double output_ = 0.0;
    DetectorSample nanSample_{};
    SolveStatus status_{SolveFailure::notPrepared, 0, 0, 0, -1, ResidualCheck{}, 0.0};
};

}  // namespace acfx::a_type_encoder
