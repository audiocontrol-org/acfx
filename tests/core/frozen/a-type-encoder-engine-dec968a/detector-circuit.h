// FROZEN COPY of core/labs/a-type-encoder/detector-circuit.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// detector-circuit.h: the A-type encoder lab's detector as the compressor reaches it: one band's
// circuit from its own rest, stepped by the trapezoidal rule in trial and accept parts.
//
// Models (tools/a-type-encoder-research/src/detector-model.ts elementsDetector, and
//   detector-elements-step.ts elementsRestState, elementsTrial, checkElementsTrial,
//   elementsTrialLine, elementsTrialNodes, elementsTrialNext):
//   - prepare: the band's elements, the rest (detector-rest.h), k = h/(2C) per capacitor with
//     h = 1/sampleRateHz, and the capacitors at rest: Cn09 = −anode 1, Cn08 = −anode 2 (the drive
//     side's DC is 0), Cn10 = tp66 (Rn37 carries no rest current), Cn06 = the line, every i = 0;
//   - trial(drive): Newton (detector-newton.h) in "step" mode, each capacitor its companion from
//     its committed (v, i); the sample's first trial starts from the committed solution, a later
//     trial of the same sample from the last converged trial's solution (WARM below); commits
//     nothing; returns the line
//     relative to its rest. For the splitter drive, drive is the signed a (anode 1 takes +a
//     through Cn09, anode 2 −a through Cn08); for the tp66 drive, tp66's departure from its rest
//     (the solve imposes rest tp66 + drive). A trial whose drive is bit-identical to the last
//     trial's, from the same committed state, returns that trial without solving;
//   - accept(): the residual check (KCL and the capacitors' trapezoidal identities,
//     detector-system.h) of the last trial; then it commits the trial: Cn09 to a − anode 1,
//     Cn08 to −a − anode 2, Cn06 to the line, each i = (v − base)/k; Cn10's current
//     (tp66 − base)/(Rn37 + k) and its voltage base + k·i; the solution as the next start; the
//     sample's nodes, each relative to its own rest;
//   - status: decision 7's sticky first failure (plan docs/superpowers/plans/
//     2026-12-16-a-type-encoder-cpp-lab.md): where the reference throws (a trial that does not
//     converge, a singular pivot, a non-finite iterate, a residual over its limit at accept, an
//     accept with no trial), the failure is recorded by value with the band, the sample index
//     (accepted steps before it) and its detail; from then on every trial returns quiet NaN
//     without solving and accept() commits nothing. A detector used before prepare() reports
//     notPrepared the same way. No value is fabricated.
// WARM (the operator's choice after Task 9's gate, plan A): the reference starts every trial from
//   the committed solution; here a sample's second and later trials start from the previous
//   trial's converged solution, which cuts the compressor loop's Newton iterations by about a
//   third. Every trial still converges by the same test (no limited step, every |dx| under the
//   step tolerance) and is checked by the same residuals at accept, and the committed state moves
//   only at accept, so a trial never changes what a later sample starts from. What WARM does not
//   keep is bit-identity of a later trial with the same drive tried first: Newton stops within its
//   tolerance of the root, and where it stops depends on where it starts, so a sequence a, b, a can
//   end a few ulps (well under the 1e-14 V step tolerance) from a lone a. A single trial per sample
//   (the fixture's replays) is unchanged bit for bit. SolverTolerances::warmStartLaterTrials =
//   false turns WARM off (a test seam: the lab then equals the fixture bit for bit, Task 14).
// Omits: the classic detectors and the PWL laws (not the adopted model); the reference's
//   observer; the anodes, currents and residual records of elementsTrialResult (lastCheck() gives
//   the accepted step's residual check). The tp66 drive has no tp67: its sample's tp67 is quiet NaN.
// Real-time: prepare() throws (std::invalid_argument for a band or rate it cannot take,
//   std::runtime_error from the rest); trial(), accept() and the accessors allocate nothing, lock
//   nothing and throw nothing.

#include "core/frozen/a-type-encoder-engine-dec968a/detector-rest.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// The detector's four nodes, each relative to its own rest (the reference's DetectorNodes).
struct DetectorSample {
    double tp67, tp66, tp65, line;
};

// notPrepared: a detector used before prepare() refuses every trial. The last three are the band
// compressor's (band-compressor.h): a limiter drive beyond its table, no loop bracket within
// 1e3 V, the loop not converged within its evaluations.
enum class SolveFailure {
    none,
    notPrepared,
    notConverged,
    singularPivot,
    nonFiniteIterate,
    residualOverLimit,
    acceptWithoutTrial,
    limiterDriveBeyondTable,
    noLoopBracket,
    loopNotConverged
};

// The failure's name as written in the enum ("none", "notPrepared", ...), for reports. Total over
// the enum; no allocation.
constexpr const char* solveFailureName(SolveFailure f) noexcept {
    switch (f) {
        case SolveFailure::none: return "none";
        case SolveFailure::notPrepared: return "notPrepared";
        case SolveFailure::notConverged: return "notConverged";
        case SolveFailure::singularPivot: return "singularPivot";
        case SolveFailure::nonFiniteIterate: return "nonFiniteIterate";
        case SolveFailure::residualOverLimit: return "residualOverLimit";
        case SolveFailure::acceptWithoutTrial: return "acceptWithoutTrial";
        case SolveFailure::limiterDriveBeyondTable: return "limiterDriveBeyondTable";
        case SolveFailure::noLoopBracket: return "noLoopBracket";
        case SolveFailure::loopNotConverged: return "loopNotConverged";
    }
    return "unknown";  // unreachable for a valid enumerator; -Wswitch flags a missing case
}

// The first failure, by value (header).
struct SolveStatus {
    SolveFailure failure;
    int band;
    std::int64_t sampleIndex;
    int newtonIterations;  // the failing Newton's iterations (not-converged, singular, non-finite)
    int pivotColumn;       // the singular pivot's column, −1 otherwise
    ResidualCheck residuals;  // the failing check (residual over limit)
    double value = 0.0;       // the compressor's: the limiter drive, or the input x of a loop failure
    // The real-time engine's (realtime-band-compressor.h): the failing sample went to the rescue
    // (its design §4b), so newtonIterations and pivotColumn are the rescue's 13-unknown system's
    // (DetectorLayout<splitter>, the lab's layout); false: the reduced 6×6 solve's (RealtimeLayout).
    // Always false in the lab.
    bool rescueSystem = false;
    bool ok() const noexcept {
        return failure == SolveFailure::none;
    }
};

template <DriveNode D>
class DetectorCircuit {
public:
    static constexpr int kUnknowns = DetectorLayout<D>::size;

    void prepare(int band, double sampleRateHz, const SolverTolerances& tolerances) {
        if (!(std::isfinite(sampleRateHz) && sampleRateHz > 0.0)) {
            throw std::invalid_argument("a-type encoder detector: sample rate " + std::to_string(sampleRateHz) +
                                        " Hz is not positive and finite");
        }
        elements_ = detectorElementsForBand(band);
        tolerances_ = tolerances;
        rest_ = solveDetectorRest<D>(elements_, tolerances);
        const double h = 1.0 / sampleRateHz;
        k08_ = h / (2.0 * elements_.c08);
        k09_ = h / (2.0 * elements_.c09);
        k10_ = h / (2.0 * elements_.c10);
        k06_ = h / (2.0 * elements_.c06);
        c09_ = Committed{D == DriveNode::splitter ? -rest_.anode1 : 0.0, 0.0};
        c08_ = Committed{D == DriveNode::splitter ? -rest_.anode2 : 0.0, 0.0};
        c10_ = Committed{rest_.tp66, 0.0};
        c06_ = Committed{rest_.line, 0.0};
        committedX_ = rest_.x;
        trialX_ = rest_.x;
        hasTrial_ = false;
        warmStart_ = false;
        lastTrialIterations_ = 0;
        lastDrive_ = 0.0;
        lastLine_ = 0.0;
        committedLine_ = 0.0;
        acceptedSamples_ = 0;
        const double nan = std::numeric_limits<double>::quiet_NaN();
        sample_ = DetectorSample{D == DriveNode::splitter ? 0.0 : nan, 0.0, 0.0, 0.0};
        lastCheck_ = rest_.check;
        status_ = SolveStatus{SolveFailure::none, band, 0, 0, -1, ResidualCheck{}};
    }

    const DetectorRest<D>& rest() const noexcept {
        return rest_;
    }

    double trial(double drive) noexcept {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        if (!status_.ok()) {
            return nan;
        }
        if (hasTrial_ && bitIdentical(drive, lastDrive_)) {
            lastTrialIterations_ = 0;
            return lastLine_;
        }
        hasTrial_ = false;
        trialMode_ = StepMode{false, Companion{k08_, c08_.v, c08_.i}, Companion{k09_, c09_.v, c09_.i},
                              Companion{k10_, c10_.v, c10_.i}, Companion{k06_, c06_.v, c06_.i}};
        trialSolveDrive_ = D == DriveNode::splitter ? drive : rest_.tp66 + drive;
        if (!warmStart_) {
            trialX_ = committedX_;
        }
        const NewtonOutcome outcome =
            newtonSolve<D>(workspace_, elements_, trialMode_, trialSolveDrive_, trialX_, tolerances_);
        lastTrialIterations_ = outcome.iterations;
        if (outcome.result != NewtonResult::converged) {
            status_.failure = outcome.result == NewtonResult::singular    ? SolveFailure::singularPivot
                              : outcome.result == NewtonResult::nonFinite ? SolveFailure::nonFiniteIterate
                                                                          : SolveFailure::notConverged;
            status_.sampleIndex = acceptedSamples_;
            status_.newtonIterations = outcome.iterations;
            status_.pivotColumn = outcome.column;
            return nan;
        }
        hasTrial_ = true;
        warmStart_ = tolerances_.warmStartLaterTrials;
        lastDrive_ = drive;
        lastLine_ = trialX_[DetectorLayout<D>::line] - rest_.line;
        return lastLine_;
    }

    void accept() noexcept {
        using L = DetectorLayout<D>;
        if (!status_.ok()) {
            return;
        }
        if (!hasTrial_) {
            status_.failure = SolveFailure::acceptWithoutTrial;
            status_.sampleIndex = acceptedSamples_;
            return;
        }
        const ResidualCheck check =
            checkSolution<D>(workspace_, elements_, trialMode_, trialSolveDrive_, trialX_.data());
        if (!check.within()) {
            status_.failure = SolveFailure::residualOverLimit;
            status_.sampleIndex = acceptedSamples_;
            status_.residuals = check;
            hasTrial_ = false;
            return;
        }
        const double q = D == DriveNode::splitter ? trialX_[tp66Index()] : trialSolveDrive_;
        if constexpr (D == DriveNode::splitter) {
            const double a = trialSolveDrive_;
            c09_ = advanced(trialMode_.c09, a - trialX_[L::anode1]);
            c08_ = advanced(trialMode_.c08, -a - trialX_[L::anode2]);
            sample_.tp67 = trialX_[L::tp67] - rest_.tp67;
        }
        const Companion& c10 = trialMode_.c10;
        const double i10 = (q - companionBase(c10)) / (elements_.r37 + c10.k);
        c10_ = Committed{companionBase(c10) + c10.k * i10, i10};
        c06_ = advanced(trialMode_.c06, trialX_[L::line]);
        sample_.tp66 = q - rest_.tp66;
        sample_.tp65 = trialX_[L::tp65] - rest_.tp65;
        sample_.line = trialX_[L::line] - rest_.line;
        committedX_ = trialX_;
        committedLine_ = lastLine_;
        lastCheck_ = check;
        hasTrial_ = false;
        warmStart_ = false;
        ++acceptedSamples_;
    }

    // The committed line, relative to its rest.
    double line() const noexcept {
        return committedLine_;
    }

    // The last accepted step's nodes (zero at rest before any step).
    const DetectorSample& sample() const noexcept {
        return sample_;
    }

    const SolveStatus& status() const noexcept {
        return status_;
    }

    // The last accepted step's residual check (the rest's before any step).
    const ResidualCheck& lastCheck() const noexcept {
        return lastCheck_;
    }

    // The Newton iterations of the last trial (0 when it returned a memoised trial unsolved).
    int lastTrialIterations() const noexcept {
        return lastTrialIterations_;
    }

    // The committed solution (absolute volts, the layout's order).
    const std::array<double, kUnknowns>& committedSolution() const noexcept {
        return committedX_;
    }

private:
    struct Committed {
        double v, i;
    };

    static constexpr int tp66Index() noexcept {
        return D == DriveNode::splitter ? DetectorLayout<DriveNode::splitter>::tp66 : 0;
    }

    static bool bitIdentical(double a, double b) noexcept {
        std::uint64_t x = 0;
        std::uint64_t y = 0;
        std::memcpy(&x, &a, sizeof x);
        std::memcpy(&y, &b, sizeof y);
        return x == y;
    }

    static Committed advanced(const Companion& c, double v) noexcept {
        return Committed{v, (v - companionBase(c)) / c.k};
    }

    DetectorElements elements_{};
    SolverTolerances tolerances_{};
    DetectorRest<D> rest_{};
    Workspace<D> workspace_{};
    double k08_ = 0.0, k09_ = 0.0, k10_ = 0.0, k06_ = 0.0;
    Committed c08_{}, c09_{}, c10_{}, c06_{};
    std::array<double, kUnknowns> committedX_{};
    std::array<double, kUnknowns> trialX_{};
    StepMode trialMode_{};
    double trialSolveDrive_ = 0.0;
    bool hasTrial_ = false;
    bool warmStart_ = false;
    int lastTrialIterations_ = 0;  // trialX_ holds a converged trial of the sample being solved (WARM)
    double lastDrive_ = 0.0;
    double lastLine_ = 0.0;
    double committedLine_ = 0.0;
    std::int64_t acceptedSamples_ = 0;
    DetectorSample sample_{};
    ResidualCheck lastCheck_{};
    SolveStatus status_{SolveFailure::notPrepared, 0, 0, 0, -1, ResidualCheck{}};
};

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a
