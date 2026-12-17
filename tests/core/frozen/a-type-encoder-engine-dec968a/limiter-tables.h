// FROZEN COPY of core/labs/a-type-encoder/limiter-tables.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// limiter-tables.h: the A-type encoder lab's in-band limiter, tabulated once per band.
//
// Models (tools/a-type-encoder-research/src/limiter.ts limiterNetwork, pairCurrent,
//   terminalCurrent, bisect; limiter-table.ts limiterTable): the make-up amplifier's output drives
//   Qn05's base through the Thevenin source Rth = Rn19 ∥ Rn20 (generated limiterRthOhm), loaded by
//   the antiparallel 1N914 pair Dn00-Dn01, each with its series resistance. The clipper maps the
//   drive Vth to the node voltage v with Vth = v + Rth·(I(v) − I(−v)), explicit in v, so the table
//   is built on a grid of v: 16001 nodes from 0 to 0.8 V; each terminal current at v > 0 by 200
//   bisections of vj + RS·I(vj) = v on [0, v] (I(vj) = IS·expm1(vj/(N·V_T))), at v ≤ 0 the
//   junction law alone. smallSignalGain = 1/(drive[1]/h), h = 0.8/16000 (dv/dVth at 0 by the
//   first step).
// Decision 4(a) of plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md: the tables
//   are built once per process (build(), about 0.1 s per band), then read-only, shared by every
//   gain stage (GainStage::prepare takes them by reference).
// Omits: Qn05's base current (the reference neglects it); the limiter's knee and the sine
//   compression used by the gain-law fit (limiter.ts limiterKnee, limiter-table.ts
//   sineCompressionDb); the bisection's bracket check (the bracket [0, v] always straddles the
//   root here, as the reference's never throws on it).
// Real-time: build() allocates and may throw; band() allocates nothing and throws nothing once
//   built. Reading a band before build() throws std::logic_error naming it.

#include "core/frozen/a-type-encoder-engine-dec968a/a-type-encoder-card-parameters.h"

#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

struct LimiterTable {
    int band = 0;
    std::vector<double> drive;  // Vth at each node (increasing)
    std::vector<double> node;   // the node voltages, 0 to 0.8 V
    double smallSignalGain = 0.0;
};

namespace limiter_detail {

inline constexpr double kNodeTopV = 0.8;
inline constexpr int kNodeSteps = 16000;

// diode.ts diodeCurrent for the 1N914 stand-in (no recombination term).
inline double diodeCurrent(double vj) noexcept {
    const generated::DiodeParameters& m = generated::kDiode1N914;
    return m.is * std::expm1(vj / (m.n * generated::kThermalVoltage));
}

// limiter.ts bisect on f(x) = x + RS·I(x) − v over [0, v], v > 0, 200 halvings.
inline double terminalJunction(double v) noexcept {
    const double rs = generated::kDiode1N914.rs;
    const auto f = [&](double x) { return x + rs * diodeCurrent(x) - v; };
    double a = 0.0;
    double b = v;
    double fa = f(a);
    for (int i = 0; i < 200; ++i) {
        const double m = 0.5 * (a + b);
        const double fm = f(m);
        if (fm == 0.0) {
            return m;
        }
        if (fa * fm < 0.0) {
            b = m;
        } else {
            a = m;
            fa = fm;
        }
    }
    return 0.5 * (a + b);
}

inline double terminalCurrent(double v) noexcept {
    if (v <= 0.0) {
        return diodeCurrent(v);
    }
    return diodeCurrent(terminalJunction(v));
}

// The net current into the antiparallel pair at node voltage v.
inline double pairCurrent(double v) noexcept {
    return terminalCurrent(v) - terminalCurrent(-v);
}

}  // namespace limiter_detail

class LimiterTables {
public:
    void build() {
        for (int band = 1; band <= 4; ++band) {
            LimiterTable& t = tables_[static_cast<std::size_t>(band - 1)];
            const double rth = generated::kBandParameters[band - 1].limiterRthOhm;
            t.band = band;
            t.node.assign(limiter_detail::kNodeSteps + 1, 0.0);
            t.drive.assign(limiter_detail::kNodeSteps + 1, 0.0);
            for (int i = 0; i <= limiter_detail::kNodeSteps; ++i) {
                const double v = (limiter_detail::kNodeTopV * i) / limiter_detail::kNodeSteps;
                t.node[static_cast<std::size_t>(i)] = v;
                t.drive[static_cast<std::size_t>(i)] = v + rth * limiter_detail::pairCurrent(v);
            }
            const double h = limiter_detail::kNodeTopV / limiter_detail::kNodeSteps;
            const double slope = t.drive[1] / h;
            t.smallSignalGain = 1.0 / slope;
        }
        built_ = true;
    }

    bool built() const noexcept {
        return built_;
    }

    const LimiterTable& band(int band) const {
        if (!built_) {
            throw std::logic_error("a-type encoder limiter tables: band " + std::to_string(band) +
                                   " read before build()");
        }
        if (band < 1 || band > 4) {
            throw std::invalid_argument("a-type encoder limiter tables: band " + std::to_string(band) +
                                        " is not 1-4");
        }
        return tables_[static_cast<std::size_t>(band - 1)];
    }

private:
    std::array<LimiterTable, 4> tables_{};
    bool built_ = false;
};

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a
