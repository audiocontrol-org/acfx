// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// realtime-gain-stage.h: one band's gain stage for the real-time engine's joint solve (split from
// realtime-band-compressor.h, review of the core effect plan's Task 3, 2026-12-17; plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 4).
//
// Models:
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
// Omits: the loop law and the solve (realtime-band-compressor.h).
// Real-time: prepare() throws as the lab's GainStage does; every other member allocates, locks and
//   throws nothing. The limiter tables are read by reference and must outlive the stage.
// Reference: gain-stage.h.

#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "primitives/a-type-encoder/gain-stage.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace acfx::a_type_encoder {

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
    void flushSubnormalState() noexcept { gain_.flushSubnormalState(); }
    template <class F>
    void visitState(F&& f) const {
        gain_.visitState(f);
    }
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

}  // namespace acfx::a_type_encoder
