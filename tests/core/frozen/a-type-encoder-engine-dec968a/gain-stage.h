// FROZEN COPY of core/labs/a-type-encoder/gain-stage.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// gain-stage.h: one band's gain stage in the A-type encoder lab: the FET attenuator's law, the
// in-band limiter (a static clipper read from limiter-tables.h) and the make-up section.
//
// Models (tools/a-type-encoder-research/src/gain-law.ts gateSourceVolts, rawAttenuator,
//   attenuatorFactor; gain-element.ts channelResistance, attenuatorGain; limiter-table.ts clip;
//   compressor-sim.ts createCompressor's g0 and make-up section):
//   - attenuatorFactor(Vc): the attenuator's gain at control voltage Vc over its gain at
//     baselineControlV. Vgs = gateScale·Vc − sourceVolts per FET (Qn01 scale 1, Qn02
//     Rn10/(Rn10 + Rn11 ∥ Rn12)); Rds = Rs + r0/(1 − Vgs/Vp) while 1 − Vgs/Vp > 0, open (infinite)
//     at or below pinch-off; H = [Z_mid/(Rn06 + Z_mid)]·[Rds2/(Rn08 + Rds2)] with
//     Z_mid = (Rn07 + Rds1) ∥ (Rn08 + Rds2), an open leg dropping out;
//   - clip(Vth): the limiter's node voltage, |Vth| located by binary search in the band's drive
//     table and linearly interpolated, odd in Vth. A drive beyond the table's top (or NaN) is
//     decision 7's "limiter drive beyond the table": recorded by value (the first such drive),
//     and clip returns quiet NaN;
//   - g0 = 10^(baselineGainDb1k/20)/smallSignalGain (the stage's small-signal gain at the
//     baseline referred through the clipper's gain at 0);
//   - the make-up section M̂(z) (generated, the bilinear of M(s)/|M(1 kHz)|, at most second order)
//     in direct form II transposed: makeupTrial(u) = b0·u + z1 (the section's output for input u,
//     state unchanged); makeupAccept(u) advances z1, z2 as the reference does.
// Omits: the gain-law fit (the parameters are generated); Qn05's base current; the limiter's
//   frequency dependence (static in band, as the reference).
// Real-time: prepare() throws (a band outside 1-4, a rate with no generated tables, tables not
//   built, a make-up section above second order); everything else allocates, locks and throws
//   nothing. Before prepare() every output is quiet NaN (no value fabricated). The stage reads the
//   LimiterTables it was prepared with by reference, so they must outlive it (decision 4(a): built
//   once per process, shared read-only).

#include "core/frozen/a-type-encoder-engine-dec968a/a-type-encoder-card-parameters.h"
#include "core/frozen/a-type-encoder-engine-dec968a/a-type-encoder-filter-tables.h"
#include "core/frozen/a-type-encoder-engine-dec968a/limiter-tables.h"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

class GainStage {
public:
    void prepare(int band, double sampleRateHz, const LimiterTables& tables) {
        if (band < 1 || band > 4) {
            throw std::invalid_argument("a-type encoder gain stage: band " + std::to_string(band) + " is not 1-4");
        }
        const generated::RateFilterTables* rate = nullptr;
        for (const generated::RateFilterTables& r : generated::kFilterTables) {
            if (r.sampleRateHz == sampleRateHz) {
                rate = &r;
            }
        }
        if (rate == nullptr) {
            throw std::invalid_argument("a-type encoder gain stage: no generated make-up tables at " +
                                        std::to_string(sampleRateHz) + " Hz (generated: 44100, 48000, 64000, 96000, 192000, 320000 Hz)");
        }
        if (!tables.built()) {
            throw std::invalid_argument("a-type encoder gain stage: band " + std::to_string(band) +
                                        " prepared with limiter tables not built");
        }
        const generated::DigitalFilterTable& m = rate->makeup[band - 1];
        if (m.order > 2) {
            throw std::invalid_argument("a-type encoder gain stage: band " + std::to_string(band) +
                                        " make-up section of order " + std::to_string(m.order) + ", expected at most 2");
        }
        p_ = &generated::kBandParameters[band - 1];
        table_ = &tables.band(band);
        b0_ = m.b[0];
        b1_ = m.b[1];
        b2_ = m.b[2];
        a1_ = m.a[1];
        a2_ = m.a[2];
        z1_ = 0.0;
        z2_ = 0.0;
        baselineRaw_ = rawAttenuator(p_->baselineControlV);
        g0_ = std::pow(10.0, p_->baselineGainDb1k / 20.0) / table_->smallSignalGain;
        limiterFailed_ = false;
        failedDrive_ = 0.0;
    }

    double attenuatorFactor(double controlV) const noexcept {
        if (p_ == nullptr) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        return rawAttenuator(controlV) / baselineRaw_;
    }

    double clip(double vth) noexcept {
        if (table_ == nullptr) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        const double a = std::fabs(vth);
        const std::vector<double>& d = table_->drive;
        const std::size_t last = d.size() - 1;
        if (!(a <= d[last])) {
            if (!limiterFailed_) {
                limiterFailed_ = true;
                failedDrive_ = vth;
            }
            return std::numeric_limits<double>::quiet_NaN();
        }
        std::size_t lo = 0;
        std::size_t hi = last;
        while (hi - lo > 1) {
            const std::size_t mid = (lo + hi) >> 1;
            if (d[mid] <= a) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        const double d0 = d[lo];
        const double d1 = d[hi];
        const double v0 = table_->node[lo];
        const double v1 = table_->node[hi];
        const double v = v0 + ((v1 - v0) * (a - d0)) / (d1 - d0);
        return vth < 0.0 ? -v : v;
    }

    double g0() const noexcept {
        return g0_;
    }

    double makeupTrial(double u) const noexcept {
        return b0_ * u + z1_;
    }

    void makeupAccept(double u) noexcept {
        const double out = b0_ * u + z1_;
        z1_ = b1_ * u - a1_ * out + z2_;
        z2_ = b2_ * u - a2_ * out;
    }

    // Decision 7: whether a drive beyond the limiter table was seen, and the first such drive.
    bool limiterFailed() const noexcept {
        return limiterFailed_;
    }

    double failedDrive() const noexcept {
        return failedDrive_;
    }

private:
    static double channelResistance(double r0, double vp, double vgs, double rs) noexcept {
        const double x = 1.0 - vgs / vp;
        return x > 0.0 ? rs + r0 / x : std::numeric_limits<double>::infinity();
    }

    double rawAttenuator(double controlV) const noexcept {
        const double inf = std::numeric_limits<double>::infinity();
        const double vgs1 = p_->gateScaleQn01 * controlV - p_->sourceVoltsQn01;
        const double vgs2 = p_->gateScaleQn02 * controlV - p_->sourceVoltsQn02;
        const double rds1 = channelResistance(p_->r0Ohm, p_->pinchOffV, vgs1, p_->seriesOhm);
        const double rds2 = channelResistance(p_->r0Ohm, p_->pinchOffV, vgs2, p_->seriesOhm);
        const double shunt2 = rds2 == inf ? 1.0 : rds2 / (p_->r08 + rds2);
        const double leg1 = p_->r07 + rds1;
        const double leg2 = rds2 == inf ? inf : p_->r08 + rds2;
        const double zMid = leg1 == inf ? leg2 : leg2 == inf ? leg1 : (leg1 * leg2) / (leg1 + leg2);
        const double first = zMid == inf ? 1.0 : zMid / (p_->r06 + zMid);
        return first * shunt2;
    }

    const generated::BandParameters* p_ = nullptr;
    const LimiterTable* table_ = nullptr;
    // Quiet NaN until prepare(), so an unprepared stage's outputs are NaN.
    double b0_ = std::numeric_limits<double>::quiet_NaN(), b1_ = std::numeric_limits<double>::quiet_NaN(),
           b2_ = std::numeric_limits<double>::quiet_NaN(), a1_ = std::numeric_limits<double>::quiet_NaN(),
           a2_ = std::numeric_limits<double>::quiet_NaN();
    double z1_ = 0.0, z2_ = 0.0;
    double baselineRaw_ = std::numeric_limits<double>::quiet_NaN();
    double g0_ = std::numeric_limits<double>::quiet_NaN();
    bool limiterFailed_ = false;
    double failedDrive_ = 0.0;
};

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a
