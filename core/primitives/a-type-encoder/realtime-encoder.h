// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// realtime-encoder.h: the real-time engine's whole encoder: the lab encoder's structure with the
// real-time band compressors in place of the lab's (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 5; design
// docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md).
//
// Models (encoder.h, in its order per sample): v33 = the input low-pass of pin 10; for every band,
//   y = compressor.step(bandFilter.step(v33)): all four compressors run whatever the band set (core
//   effect design R6, the band-off rule: an off band's compressor keeps running and only the line
//   network leaves it out, its input unconnected in the band set's generated line configuration);
//   the line network stepped with g_n·y_n (the band output gain, design §4.2: after the detector
//   tap, so the band's loop never sees it; 1 by default, bit for bit the engine without it); the
//   addition network stepped with the line voltage; tp33 = v33, pin 8 = the addition network's
//   pin8 node, pin 4 = outputSumGain·(v33 + outputSumRecordScale·a·tp61), a the Amount (1 by
//   default). The filters (GeneratedFilter, encoder.h), the summing networks (SummingStepper,
//   summing-networks.h), the taps and the status are the lab's own types, reused; the compressors
//   are RealtimeBandCompressor (realtime-band-compressor.h).
//   prepare() looks the rate up in the generated filter and summing tables (44.1, 48, 64, 88.2, 96,
//   176.4, 192 and 320 kHz) and the band set in the generated line configurations (all 16), as the
//   lab's does.
// The engine path (operator, 2026-12-16; design §4a), chosen once at prepare, never per sample:
//   automatic (the default, operator 2026-12-16) takes vector where available, else scalar; scalar
//   (the reference, and the path on every other machine) steps each band's compressor in turn;
//   vector solves the four bands in lockstep, one lane each (realtime-vector-newton.h), and
//   is refused at prepare where vectorPathAvailable() is false (no AVX2 and FMA, or a build without
//   the region: MSVC, ARM). Tests force either. On the vector path every band
//   is solved each sample and the first failing band in band order is the status, as the scalar
//   path's (its later bands' stats then include that sample).
// Decision 7 (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md): the first band
//   failure is kept by value in status(); from that sample on nothing is solved and every tap,
//   and every controlVolts(), is quiet NaN.
// Subnormals (operator amendment 2026-12-17, subnormal-flush.h): after each sample every state
//   value (filters, make-up sections, detectors, summing networks) and every tap below the
//   smallest normal double is set to zero; wherever none arises the engine is bit for bit as before.
// Omits: the lab's solver tolerances (the engine's are RealtimeNewtonOptions); the small-signal
//   analysis. controlVolts() of a band that is off is quiet NaN, as the lab's; its compressor's own
//   controlVolts() (compressor(band)) is its running state.
// Real-time: prepare() throws (a rate with no generated tables or a band set with no generated
//   line configuration, each named; the bands' own refusals), leaving the encoder notPrepared;
//   processSample(), process() and the accessors allocate, lock and throw nothing, except
//   compressor(band), which is not for the audio path and throws for a band outside 1-4.
//   process() takes a block of any length and requires equal span lengths, as the lab's.
// Reference: encoder.h.

#include "dsp/span.h"
#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "primitives/a-type-encoder/a-type-encoder-filter-tables.h"
#include "primitives/a-type-encoder/a-type-encoder-summing-tables.h"
#include "primitives/a-type-encoder/generated-filter.h"
#include "primitives/a-type-encoder/solve-status.h"
#include "primitives/a-type-encoder/realtime-band-compressor.h"
#include "primitives/a-type-encoder/realtime-vector-newton.h"
#include "primitives/a-type-encoder/summing-networks.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace acfx::a_type_encoder {

enum class RealtimeEnginePath { scalar, vector, automatic };

class RealtimeEncoder {
public:
    using Compressor = RealtimeBandCompressor<>;

    void prepare(double sampleRateHz, const std::array<bool, 4>& bandsOn, const LimiterTables& limiterTables,
                 const StringTables& stringTables, const RealtimeNewtonOptions& options = RealtimeNewtonOptions{},
                 RealtimeEnginePath path = RealtimeEnginePath::automatic) {
        status_ = EncoderStatus{};  // notPrepared until this prepare completes (a throw leaves it so)
        rest_.status = EncoderStatus{};  // and so does restoreRest() after a throw: no earlier rest copy revives it
        if (path == RealtimeEnginePath::vector && !vectorPathAvailable()) {
            throw std::invalid_argument(
                "a-type encoder (real-time): the vector path needs x86 with AVX2 and FMA and a GCC or Clang build; not "
                "available here (use the scalar or automatic path)");
        }
        useVector_ = path != RealtimeEnginePath::scalar && vectorPathAvailable();
        strings_ = &stringTables;
        const generated::RateFilterTables* filters = nullptr;
        for (const generated::RateFilterTables& r : generated::kFilterTables) {
            if (r.sampleRateHz == sampleRateHz) filters = &r;
        }
        const generated::RateSummingTables* summing = nullptr;
        for (const generated::RateSummingTables& r : generated::kSummingTables) {
            if (r.sampleRateHz == sampleRateHz) summing = &r;
        }
        if (filters == nullptr || summing == nullptr) {
            throw std::invalid_argument("a-type encoder (real-time): no generated tables at " + std::to_string(sampleRateHz) +
                                        " Hz (generated: 44100, 48000, 64000, 88200, 96000, 176400, 192000, 320000 Hz)");
        }
        int configuration = -1;
        for (int c = 0; c < generated::kLineConfigurationCount; ++c) {
            bool same = true;
            for (int b = 0; b < 4; ++b) {
                same = same && generated::kLineConfigurationBandsOn[c][b] == bandsOn[static_cast<std::size_t>(b)];
            }
            if (same) configuration = c;
        }
        if (configuration < 0) {
            std::string named;
            for (int b = 0; b < 4; ++b) named += bandsOn[static_cast<std::size_t>(b)] ? "1" : "0";
            throw std::invalid_argument("a-type encoder (real-time): bands on " + named +
                                        " (bands 1-4) has no generated line configuration (the generated "
                                        "tables should hold all 16 band combinations)");
        }
        bandsOn_ = bandsOn;
        lowPass_.prepare(filters->inputLowPass);
        for (int b = 0; b < 4; ++b) {
            bandFilters_[static_cast<std::size_t>(b)].prepare(filters->bandFilter[b]);
            compressors_[static_cast<std::size_t>(b)].prepare(b + 1, sampleRateHz, limiterTables, stringTables, options);
        }
        summing_ = summing;
        lineTable_ = &summing->line[configuration];
        line_.prepare(*lineTable_);
        addition_.prepare(summing->addition);
        fadeTotal_ = 0;
        fadeDone_ = 0;
        pin8Index_ = summing->addition.pin8;
        tp61Index_ = summing->addition.tp61;
        bandGains_.fill(1.0);
        amount_ = 1.0;
        timing_ = 1.0;
        constants_ = vectorLaneConstants(lanes());
        status_ = EncoderStatus{SolveStatus{SolveFailure::none, 0, 0, 0, -1, ResidualCheck{}, 0.0}};
        rest_.lowPass = lowPass_;
        rest_.bandFilters = bandFilters_;
        rest_.compressors = compressors_;
        rest_.status = status_;
    }

    // The engine's state at the end of prepare (design §8: the failure handling's rest copy).
    struct RestState {
        GeneratedFilter lowPass{};
        std::array<GeneratedFilter, 4> bandFilters{};
        std::array<Compressor, 4> compressors{};
        EncoderStatus status{};
    };
    const RestState& restState() const noexcept { return rest_; }

    // Copies the rest state back: no solve, no allocation. The hooks' settings carry over (band
    // gains, Amount, the timing factor re-applied to the restored capacitors, the links), and so
    // does the band set: the summing networks restart at rest in the current one (a crossfade in
    // progress ends there).
    void restoreRest() noexcept {
        std::array<double, 4> links{};
        for (std::size_t b = 0; b < 4; ++b) links[b] = compressors_[b].linkedControlVolts();
        lowPass_ = rest_.lowPass;
        bandFilters_ = rest_.bandFilters;
        compressors_ = rest_.compressors;
        status_ = rest_.status;
        if (summing_ != nullptr) {
            line_.prepare(*lineTable_);
            addition_.prepare(summing_->addition);
        }
        fadeTotal_ = 0;
        fadeDone_ = 0;
        for (std::size_t b = 0; b < 4; ++b) {
            compressors_[b].setTimingFactor(timing_);
            compressors_[b].setLinkedControlVolts(links[b]);
        }
    }

    EncoderTaps processSample(double pin10) noexcept {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        if (!status_.ok()) return EncoderTaps{nan, nan, nan};
        const double v33 = lowPass_.step(pin10);
        std::array<double, 4> ys{};
#if ACFX_A_TYPE_ENCODER_VECTOR_PATH
        if (useVector_) {
            std::array<double, 4> xs{};
            for (std::size_t b = 0; b < 4; ++b) xs[b] = bandFilters_[b].step(v33);
            lanes::realtimeVectorStep(lanes(), constants_, *strings_, xs.data(), ys.data());
            for (std::size_t b = 0; b < 4; ++b) {
                if (!compressors_[b].status().ok()) {
                    status_.first = compressors_[b].status();
                    return EncoderTaps{nan, nan, nan};
                }
            }
            return flushAndCombine(v33, ys);
        }
#endif
        for (std::size_t b = 0; b < 4; ++b) {
            ys[b] = compressors_[b].step(bandFilters_[b].step(v33));
            if (!compressors_[b].status().ok()) {
                status_.first = compressors_[b].status();
                return EncoderTaps{nan, nan, nan};
            }
        }
        return flushAndCombine(v33, ys);
    }

    // The engine's hooks for the core effect (plan 2026-12-17, Task 3). prepare() sets each to its
    // reference position. Each setter refuses (false, nothing changed) a value outside its domain.
    //
    // Band output gain (band 1-4): the factor on y_n as it enters the summing line; finite, >= 0.
    [[nodiscard]] bool setBandOutputGain(int band, double gain) noexcept {
        if (band < 1 || band > 4 || !std::isfinite(gain) || gain < 0.0) return false;
        bandGains_[static_cast<std::size_t>(band - 1)] = gain;
        return true;
    }
    // A band's output gain (band 1-4; quiet NaN otherwise).
    double bandOutputGain(int band) const noexcept {
        return band < 1 || band > 4 ? std::numeric_limits<double>::quiet_NaN() : bandGains_[static_cast<std::size_t>(band - 1)];
    }

    // Amount: the factor on the tp61 term of pin 4 (design §4.2), in [0, 1]. The detectors read the
    // compressors' outputs before it, so it never changes a control voltage.
    [[nodiscard]] bool setAmount(double amount) noexcept {
        if (!(amount >= 0.0 && amount <= 1.0)) return false;
        amount_ = amount;
        return true;
    }
    double amount() const noexcept { return amount_; }

    // The detector timing factor (design decision 7), in [0.25, 4]: every band's smoothing
    // capacitors Cn06 and Cn10 scaled by t (RealtimeDetectorCore::setTimingFactor), between samples,
    // the capacitor voltages carried over.
    [[nodiscard]] bool setTimingFactor(double t) noexcept {
        if (!(t >= 0.25 && t <= 4.0)) return false;
        timing_ = t;
        for (Compressor& c : compressors_) c.setTimingFactor(t);
        return true;
    }
    double timingFactor() const noexcept { return timing_; }

    // The linked control voltage of a band (1-4; design decision 6, §7): its attenuator takes
    // max(Vc_own, vcOther) from the next sample on, on both paths. Quiet NaN unlinks (the
    // default); an infinite value is refused. The effect passes the other channel's committed
    // control voltage of the previous sample (R7).
    [[nodiscard]] bool setLinkedControlVolts(int band, double vcOther) noexcept {
        if (band < 1 || band > 4 || std::isinf(vcOther)) return false;
        compressors_[static_cast<std::size_t>(band - 1)].setLinkedControlVolts(vcOther);
        return true;
    }
    // A band's linked control voltage (quiet NaN when unlinked or for a band outside 1-4).
    double linkedControlVolts(int band) const noexcept {
        return band < 1 || band > 4 ? std::numeric_limits<double>::quiet_NaN()
                                    : compressors_[static_cast<std::size_t>(band - 1)].linkedControlVolts();
    }

    // The band set (design §6, R6): only the summing line changes; every compressor runs on. The
    // new band set's line network starts from rest beside the old one, and on the j-th sample
    // after the call (j = 1..crossfadeSamples) the addition network's input is old + (j/N)·(new −
    // old); from j = N on the new network runs alone (N = 0: at once). Refused (false, nothing
    // changed) while a crossfade runs, for a negative N, or before prepare. The current mask is a
    // no-op (true). controlVolts() reports a band that is off as NaN from the call on.
    [[nodiscard]] bool setBandMask(const std::array<bool, 4>& bandsOn, int crossfadeSamples) noexcept {
        if (summing_ == nullptr || fadeTotal_ > 0 || crossfadeSamples < 0) return false;
        if (bandsOn == bandsOn_) return true;
        int configuration = -1;
        for (int c = 0; c < generated::kLineConfigurationCount; ++c) {
            bool same = true;
            for (int b = 0; b < 4; ++b) same = same && generated::kLineConfigurationBandsOn[c][b] == bandsOn[static_cast<std::size_t>(b)];
            if (same) configuration = c;
        }
        if (configuration < 0) return false;
        bandsOn_ = bandsOn;
        lineTable_ = &summing_->line[configuration];
        lineNext_.prepare(*lineTable_);
        if (crossfadeSamples == 0) {
            line_ = lineNext_;
        } else {
            fadeTotal_ = crossfadeSamples;
            fadeDone_ = 0;
        }
        return true;
    }
    const std::array<bool, 4>& bandsOn() const noexcept { return bandsOn_; }
    bool lineCrossfading() const noexcept { return fadeTotal_ > 0; }

    // A band's running control voltage (band 1-4), on or off (R6: every compressor runs); quiet
    // NaN for a band outside 1-4 or after the band's failure. For the stereo link.
    double bandControlVolts(int band) const noexcept {
        return band < 1 || band > 4 ? std::numeric_limits<double>::quiet_NaN()
                                    : compressors_[static_cast<std::size_t>(band - 1)].controlVolts();
    }
    // A band's attenuator factor at its effective control voltage (band 1-4, on or off): the
    // band's running control voltage, or its linked control voltage when that is higher (the
    // attenuator's own rule, realtime-band-compressor.h; a NaN link is no link). 1 at the band's
    // baseline control voltage (rest), falling towards 0 as the compressor acts; quiet NaN for a
    // band outside 1-4 or after the band's failure. Read-only, for metering.
    double bandAttenuatorFactor(int band) const noexcept {
        if (band < 1 || band > 4) return std::numeric_limits<double>::quiet_NaN();
        const Compressor& c = compressors_[static_cast<std::size_t>(band - 1)];
        const double vc = c.controlVolts(), linked = c.linkedControlVolts();
        return c.attenuatorFactor(linked > vc ? linked : vc);
    }
    // Samples rescued since prepare or the last restoreRest, over the four bands.
    std::int64_t rescues() const noexcept {
        std::int64_t n = 0;
        for (const Compressor& c : compressors_) n += c.stats().rescues;
        return n;
    }

    // Whether prepare chose the vector path.
    bool vectorPath() const noexcept { return useVector_; }

    // processSample() over a block of any length. Precondition, checked once per block before the
    // loop: pin10 and the three tap spans have the same length. If they do not, nothing is
    // processed (the state is untouched), every element of every tap span is quiet NaN, and the
    // call returns false; otherwise it returns true. No block is truncated.
    [[nodiscard]] bool process(span<const double> pin10, span<double> tp33, span<double> pin8, span<double> pin4) noexcept {
        const std::size_t n = pin10.size();
        if (tp33.size() != n || pin8.size() != n || pin4.size() != n) {
            const double nan = std::numeric_limits<double>::quiet_NaN();
            for (double& v : tp33) v = nan;
            for (double& v : pin8) v = nan;
            for (double& v : pin4) v = nan;
            return false;
        }
        for (std::size_t i = 0; i < n; ++i) {
            const EncoderTaps t = processSample(pin10[i]);
            tp33[i] = t.tp33;
            pin8[i] = t.pin8;
            pin4[i] = t.pin4;
        }
        return true;
    }

    // A band's control voltage (band 1-4); quiet NaN for a band that is off or after a failure.
    double controlVolts(int band) const noexcept {
        const std::size_t b = static_cast<std::size_t>(band - 1);
        if (band < 1 || band > 4 || !bandsOn_[b] || !status_.ok()) return std::numeric_limits<double>::quiet_NaN();
        return compressors_[b].controlVolts();
    }

    const EncoderStatus& status() const noexcept { return status_; }
    // Every state value of the engine, read-only: the filters, the four bands, the summing
    // networks (the tests' check of the subnormal flush).
    template <class F>
    void visitState(F&& f) const {
        lowPass_.visitState(f);
        for (const GeneratedFilter& g : bandFilters_) g.visitState(f);
        for (const Compressor& c : compressors_) c.visitState(f);
        line_.visitState(f);
        if (fadeTotal_ > 0) lineNext_.visitState(f);
        addition_.visitState(f);
    }

    // A band's compressor (band 1-4; throws std::out_of_range otherwise), for its stats and state.
    // Every band's compressor runs, an off band's included (R6). Not for the audio path.
    const Compressor& compressor(int band) const {
        if (band < 1 || band > 4) {
            throw std::out_of_range("a-type encoder (real-time): no compressor for band " + std::to_string(band) +
                                    " (bands 1-4)");
        }
        return compressors_[static_cast<std::size_t>(band - 1)];
    }

private:
    // The subnormal flush (subnormal-flush.h; operator amendment 2026-12-17): every state value
    // and every result below the smallest normal double becomes zero, so silence never leaves the
    // engine running on subnormals; bit for bit unchanged wherever none arises.
    EncoderTaps flushAndCombine(double v33, std::array<double, 4>& ys) noexcept {
        lowPass_.flushSubnormalState();
        flushSubnormal(v33);
        for (std::size_t b = 0; b < 4; ++b) {
            bandFilters_[b].flushSubnormalState();
            compressors_[b].flushSubnormalState();
            flushSubnormal(ys[b]);
        }
        EncoderTaps t = combine(v33, ys);
        line_.flushSubnormalState();
        if (fadeTotal_ > 0) lineNext_.flushSubnormalState();
        addition_.flushSubnormalState();
        flushSubnormal(t.tp33);
        flushSubnormal(t.pin8);
        flushSubnormal(t.pin4);
        return t;
    }

    // The summing networks and the taps from the bands' outputs.
    EncoderTaps combine(double v33, std::array<double, 4>& ys) noexcept {
        for (std::size_t b = 0; b < 4; ++b) ys[b] *= bandGains_[b];
        line_.step(ys.data());
        double lineIn = line_.voltage(line_.table().line);
        if (fadeTotal_ > 0) {
            lineNext_.step(ys.data());
            const double fresh = lineNext_.voltage(lineNext_.table().line);
            if (++fadeDone_ < fadeTotal_) {
                lineIn = lineIn + (static_cast<double>(fadeDone_) / fadeTotal_) * (fresh - lineIn);
            } else {
                lineIn = fresh;
                line_ = lineNext_;
                fadeTotal_ = 0;
                fadeDone_ = 0;
            }
        }
        addition_.step(&lineIn);
        // Amount (design §4.2) on the tp61 term; applied to tp61 itself, so that at 1 the pin 4
        // expression is the engine's own, contracted or not.
        const double tp61 = amount_ * addition_.voltage(tp61Index_);
        return EncoderTaps{v33, addition_.voltage(pin8Index_),
                           generated::kOutputSumGain * (v33 + generated::kOutputSumRecordScale * tp61)};
    }
    // The four bands as the vector path's lanes (every compressor runs, R6), built per call so a
    // copied encoder never points into another.
    std::array<RealtimeLaneCompressor*, 4> lanes() noexcept {
        std::array<RealtimeLaneCompressor*, 4> l{};
        for (std::size_t b = 0; b < 4; ++b) l[b] = &compressors_[b];
        return l;
    }

    std::array<bool, 4> bandsOn_{};
    std::array<double, 4> bandGains_{1.0, 1.0, 1.0, 1.0};
    double amount_ = 1.0;
    double timing_ = 1.0;
    bool useVector_ = false;
    const StringTables* strings_ = nullptr;
    VectorLaneConstants constants_{};
    GeneratedFilter lowPass_{};
    std::array<GeneratedFilter, 4> bandFilters_{};
    std::array<Compressor, 4> compressors_{};
    const generated::RateSummingTables* summing_ = nullptr;
    const generated::SummingTable* lineTable_ = nullptr;
    SummingStepper line_{};
    SummingStepper lineNext_{};
    SummingStepper addition_{};
    int fadeTotal_ = 0;
    int fadeDone_ = 0;
    int pin8Index_ = 0;
    int tp61Index_ = 0;
    EncoderStatus status_{};
    RestState rest_{};
};

}  // namespace acfx::a_type_encoder
