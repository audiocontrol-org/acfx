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
//   - RealtimeGainStage: the lab's GainStage itself (composed, not copied) with the slopes the
//     joint solve needs: A' by a central difference (1e-7 V) of attenuatorFactor (a pure
//     function); clip' the slope of the limiter table's segment at |s| (the clipper is the
//     segment's linear interpolation, so this is its exact derivative inside a segment), g_T beyond
//     the table; b0 = makeupTrial(1) − makeupTrial(0).
//   - The limiter extension for Newton's iterates (operator, 2026-12-16; design §5a amended):
//     clipIterate(s) is the lab's clip inside the table and, beyond its top T, the last segment
//     continued linearly, sign(s)·(v_T + g_T·(|s| − T)) (v_T the top's node, g_T the last
//     segment's slope): continuous in value and slope at T, strictly increasing. It only steers the
//     solve, records nothing, and counts each evaluation beyond the table. The converged drive is
//     evaluated by the lab's clip, which records a drive beyond the table.
//   - The attenuator's corners (operator, 2026-12-16): each FET pinches off where 1 − Vgs/Vp = 0,
//     at Vc = (Vp + sourceVolts)/gateScale (gain-stage.h's law), from the band's constants at
//     prepare; the compressor passes them to the solve as absolute lines, restLine + (Vc −
//     baselineControlV), for corner snapping (realtime-detector-newton.h).
//   - RealtimeDetectorCore: the reduced detector (realtime-detector-newton.h) from the band's
//     lab rest, at the sample rate's companions; solve() runs Newton from the last committed
//     solution; commit() advances the companions with the drive at the solved line.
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
// Reference: band-compressor.h, gain-stage.h, realtime-detector-newton.h.

#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "primitives/a-type-encoder/solve-status.h"
#include "primitives/a-type-encoder/gain-stage.h"
#include "primitives/a-type-encoder/realtime-detector-newton.h"
#include "primitives/a-type-encoder/realtime-joint-rescue.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace acfx::labs::a_type_encoder {

// The limiter's value and slope at one drive.
struct ClipSample {
    double value;
    double slope;
};

// The lab's GainStage with the slopes of its laws (header).
class RealtimeGainStage {
public:
    void prepare(int band, double sampleRateHz, const LimiterTables& tables) {
        table_ = nullptr;
        gain_.prepare(band, sampleRateHz, tables);
        table_ = &tables.band(band);
        const std::size_t last = table_->drive.size() - 1;
        top_ = table_->drive[last];
        topNode_ = table_->node[last];
        topSlope_ = (table_->node[last] - table_->node[last - 1]) / (table_->drive[last] - table_->drive[last - 1]);
        const generated::BandParameters& p = generated::kBandParameters[band - 1];
        corners_ = {(p.pinchOffV + p.sourceVoltsQn01) / p.gateScaleQn01, (p.pinchOffV + p.sourceVoltsQn02) / p.gateScaleQn02};
        extendedEvaluations_ = 0;
        segment_ = 0;
    }
    // The control voltages of the FETs' pinch-off (Qn01, Qn02); NaN before prepare.
    std::array<double, 2> attenuatorCornerControlVolts() const noexcept { return corners_; }
    double attenuatorFactor(double controlV) const noexcept { return gain_.attenuatorFactor(controlV); }
    double attenuatorSlope(double controlV) const noexcept {
        constexpr double h = 1e-7;
        return (gain_.attenuatorFactor(controlV + h) - gain_.attenuatorFactor(controlV - h)) / (2.0 * h);
    }
    double clip(double vth) noexcept { return gain_.clip(vth); }
    // The limiter law for iterates: the table inside, the extension beyond (header); records
    // nothing. NaN for a NaN drive or before prepare.
    double clipIterate(double vth) noexcept {
        if (table_ == nullptr || std::isnan(vth)) return std::numeric_limits<double>::quiet_NaN();
        const double a = std::fabs(vth);
        if (a <= top_) return gain_.clip(vth);
        ++extendedEvaluations_;
        const double v = topNode_ + topSlope_ * (a - top_);
        return vth < 0.0 ? -v : v;
    }
    // clipIterate and clipSlope together, from one segment search that starts at the last call's
    // segment (Newton's iterates move little; galloping, so a far jump costs O(log n)): the same
    // segment the binary search finds (the largest k ≤ last − 1 with d[k] ≤ |s|), so the same
    // values bit for bit.
    ClipSample clipIterateWithSlope(double vth) noexcept {
        if (table_ == nullptr || std::isnan(vth)) return ClipSample{std::numeric_limits<double>::quiet_NaN(), 0.0};
        const double a = std::fabs(vth);
        if (!(a <= top_)) {
            ++extendedEvaluations_;
            const double v = topNode_ + topSlope_ * (a - top_);
            return ClipSample{vth < 0.0 ? -v : v, topSlope_};
        }
        const std::vector<double>& d = table_->drive;
        const std::size_t last = d.size() - 1;
        // A galloping search from the last segment brackets |s| (d[lo] ≤ |s|; d[hi] > |s| or hi the
        // last node), then the binary search's own halving inside the bracket.
        std::size_t lo = segment_, hi = segment_ + 1, step = 1;
        if (d[lo] <= a) {
            while (hi < last && d[hi] <= a) {
                lo = hi;
                step *= 2;
                hi = lo + step < last ? lo + step : last;
            }
        } else {
            hi = lo;
            while (true) {
                step *= 2;
                lo = hi > step ? hi - step : 0;
                if (lo == 0 || d[lo] <= a) break;
                hi = lo;
            }
        }
        while (hi - lo > 1) {
            const std::size_t mid = (lo + hi) >> 1;
            if (d[mid] <= a) lo = mid; else hi = mid;
        }
        const std::size_t k = lo;
        segment_ = k;
        const double d0 = d[k], d1 = d[k + 1], v0 = table_->node[k], v1 = table_->node[k + 1];
        const double v = v0 + ((v1 - v0) * (a - d0)) / (d1 - d0);
        return ClipSample{vth < 0.0 ? -v : v, (v1 - v0) / (d1 - d0)};
    }
    // Evaluations of clipIterate beyond the table since prepare.
    long extendedEvaluations() const noexcept { return extendedEvaluations_; }
    // The limiter's slope at |vth| (the clipper is odd, so its slope is even): the segment's inside
    // the table, g_T beyond it (the extension), 0 for NaN or before prepare.
    double clipSlope(double vth) const noexcept {
        if (table_ == nullptr || std::isnan(vth)) return 0.0;
        const double a = std::fabs(vth);
        const std::size_t last = table_->drive.size() - 1;
        if (!(a <= table_->drive[last])) return topSlope_;
        std::size_t lo = 0, hi = last;
        while (hi - lo > 1) {
            const std::size_t mid = (lo + hi) >> 1;
            if (table_->drive[mid] <= a) lo = mid; else hi = mid;
        }
        return (table_->node[hi] - table_->node[lo]) / (table_->drive[hi] - table_->drive[lo]);
    }
    double g0() const noexcept { return gain_.g0(); }
    double makeupTrial(double u) const noexcept { return gain_.makeupTrial(u); }
    double makeupGain() const noexcept { return gain_.makeupTrial(1.0) - gain_.makeupTrial(0.0); }
    void makeupAccept(double u) noexcept { gain_.makeupAccept(u); }
    bool limiterFailed() const noexcept { return gain_.limiterFailed(); }
    double failedDrive() const noexcept { return gain_.failedDrive(); }

private:
    GainStage gain_{};
    const LimiterTable* table_ = nullptr;
    double top_ = 0.0, topNode_ = 0.0, topSlope_ = 0.0;
    std::array<double, 2> corners_{std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    long extendedEvaluations_ = 0;
    std::size_t segment_ = 0;
};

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

    double controlVolts() const noexcept {
        return status_.ok() ? baseline_ + core_.line() : std::numeric_limits<double>::quiet_NaN();
    }
    const DetectorSample& lastSample() const noexcept { return status_.ok() ? sample_ : nanSample_; }
    // The last sample's output y (0 at rest; quiet NaN after a failure).
    double output() const noexcept { return status_.ok() ? output_ : std::numeric_limits<double>::quiet_NaN(); }
    const RealtimeLoopStats& stats() const noexcept { return stats_; }
    const SolveStatus& status() const noexcept { return status_; }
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

}  // namespace acfx::labs::a_type_encoder
