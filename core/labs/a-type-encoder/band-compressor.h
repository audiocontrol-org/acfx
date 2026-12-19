#pragma once

// band-compressor.h: one band compressor of the A-type encoder lab: the gain stage (gain-stage.h)
// and the detector (detector-circuit.h) closed by the reference's per-sample loop solve.
//
// Models (tools/a-type-encoder-research/src/compressor-sim.ts createCompressor):
//   - φ(c) for a control line value c (relative to its rest): u = attenuatorFactor(baseline + c)·x;
//     y = clip(g0·(b0·u + z1)) (the make-up section's trial output); mix = w_in·x + w_out·y;
//     drive = gain·mix with gain = amplifierGain·gainCorrection; the stepped line =
//     detector.trial(drive);
//   - the loop c = φ(c) solved on g(c) = c − φ(c) from the committed line a: when g(a) ≠ 0, a
//     bracket by steps of 1e-3 V against g's sign, doubling to at most 1e3 V; then Illinois
//     (regula falsi, halving the stale end's value when one side repeats) to
//     |g(c)| ≤ loopToleranceV or |b − a| ≤ loopToleranceV, at most loopMaxEvaluations evaluations;
//     then φ re-evaluated at the root (the detector returns that trial without solving, its drive
//     bit-identical);
//   - step(x): the solve, the detector's accept, the make-up state advanced with the accepted u;
//     returns y. controlVolts() = baselineControlV + the committed line; lastSample() the
//     detector's accepted nodes; stats() the evaluations of g per sample, as the reference counts.
//   WARM (detector-circuit.h) applies across the loop's trials: each sample's trials after the
//   first start from the previous trial's solution.
// Decision 7 (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md), enforced here:
//   the first failure (the detector's own, a limiter drive beyond its table, no bracket, no
//   convergence) is recorded by value with the band, the sample index and, for the compressor's
//   own, the offending value; from that sample on step() solves nothing and returns quiet NaN,
//   and controlVolts() and every field of lastSample() are quiet NaN, rather than the detector's
//   last good values.
// The Gain parameter is a test seam (default GainStage): the tests close the loop over a linear
//   gain stage whose fixed point has a closed form.
// Omits: the classic detectors and their rest frames (the adopted model's rest is 0 in every
//   node's own frame); the reference's observer; the sample's mix and drive fields.
// Real-time: prepare() throws (from the detector and the gain stage), leaving the compressor
//   notPrepared (every output NaN) until a prepare completes; step() and the accessors
//   allocate, lock and throw nothing.

#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "labs/a-type-encoder/detector-circuit.h"
#include "primitives/a-type-encoder/gain-stage.h"

#include <cmath>
#include <cstdint>
#include <limits>

namespace acfx::labs::a_type_encoder {

// The lab's own classes stay in the labs namespace; the pieces it shares with the real-time engine
// (the generated tables, the gain stage, the detector system, the solve status) are the
// primitives' (core/primitives/a-type-encoder/, namespace acfx::a_type_encoder), named here one by
// one (no using-directive, so nothing else of the primitives' namespace leaks into the lab's).
namespace generated = ::acfx::a_type_encoder::generated;
using ::acfx::a_type_encoder::DetectorSample;
using ::acfx::a_type_encoder::GainStage;
using ::acfx::a_type_encoder::LimiterTables;
using ::acfx::a_type_encoder::ResidualCheck;
using ::acfx::a_type_encoder::SolveFailure;
using ::acfx::a_type_encoder::SolveStatus;
using ::acfx::a_type_encoder::SolverTolerances;

// The reference's CompressorStats: evaluations of g per sample (the re-evaluation at the root not
// counted).
struct LoopStats {
    int maxEvaluations = 0;
    std::int64_t totalEvaluations = 0;
    std::int64_t samples = 0;
};

template <class Detector, class Gain = GainStage>
class BandCompressor {
public:
    void prepare(int band, double sampleRateHz, const LimiterTables& tables, const SolverTolerances& tolerances) {
        // Until this prepare completes the compressor refuses to step: a prepare that throws part
        // way (the detector prepared at the new rate, the gain stage refusing it) leaves it so.
        status_ = SolveStatus{SolveFailure::notPrepared, band, 0, 0, -1, ResidualCheck{}, 0.0};
        detector_.prepare(band, sampleRateHz, tolerances);
        gain_.prepare(band, sampleRateHz, tables);
        const generated::BandParameters& p = generated::kBandParameters[band - 1];
        tolerances_ = tolerances;
        baseline_ = p.baselineControlV;
        weightInput_ = p.detectorWeightInput;
        weightOutput_ = p.detectorWeightOutput;
        driveGain_ = p.amplifierGain * p.gainCorrection;
        trialU_ = 0.0;
        trialY_ = 0.0;
        stats_ = LoopStats{};
        sample_ = detector_.sample();
        const double nan = std::numeric_limits<double>::quiet_NaN();
        nanSample_ = DetectorSample{nan, nan, nan, nan};
        status_ = SolveStatus{SolveFailure::none, band, 0, 0, -1, ResidualCheck{}, 0.0};
    }

    double step(double x) noexcept {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        if (!status_.ok() || !solve(x)) {
            return nan;
        }
        detector_.accept();
        if (!detector_.status().ok()) {
            status_ = detector_.status();
            return nan;
        }
        sample_ = detector_.sample();
        gain_.makeupAccept(trialU_);
        return trialY_;
    }

    double controlVolts() const noexcept {
        return status_.ok() ? baseline_ + detector_.line() : std::numeric_limits<double>::quiet_NaN();
    }

    const DetectorSample& lastSample() const noexcept {
        return status_.ok() ? sample_ : nanSample_;
    }

    const LoopStats& stats() const noexcept {
        return stats_;
    }

    const SolveStatus& status() const noexcept {
        return status_;
    }

    // The band's detector (for its Newton counts and residual checks; read-only).
    const Detector& detector() const noexcept {
        return detector_;
    }

private:
    // Math.sign: −1, 0 or 1, NaN for NaN (compared with ==, so NaN matches nothing, as in the reference).
    static double sign(double v) noexcept {
        return v > 0.0 ? 1.0 : v < 0.0 ? -1.0 : v == 0.0 ? 0.0 : std::numeric_limits<double>::quiet_NaN();
    }

    void fail(SolveFailure failure, double value) noexcept {
        status_.failure = failure;
        status_.sampleIndex = stats_.samples;
        status_.value = value;
    }

    // φ(c); false once a failure is recorded.
    bool phi(double c, double x, double& line) noexcept {
        const double u = gain_.attenuatorFactor(baseline_ + c) * x;
        const double y = gain_.clip(gain_.g0() * gain_.makeupTrial(u));
        if (gain_.limiterFailed()) {
            fail(SolveFailure::limiterDriveBeyondTable, gain_.failedDrive());
            return false;
        }
        const double mix = weightInput_ * x + weightOutput_ * y;
        const double drive = driveGain_ * mix;
        line = detector_.trial(drive);
        if (!detector_.status().ok()) {
            status_ = detector_.status();
            return false;
        }
        trialU_ = u;
        trialY_ = y;
        return true;
    }

    bool solve(double x) noexcept {
        int evaluations = 0;
        const auto g = [&](double c, double& out) noexcept {
            ++evaluations;
            double line = 0.0;
            if (!phi(c, x, line)) {
                return false;
            }
            out = c - line;
            return true;
        };
        double a = detector_.line();
        double fa = 0.0;
        if (!g(a, fa)) {
            return false;
        }
        if (fa != 0.0) {
            double step = 1e-3;
            double b = a - sign(fa) * step;
            double fb = 0.0;
            if (!g(b, fb)) {
                return false;
            }
            while (sign(fb) == sign(fa)) {
                step *= 2.0;
                if (step > 1e3) {
                    fail(SolveFailure::noLoopBracket, x);
                    return false;
                }
                a = b;
                fa = fb;
                b = a - sign(fa) * step;
                if (!g(b, fb)) {
                    return false;
                }
            }
            int side = 0;
            double c = b;
            for (;;) {
                c = (a * fb - b * fa) / (fb - fa);
                double fc = 0.0;
                if (!g(c, fc)) {
                    return false;
                }
                if (std::fabs(fc) <= tolerances_.loopToleranceV || std::fabs(b - a) <= tolerances_.loopToleranceV) {
                    break;
                }
                if (evaluations > tolerances_.loopMaxEvaluations) {
                    fail(SolveFailure::loopNotConverged, x);
                    return false;
                }
                if (sign(fc) == sign(fb)) {
                    b = c;
                    fb = fc;
                    if (side == -1) {
                        fa /= 2.0;
                    }
                    side = -1;
                } else {
                    a = c;
                    fa = fc;
                    if (side == 1) {
                        fb /= 2.0;
                    }
                    side = 1;
                }
            }
            double line = 0.0;
            if (!phi(c, x, line)) {
                return false;
            }
        }
        stats_.maxEvaluations = evaluations > stats_.maxEvaluations ? evaluations : stats_.maxEvaluations;
        stats_.totalEvaluations += evaluations;
        ++stats_.samples;
        return true;
    }

    Detector detector_{};
    Gain gain_{};
    SolverTolerances tolerances_{};
    double baseline_ = 0.0;
    double weightInput_ = 0.0;
    double weightOutput_ = 0.0;
    double driveGain_ = 0.0;
    double trialU_ = 0.0;
    double trialY_ = 0.0;
    LoopStats stats_{};
    DetectorSample sample_{};
    DetectorSample nanSample_{};
    SolveStatus status_{SolveFailure::notPrepared, 0, 0, 0, -1, ResidualCheck{}, 0.0};
};

}  // namespace acfx::labs::a_type_encoder
