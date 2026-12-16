#pragma once

// c6-timing.h: C6, detector timing after a level step (host-side tool code, not core code).
//
// Models: validation-method.md, "C6: detector timing" and "The missing-result rule":
//   - perCycleEnvelope: one AC RMS value per whole cycle [kT, (k+1)T] (sample 0 at 0 s) from the
//     step to the stop, each at its midpoint counted from the step; each cycle resampled at the
//     64 phases (j + 0.5)·T/64 by 4-point Catmull-Rom interpolation, its mean removed. The step
//     and the stop must be cycle boundaries within 1e-9 s; a window needing a sample outside the
//     array throws (a render runs at least two samples past the stop); no window is dropped;
//   - afterDriveTimes: 10% and 90% of the change from the first whole cycle after the step to
//     the final value (the mean of the last 20 cycles), by linear interpolation between cycle
//     values, each crossing resolved, instantaneous, multiple or none; no change after the drive
//     gives none for both;
//   - validTime: resolved, a resolved t90 − t10 of at least 3 cycles, and the partner rule (when
//     the partner crossing is not resolved, a time under 3 cycles after the step is invalid);
//   - compareC6: every non-null fixture afterDrive cell is eligible and needs a valid time from
//     a settled run (preSettled and settled), else it is a mismatch with its reason, never
//     dropped; a null fixture cell is excluded with the reason the fixture records (an
//     unexplained null throws); a run absent from the results throws; each error is reported in
//     percent, (acfx − fixture)/fixture, and in cycles of the test frequency, (acfx − fixture)·f;
//   - c6FixtureCells: the fixture's afterDrive cells and its single percent tolerance.
// Omits: raw (the drive-step time, a reference only); the encoder and the stimulus; computing
//   preSettled and settled from a trace (the caller uses settling.h's settledWindows at the step
//   and at the stop).
// Reference: tools/a-type-encoder-research/src/c6-measure.ts and c6-fixture.ts, which copy
//   audio-circuits tools/cat22-reference/timing.ts and c6-curve.ts at
//   a53fdee55c0750528b93aba15ee6fc7ce9d9c344, with the five differences validation-method.md
//   lists ("Where acfx differs from audio-circuits").

#include "a-type-encoder-scoring/fixtures.h"
#include "a-type-encoder-scoring/settling.h"

#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

inline constexpr int kResolutionCycles = 3;
inline constexpr double kEdgeCycles = 1e-9;
inline constexpr double kStepAlignmentSeconds = 1e-9;
inline constexpr const char* kPartnerUnresolvedReason =
    "resolution-limited: partner crossing not resolved and time under 3 cycles after the step";

enum class CrossingStatus { resolved, instantaneous, multiple, none };
enum class Threshold { t10, t90 };

struct Crossing {
    std::optional<double> seconds;
    CrossingStatus status;
};

struct AfterDriveTimes {
    Crossing t10;
    Crossing t90;
    const Crossing& at(Threshold which) const { return which == Threshold::t10 ? t10 : t90; }
};

struct CycleEnvelope {
    std::vector<double> times;  // cycle midpoints, seconds from the step
    std::vector<double> rms;    // each cycle's AC RMS
};

struct TimeValidity {
    bool valid;
    double seconds;      // when valid
    std::string reason;  // when not
};

inline const char* thresholdName(Threshold which) { return which == Threshold::t10 ? "t10" : "t90"; }

inline const char* statusReason(CrossingStatus s) {
    switch (s) {
        case CrossingStatus::instantaneous:
            return "instantaneous (crossed in the first cycle: the direct-path drive change, not detector motion)";
        case CrossingStatus::multiple:
            return "multiple (crossed more than once: overshoot or ringing)";
        case CrossingStatus::none:
            return "none (never crossed before the stop, or no change after the drive)";
        case CrossingStatus::resolved:
            break;
    }
    throw std::logic_error("statusReason: a resolved crossing has no reason");
}

namespace detail {

inline long boundaryCycle(double seconds, double frequencyHz, const char* label) {
    const double period = 1.0 / frequencyHz;
    const double cycle = std::round(seconds * frequencyHz);
    if (!std::isfinite(seconds) || std::fabs(seconds - cycle * period) > kStepAlignmentSeconds) {
        throw std::invalid_argument(std::string("perCycleEnvelope: the ") + label + " at " + std::to_string(seconds) +
                                    " s is not a multiple of the period within 1e-9 s");
    }
    return static_cast<long>(cycle);
}

inline long firstIndexFor(double t, double sampleRateHz) { return static_cast<long>(std::floor(t * sampleRateHz)); }

}  // namespace detail

// The per-cycle AC RMS envelope from the step to the stop. Without a stop, the stop is the last
// cycle boundary at or before the final sample.
inline CycleEnvelope perCycleEnvelope(std::span<const double> samples, double sampleRateHz, double frequencyHz,
                                      double stepSeconds, std::optional<double> stopSeconds = std::nullopt) {
    detail::requirePositive(sampleRateHz, "perCycleEnvelope: sampleRateHz");
    detail::requirePositive(frequencyHz, "perCycleEnvelope: frequencyHz");
    if (frequencyHz >= sampleRateHz / 2) {
        throw std::invalid_argument("perCycleEnvelope: the frequency is not below Nyquist");
    }
    if (samples.empty()) {
        throw std::invalid_argument("perCycleEnvelope: no samples");
    }
    const double period = 1.0 / frequencyHz;
    const long stepCycle = detail::boundaryCycle(stepSeconds, frequencyHz, "step");
    const long stopCycle =
        stopSeconds.has_value()
            ? detail::boundaryCycle(*stopSeconds, frequencyHz, "stop")
            : static_cast<long>(std::floor((static_cast<double>(samples.size() - 1) * frequencyHz) / sampleRateHz +
                                           kEdgeCycles));
    if (stopCycle <= stepCycle) {
        throw std::invalid_argument("perCycleEnvelope: the stop is not after the step");
    }
    const long lo =
        detail::firstIndexFor(stepCycle * period + (0.5 * period) / kPointsPerCycle, sampleRateHz) - 1;
    const long hi =
        detail::firstIndexFor(stopCycle * period - (0.5 * period) / kPointsPerCycle, sampleRateHz) + 2;
    if (lo < 0 || hi > static_cast<long>(samples.size()) - 1) {
        throw std::out_of_range("perCycleEnvelope: the windows from the step to the stop need samples " +
                                std::to_string(lo) + " to " + std::to_string(hi) + ", outside the array of " +
                                std::to_string(samples.size()) + "; render at least two samples past the stop");
    }
    CycleEnvelope env;
    env.times.reserve(static_cast<std::size_t>(stopCycle - stepCycle));
    env.rms.reserve(static_cast<std::size_t>(stopCycle - stepCycle));
    double values[kPointsPerCycle];
    for (long k = stepCycle; k < stopCycle; ++k) {
        double mean = 0;
        for (int j = 0; j < kPointsPerCycle; ++j) {
            const double t = static_cast<double>(k) * period + ((j + 0.5) * period) / kPointsPerCycle;
            const double x = t * sampleRateHz;
            const double fl = std::floor(x);
            const auto i = static_cast<std::size_t>(fl);
            const double v = detail::catmullRom(samples[i - 1], samples[i], samples[i + 1], samples[i + 2], x - fl);
            values[j] = v;
            mean += v;
        }
        mean /= kPointsPerCycle;
        double square = 0;
        for (double v : values) {
            square += (v - mean) * (v - mean);
        }
        env.times.push_back((static_cast<double>(k - stepCycle) + 0.5) * period);
        env.rms.push_back(std::sqrt(square / kPointsPerCycle));
    }
    return env;
}

// One threshold over a progress sequence; progress[0] is the first whole cycle after the step.
inline Crossing classifyCrossing(const std::vector<double>& progress, const std::vector<double>& offsets,
                                 double threshold) {
    if (progress.size() != offsets.size() || progress.empty()) {
        throw std::invalid_argument("classifyCrossing: " + std::to_string(progress.size()) +
                                    " progress values against " + std::to_string(offsets.size()) + " offsets");
    }
    if (progress[0] >= threshold) {
        return {std::nullopt, CrossingStatus::instantaneous};
    }
    int crossings = 0;
    double first = 0;
    for (std::size_t k = 1; k < progress.size(); ++k) {
        const double before = progress[k - 1];
        const double after = progress[k];
        if ((before >= threshold) == (after >= threshold)) {
            continue;
        }
        if (crossings == 0) {
            first = offsets[k - 1] + ((threshold - before) / (after - before)) * (offsets[k] - offsets[k - 1]);
        }
        ++crossings;
    }
    if (crossings == 0) {
        return {std::nullopt, CrossingStatus::none};
    }
    return {first, crossings == 1 ? CrossingStatus::resolved : CrossingStatus::multiple};
}

// afterDrive t10 and t90 from the envelope.
inline AfterDriveTimes afterDriveTimes(const CycleEnvelope& env, double frequencyHz) {
    detail::requirePositive(frequencyHz, "afterDriveTimes: frequencyHz");
    if (env.times.size() != env.rms.size()) {
        throw std::invalid_argument("afterDriveTimes: times and values differ in length");
    }
    const double period = 1.0 / frequencyHz;
    std::vector<double> offsets;
    std::vector<double> values;
    for (std::size_t i = 0; i < env.times.size(); ++i) {
        if (env.times[i] - period / 2 >= -kEdgeCycles * period) {
            offsets.push_back(env.times[i]);
            values.push_back(env.rms[i]);
        }
    }
    if (values.size() < static_cast<std::size_t>(2 * kWindowCycles)) {
        throw std::invalid_argument("afterDriveTimes: " + std::to_string(values.size()) +
                                    " whole cycles after the step; need " + std::to_string(2 * kWindowCycles));
    }
    double sum = 0;
    for (std::size_t i = values.size() - kWindowCycles; i < values.size(); ++i) {
        sum += values[i];
    }
    const double finalValue = sum / kWindowCycles;
    const double firstAfter = values[0];
    if (firstAfter == finalValue) {
        return {{std::nullopt, CrossingStatus::none}, {std::nullopt, CrossingStatus::none}};
    }
    std::vector<double> progress;
    progress.reserve(values.size());
    for (double v : values) {
        progress.push_back((v - firstAfter) / (finalValue - firstAfter));
    }
    return {classifyCrossing(progress, offsets, 0.1), classifyCrossing(progress, offsets, 0.9)};
}

// One afterDrive time, when it is valid.
inline TimeValidity validTime(const AfterDriveTimes& times, Threshold which, double frequencyHz) {
    detail::requirePositive(frequencyHz, "validTime: frequencyHz");
    const Crossing& crossing = times.at(which);
    const Threshold partnerWhich = which == Threshold::t10 ? Threshold::t90 : Threshold::t10;
    const std::string label = std::string("afterDrive ") + thresholdName(which);
    if (crossing.status != CrossingStatus::resolved) {
        return {false, 0, label + " is " + statusReason(crossing.status)};
    }
    if (!crossing.seconds.has_value()) {
        throw std::logic_error("validTime: a resolved " + label + " has no seconds");
    }
    const Crossing& partner = times.at(partnerWhich);
    if (partner.status == CrossingStatus::resolved) {
        if (!partner.seconds.has_value()) {
            throw std::logic_error(std::string("validTime: a resolved afterDrive ") + thresholdName(partnerWhich) +
                                   " has no seconds");
        }
        if (std::fabs(*partner.seconds - *crossing.seconds) * frequencyHz < kResolutionCycles) {
            return {false, 0, label + ": resolution-limited (t90 - t10 under 3 cycles)"};
        }
    } else if (*crossing.seconds * frequencyHz < kResolutionCycles) {
        return {false, 0, label + ": " + kPartnerUnresolvedReason};
    }
    return {true, *crossing.seconds, ""};
}

enum class StepDirection { away, back };

// One afterDrive cell of the C6 fixture.
struct C6Cell {
    std::string id;      // e.g. "stock 1000 Hz up20/away afterDrive t10"
    std::string record;  // the acfx run that answers it, e.g. "stock 1000 Hz up20/away"
    Threshold which;
    StepDirection step;
    double frequencyHz;
    std::optional<double> seconds;       // the fixture's time, none where it holds none
    std::optional<std::string> excluded;  // why the fixture's time is none
};

// One acfx C6 run: its afterDrive times and its settling by the fixture's rule.
struct AcfxC6Run {
    AfterDriveTimes times;
    bool preSettled;
    bool settled;
};

struct C6Error {
    std::string cell;
    double percent;  // (acfx − fixture)/fixture × 100, signed
    double cycles;   // (acfx − fixture) × f, signed
};

struct C6Comparison {
    int eligibleAway = 0;
    int eligibleBack = 0;
    std::vector<std::string> mismatches;
    std::vector<std::pair<std::string, std::string>> excluded;  // cell, reason
    std::vector<C6Error> errors;
};

inline C6Comparison compareC6(const std::vector<C6Cell>& cells, const std::map<std::string, AcfxC6Run>& runs) {
    C6Comparison out;
    for (const C6Cell& cell : cells) {
        if (!cell.seconds.has_value()) {
            if (!cell.excluded.has_value()) {
                throw std::logic_error("compareC6: fixture cell " + cell.id + " is null with no reason");
            }
            out.excluded.emplace_back(cell.id, *cell.excluded);
            continue;
        }
        if (*cell.seconds <= 0) {
            throw std::invalid_argument("compareC6: fixture cell " + cell.id + " holds a non-positive time");
        }
        (cell.step == StepDirection::away ? out.eligibleAway : out.eligibleBack) += 1;
        const auto it = runs.find(cell.record);
        if (it == runs.end()) {
            throw std::runtime_error("compareC6: no acfx result for run \"" + cell.record + "\" (cell " + cell.id +
                                     "); every eligible cell needs a run");
        }
        const TimeValidity v = validTime(it->second.times, cell.which, cell.frequencyHz);
        if (!v.valid) {
            out.mismatches.push_back(cell.id + ": " + v.reason);
            continue;
        }
        if (!it->second.preSettled || !it->second.settled) {
            const char* which = it->second.preSettled ? "post-step" : "pre-step";
            out.mismatches.push_back(cell.id + ": afterDrive " + thresholdName(cell.which) + ": the acfx run's " +
                                     which + " level did not settle");
            continue;
        }
        out.errors.push_back({cell.id, (100 * (v.seconds - *cell.seconds)) / *cell.seconds,
                              (v.seconds - *cell.seconds) * cell.frequencyHz});
    }
    return out;
}

namespace detail {

inline std::string c6Text(const std::vector<Cell>& col, std::size_t i, const std::string& name) {
    const std::string* v = std::get_if<std::string>(&col.at(i));
    if (v == nullptr) {
        throw std::runtime_error("C6 fixture: " + name + "[" + std::to_string(i) + "] must be a string");
    }
    return *v;
}

inline bool c6Flag(const FixtureSeries& s, std::size_t i, const std::string& name) {
    const std::vector<Cell> col = column(s, name);
    const bool* v = std::get_if<bool>(&col.at(i));
    if (v == nullptr) {
        throw std::runtime_error("C6 fixture: " + name + "[" + std::to_string(i) + "] must be a boolean");
    }
    return *v;
}

inline std::optional<double> c6Time(const std::vector<Cell>& col, std::size_t i, const std::string& name) {
    const Cell& c = col.at(i);
    if (std::holds_alternative<std::monostate>(c)) {
        return std::nullopt;
    }
    const double* v = std::get_if<double>(&c);
    if (v == nullptr) {
        throw std::runtime_error("C6 fixture: " + name + "[" + std::to_string(i) + "] must be a number or null");
    }
    return *v;
}

// Why a null afterDrive cell is excluded, from the fixture's own status and flag columns.
inline std::string c6Exclusion(const FixtureSeries& s, std::size_t i, Threshold which) {
    const std::string prefix = which == Threshold::t10 ? "afterDriveT10" : "afterDriveT90";
    const std::string status = c6Text(column(s, prefix + "Status"), i, prefix + "Status");
    if (status != "resolved") {
        return std::string("fixture afterDrive ") + thresholdName(which) + " status is " + status;
    }
    if (!c6Flag(s, i, "preSettled")) {
        return "fixture record not preSettled";
    }
    if (!c6Flag(s, i, "settled")) {
        return "fixture record not settled";
    }
    if (c6Flag(s, i, "afterDriveResolutionLimited")) {
        return "fixture afterDriveResolutionLimited (3-cycle resolution rule)";
    }
    throw std::runtime_error("C6 fixture: series " + s.label + " row " + std::to_string(i) + " afterDrive " +
                             thresholdName(which) + " is null with no recorded reason");
}

// A fixture number in the form the TypeScript scorer prints it in a run name (JavaScript's
// shortest round-trip form for the whole-number frequencies C6 holds).
inline std::string c6Hz(double hz) {
    if (hz != std::floor(hz) || std::fabs(hz) > 1e15) {
        throw std::runtime_error("C6 fixture: frequency " + std::to_string(hz) + " is not a whole number of Hz");
    }
    return std::to_string(static_cast<long long>(hz));
}

}  // namespace detail

struct C6FixtureCells {
    std::vector<C6Cell> cells;
    Tolerance tolerance;
};

// Every afterDrive cell of the C6 fixture and its single percent tolerance.
inline C6FixtureCells c6FixtureCells(const Fixture& fixture) {
    if (fixture.curve != "C6") {
        throw std::invalid_argument("c6FixtureCells: fixture is " + fixture.curve + ", not C6");
    }
    if (fixture.tolerances.size() != 1 || fixture.tolerances[0].unit != "percent") {
        throw std::runtime_error("c6FixtureCells: expected one percent tolerance, found " +
                                 std::to_string(fixture.tolerances.size()) + " tolerances");
    }
    C6FixtureCells out{{}, fixture.tolerances[0]};
    for (const FixtureSeries& s : fixture.series) {
        const double f = coordinate(s, "frequencyHz");
        const std::vector<Cell> sequence = column(s, "sequence");
        const std::vector<Cell> step = column(s, "step");
        for (std::size_t i = 0; i < s.rows.size(); ++i) {
            const std::string st = detail::c6Text(step, i, "step");
            if (st != "away" && st != "back") {
                throw std::runtime_error("C6 fixture: step[" + std::to_string(i) + "] is " + st + ", not away or back");
            }
            const std::string record =
                s.variant + " " + detail::c6Hz(f) + " Hz " + detail::c6Text(sequence, i, "sequence") + "/" + st;
            for (Threshold which : {Threshold::t10, Threshold::t90}) {
                const std::string name = which == Threshold::t10 ? "afterDriveT10Seconds" : "afterDriveT90Seconds";
                const std::optional<double> seconds = detail::c6Time(column(s, name), i, name);
                C6Cell cell{record + " afterDrive " + thresholdName(which), record, which,
                            st == "away" ? StepDirection::away : StepDirection::back, f, seconds, std::nullopt};
                if (!seconds.has_value()) {
                    cell.excluded = detail::c6Exclusion(s, i, which);
                }
                out.cells.push_back(std::move(cell));
            }
        }
    }
    return out;
}

}  // namespace acfx::tools::a_type_encoder_scoring
