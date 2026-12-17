// FROZEN COPY of core/labs/a-type-encoder/string-tables.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// string-tables.h: the detector's three junction strings as tabulated one-port laws, for the
// real-time engine (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md,
// Task 2; design docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md §4).
//
// Models: each string's common current I(v) and its slope dI/dv at the string's terminal voltage v.
//   - The strings: the pre-integrator pair Dn04-Dn05 (tp67 to tp66), the attack string Dn06-Dn07
//     (tp65 to the line) and the release Dn08 (the line to tp65), each with its summed rs, as
//     detector-elements.h's JunctionString defines them. They are the same in every band (the
//     junction laws are global), so one set of tables serves all four.
//   - The exact law (exactStringLaw): I is the lab's own seriesCurrent (detector-elements.h). The
//     slope is the implicit derivative of the same equation seriesCurrent solves,
//     u + rs·I + n·Vt·log1p(I/IS_other) = v, with I = I_ref(u):
//       1/G = 1/g_ref(u) + rs + n·Vt/(IS_other + I)   (the last term only with a second junction),
//     u being the reference junction's voltage at I: for a junction without a recombination term
//     g_ref = (IS + I)/(n·Vt) directly; with one (the SFD108), u is recovered by a safeguarded
//     Newton solve of I_ref(u) = I on seriesCurrent's own bracket (between 0 and v), started from
//     the smaller single-term inversion (referenceJunctionVoltage). A recovery that does not
//     converge gives NaN for the slope, never an unconverged value.
//   - The tables: I and G at nodes spaced kStringTableStepVolts apart over the range below, read by
//     cubic Hermite interpolation (value and slope at both ends of the interval); and two coarse
//     grids at kStringOuterStepVolts from the range's ends out to ±kStringOuterRangeVolts (700 V),
//     the same interpolation (operator, 2026-12-16: two resolutions, after Task 7's worst block,
//     where out-of-range evaluations at 1–3 µs each were half the cost). Measured current error:
//     about 1e-12 relative in the coarse grids, under the same 1e-6 target (the test).
//
// The range: a sizing rule, not a bound (operator, 2026-12-16; the rail from card-values.json
//   directly, rail_18v, because the generated card parameters do not carry it and the lab's
//   headers stay unchanged):
//   - The card runs from one supply, V_S = 18 V (rail_18v) above ground. The tables are sized to
//     ±(2·V_S + 4 V) = ±40 V (kStringRangeVolts): twice the supply span, the swing a rail-bounded
//     source could put across a string through one coupling capacitor, plus a margin. This sizes
//     the tables; it does not bound the model. The model's drive is not rail-bounded (the drive
//     law has no rail), and Cn06 is a hold capacitor that integrates charge, so the voltage
//     across a string can exceed ±40 V (above-rail inputs, long loud holds).
//   - Measured extremes beside it (the feasibility investigation, 2026-12-16): pre −0.65 to
//     1.36 V; attack −0.58 to 23.3 V (the encoder at 48 kHz, 15 kHz, +9.5 dBV); release −23.3 to
//     0.58 V; the lab's anode-side rectifier voltage reached −35.7 V (not a string).
//   - The coarse grids cover the stress set's measured out-of-range string voltages (up to 653 V).
//   - Beyond ±700 V the exact law is evaluated (decision 5 of the design): a documented part
//     of the method, never an extrapolation, and counted. Its cost is seriesCurrent's solve (up to
//     500 iterations) plus, for the attack string, the junction-voltage recovery (up to 100), for
//     up to three strings per evaluation: plan Task 7 carries it into the guaranteed worst sample.
// Counting: the tables are shared read-only; each caller passes its own StringTableStats, which
//   counts out-of-range evaluations, non-finite inputs (a NaN or infinite v returns NaN for both
//   current and slope, counted, without throwing) and out-of-range evaluations whose exact law
//   gave a non-finite current or slope (a recovery that did not converge), counted.
// Omits: any per-band difference (there is none); the junction voltages inside a string (the
//   engine keeps no string internals); temperature.
// Real-time: build() allocates and may throw. eval() and exactStringLaw() allocate, lock and throw
//   nothing; eval() outside the range costs a seriesCurrent solve (and, for the attack string, the
//   junction-voltage recovery). pre(), attack() and release() throw std::logic_error before
//   build(); the per-sample path uses the unchecked accessors (preTable() and so on), its
//   callers having checked built() at prepare.
// Reference: detector-elements.h (JunctionString, seriesCurrent, detectorElementsForBand);
//   docs/a-type-encoder/research/data/card-values.json rail_18v.

#include "core/frozen/a-type-encoder-engine-dec968a/detector-elements.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// card-values.json rail_18v: the card's single supply above ground (the test checks the file).
inline constexpr double kSupplySpanVolts = 18.0;
inline constexpr double kStringRangeMarginVolts = 4.0;
// Each table spans [−kStringRangeVolts, +kStringRangeVolts]: ±(2·V_S + margin) = ±40 V.
inline constexpr double kStringRangeVolts = 2.0 * kSupplySpanVolts + kStringRangeMarginVolts;
// The node spacing (Task 2: the measured relative current error stays ≤ 1e-6; see the test).
inline constexpr double kStringTableStepVolts = 0.005;
// The coarse regions (operator, 2026-12-16, after Task 7's worst block): from ±kStringRangeVolts out
// to ±kStringOuterRangeVolts on each side, at kStringOuterStepVolts. The stress set's out-of-range
// string voltages reached 653 V (measured); beyond the law is nearly linear, so 0.5 V spacing keeps
// the measured current error near 1e-12 relative (the test), far under the 1e-6 target.
inline constexpr double kStringOuterRangeVolts = 700.0;
inline constexpr double kStringOuterStepVolts = 0.5;

struct StringLawSample {
    double current;      // A
    double conductance;  // dI/dv, S
};

// One caller's counts (never kept in the shared tables).
struct StringTableStats {
    long outOfRange = 0;  // evaluations beyond ±kStringRangeVolts, by the exact law
    long nonFinite = 0;   // NaN or infinite inputs
    long nonFiniteLaw = 0;  // out-of-range evaluations whose exact law was not finite
};

namespace string_tables_detail {

// The reference junction's voltage u with I_ref(u) = current, for a junction with a recombination
// term (I_ref = IS·expm1(u/(n·Vt)) + ISR·expm1(u/(nr·Vt))), on seriesCurrent's bracket (between 0
// and v). Each term alone reaches the current at or above the root, so Newton starts from the
// smaller single-term inversion and, the law being convex and increasing, descends monotonically;
// bisection guards a step that leaves the bracket. Quiet NaN if it has not converged in 100 steps.
inline double referenceJunctionVoltage(const Diode& d, double current, double v) noexcept {
    double lo = v < 0.0 ? v : 0.0;
    double hi = v > 0.0 ? v : 0.0;
    double u = hi;
    if (current > -d.Is) u = std::fmin(u, d.n * d.Vt * std::log1p(current / d.Is));
    if (current > -d.Isr) u = std::fmin(u, d.nr * d.Vt * std::log1p(current / d.Isr));
    if (!(u > lo && u < hi)) u = 0.5 * (lo + hi);
    for (int it = 0; it < 100; ++it) {
        const DiodeSample s = d.evaluateJunction(u);
        const double f = s.current - current;
        if (f == 0.0) return u;
        if (f < 0.0) lo = u; else hi = u;
        const double newton = u - f / s.conductance;
        const double next = std::isfinite(newton) && newton > lo && newton < hi ? newton : 0.5 * (lo + hi);
        if (next == u || std::fabs(next - u) < 1e-15 * (1.0 + std::fabs(u))) return next;
        u = next;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

}  // namespace string_tables_detail

// The string's exact current and slope at v (header): seriesCurrent and its implicit derivative.
// Non-finite v, or a seriesCurrent that fails, gives NaN for both.
inline StringLawSample exactStringLaw(const JunctionString& s, double v) noexcept {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double current = seriesCurrent(s, v, nan);
    if (!std::isfinite(current)) return StringLawSample{nan, nan};
    const Diode& r = s.reference;
    double gRef;
    if (r.Isr == 0.0) {
        gRef = (r.Is + current) / (r.n * r.Vt);
    } else {
        gRef = r.evaluateJunction(string_tables_detail::referenceJunctionVoltage(r, current, v)).conductance;
    }
    double resistance = 1.0 / gRef + s.rs;
    if (s.hasOther) resistance += (s.other.n * s.other.Vt) / (s.other.Is + current);
    return StringLawSample{current, 1.0 / resistance};
}

// One uniform grid of a string law, read by cubic Hermite interpolation (header).
class UniformStringGrid {
public:
    // Tabulates s at nodes lo, lo + step, ..., hi (hi − lo a whole number of steps).
    void build(const JunctionString& s, double lo, double hi, double step) {
        const double steps = std::round((hi - lo) / step);
        if (!(step > 0.0) || !(steps >= 1.0) || std::fabs(lo + steps * step - hi) > 1e-9 * step * steps) {
            throw std::invalid_argument("a-type encoder string table: the range is not a whole number of steps");
        }
        lo_ = lo;
        step_ = step;
        last_ = static_cast<std::size_t>(steps);
        hi_ = lo + static_cast<double>(last_) * step;
        current_.assign(last_ + 1, 0.0);
        slope_.assign(last_ + 1, 0.0);
        for (std::size_t k = 0; k <= last_; ++k) {
            const StringLawSample e = exactStringLaw(s, node(k));
            if (!std::isfinite(e.current) || !std::isfinite(e.conductance)) {
                throw std::runtime_error("a-type encoder string table: the exact law is not finite at a node");
            }
            current_[k] = e.current;
            slope_[k] = e.conductance;
        }
    }
    double node(std::size_t k) const noexcept {
        return lo_ + static_cast<double>(k) * step_;
    }
    std::size_t nodeCount() const noexcept {
        return last_ + 1;
    }
    double low() const noexcept {
        return lo_;
    }
    double high() const noexcept {
        return hi_;
    }
    std::size_t bytes() const noexcept {
        return (current_.size() + slope_.size()) * sizeof(double);
    }
    // The raw grid, for the four-lane solve's gathers (realtime-vector-newton.h).
    const double* currentData() const noexcept { return current_.data(); }
    const double* slopeData() const noexcept { return slope_.data(); }
    double step() const noexcept { return step_; }
    std::size_t lastNode() const noexcept { return last_; }
    // Current and slope at v in [low, high].
    StringLawSample interpolate(double v) const noexcept {
        const double x = (v - lo_) / step_;
        std::size_t k = static_cast<std::size_t>(x);
        if (k >= last_) k = last_ - 1;
        const double t = x - static_cast<double>(k);
        const double y0 = current_[k], y1 = current_[k + 1];
        const double m0 = slope_[k] * step_, m1 = slope_[k + 1] * step_;
        const double t2 = t * t, t3 = t2 * t;
        const double current = (2.0 * t3 - 3.0 * t2 + 1.0) * y0 + (t3 - 2.0 * t2 + t) * m0 +
                               (-2.0 * t3 + 3.0 * t2) * y1 + (t3 - t2) * m1;
        const double slope = ((6.0 * t2 - 6.0 * t) * y0 + (3.0 * t2 - 4.0 * t + 1.0) * m0 +
                              (-6.0 * t2 + 6.0 * t) * y1 + (3.0 * t2 - 2.0 * t) * m1) / step_;
        return StringLawSample{current, slope};
    }

private:
    double lo_ = 0.0, hi_ = 0.0, step_ = 1.0;
    std::size_t last_ = 0;
    std::vector<double> current_, slope_;
};

// One string's tables (header): the fine grid over [lo, hi], the coarse grids from outerLo to lo
// and from hi to outerHi; the exact law beyond.
class StringTable {
public:
    void build(const JunctionString& s, double lo, double hi, double step, double outerLo, double outerHi, double outerStep) {
        law_ = s;
        fine_.build(s, lo, hi, step);
        lowSide_.build(s, outerLo, lo, outerStep);
        highSide_.build(s, fine_.high(), outerHi, outerStep);
    }

    // The fine grid's node k (as build() evaluated it), its count and bounds.
    double node(std::size_t k) const noexcept {
        return fine_.node(k);
    }
    std::size_t nodeCount() const noexcept {
        return fine_.nodeCount();
    }
    double low() const noexcept {
        return fine_.low();
    }
    double high() const noexcept {
        return fine_.high();
    }
    // The coarse grids: node k of the high side (from +40 V up) or the low side (from −700 V up).
    double outerNode(bool highSide, std::size_t k) const noexcept {
        return highSide ? highSide_.node(k) : lowSide_.node(k);
    }
    std::size_t outerNodeCount() const noexcept {
        return highSide_.nodeCount();
    }
    double outerLow() const noexcept {
        return lowSide_.low();
    }
    double outerHigh() const noexcept {
        return highSide_.high();
    }
    std::size_t bytes() const noexcept {
        return fine_.bytes() + lowSide_.bytes() + highSide_.bytes();
    }
    // The fine grid itself (the four-lane solve reads it directly when every lane is inside it).
    const UniformStringGrid& fineGrid() const noexcept { return fine_; }

    // Current and slope at v: interpolated within the fine grid (its bounds included) or a coarse
    // grid, the exact law beyond the coarse grids (counted); NaN for both on a non-finite v
    // (counted).
    StringLawSample eval(double v, StringTableStats& stats) const noexcept {
        if (!std::isfinite(v)) {
            ++stats.nonFinite;
            const double nan = std::numeric_limits<double>::quiet_NaN();
            return StringLawSample{nan, nan};
        }
        if (v >= fine_.low() && v <= fine_.high()) return fine_.interpolate(v);
        if (v >= lowSide_.low() && v < fine_.low()) return lowSide_.interpolate(v);
        if (v > fine_.high() && v <= highSide_.high()) return highSide_.interpolate(v);
        ++stats.outOfRange;
        const StringLawSample exact = exactStringLaw(law_, v);
        if (!std::isfinite(exact.current) || !std::isfinite(exact.conductance)) ++stats.nonFiniteLaw;
        return exact;
    }

private:
    JunctionString law_{};
    UniformStringGrid fine_, lowSide_, highSide_;
};

// The three strings' tables, built once per process and shared read-only (like LimiterTables).
class StringTables {
public:
    void build(double step = kStringTableStepVolts) {
        const DetectorElements e = detectorElementsForBand(1);  // the strings are the same in every band
        const double outer = kStringOuterRangeVolts, outerStep = kStringOuterStepVolts;
        pre_.build(e.preString, -kStringRangeVolts, kStringRangeVolts, step, -outer, outer, outerStep);
        attack_.build(e.attackString, -kStringRangeVolts, kStringRangeVolts, step, -outer, outer, outerStep);
        release_.build(e.releaseString, -kStringRangeVolts, kStringRangeVolts, step, -outer, outer, outerStep);
        built_ = true;
    }
    bool built() const noexcept {
        return built_;
    }
    const StringTable& pre() const {
        return checked(pre_, "pre");
    }
    const StringTable& attack() const {
        return checked(attack_, "attack");
    }
    const StringTable& release() const {
        return checked(release_, "release");
    }
    // Unchecked, for the per-sample path: the caller checked built() at prepare.
    const StringTable& preTable() const noexcept {
        return pre_;
    }
    const StringTable& attackTable() const noexcept {
        return attack_;
    }
    const StringTable& releaseTable() const noexcept {
        return release_;
    }
    std::size_t bytes() const noexcept {
        return pre_.bytes() + attack_.bytes() + release_.bytes();
    }

private:
    const StringTable& checked(const StringTable& t, const char* name) const {
        if (!built_) throw std::logic_error(std::string("a-type encoder string tables: the ") + name + " table read before build()");
        return t;
    }
    StringTable pre_, attack_, release_;
    bool built_ = false;
};

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a
