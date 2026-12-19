// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// solve-status.h: the A-type encoder's failure record, shared by the exact lab
// (core/labs/a-type-encoder/detector-circuit.h, band-compressor.h, encoder.h) and the real-time
// engine (realtime-band-compressor.h, realtime-encoder.h); moved here unchanged from the lab's
// detector-circuit.h when the engine was promoted (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 1).
//
// Models: decision 7 (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md): a
//   failure kept by value (SolveFailure, SolveStatus) with the detector's nodes relative to rest
//   (DetectorSample), and the whole encoder's first failure and taps (EncoderStatus, EncoderTaps).
// Omits: who records a failure (the detectors, compressors and encoders).
// Real-time: value types only; nothing here allocates, locks or throws.

#include "primitives/a-type-encoder/detector-system.h"

#include <cstdint>

namespace acfx::a_type_encoder {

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

struct EncoderTaps {
    double tp33, pin8, pin4;
};

// The first failure of any band (its SolveStatus names the band and the sample).
struct EncoderStatus {
    SolveStatus first{SolveFailure::notPrepared, 0, 0, 0, -1, ResidualCheck{}, 0.0};
    bool ok() const noexcept {
        return first.ok();
    }
};

}  // namespace acfx::a_type_encoder
