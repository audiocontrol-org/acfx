// junction-laws-test.cpp: the circuit primitives' junction laws (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 5).
//
// Models: (1) Diode's existing evaluate, vCrit and limitJunctionVoltage bit-identical, side by
//   side, to a frozen copy of diode.h from before the extension; (2) the extension itself, every
//   expectation computed here from the law's formula or by central differences: the diode
//   junction law with its recombination term, its limiting constants, the forward and reverse
//   junction limit, and the forward-active BJT law (the A-type encoder reference's Qn09).
// Omits: any circuit solve (the laws are physics only); agreement with the card.
// Reference: tools/a-type-encoder-research/src/diode.ts, junction-newton.ts, qn09.ts and
//   detector-elements-solve.ts (limitJunction); the frozen copy tests/core/frozen/diode-frozen-31ffbc5.h.

#include <doctest/doctest.h>

#include "core/frozen/diode-frozen-31ffbc5.h"
#include "primitives/circuit/models/diode.h"
#include "primitives/circuit/models/forward-active-bjt.h"
#include "primitives/circuit/models/junction-limit.h"

#include <cmath>
#include <cstring>
#include <vector>

namespace {

bool bitEqual(double a, double b) {
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

// The sweep −5..1 V in 10 mV steps, each point formed from its index (no accumulated rounding).
std::vector<double> sweepMinus5To1() {
    std::vector<double> v;
    for (int i = 0; i <= 600; ++i) v.push_back(-5.0 + 0.01 * i);
    return v;
}

// V_T = k·T/q at the reference's nominal 300.15 K (diode.ts THERMAL_VOLTAGE, its constants).
const double kThermalVoltage = 1.380649e-23 * 300.15 / 1.602176634e-19;

bool withinRelative(double got, double want, double tolerance) {
    return std::fabs(got - want) <= tolerance * std::fabs(want);
}

// −2..1 V in 10 mV steps, from the index.
std::vector<double> sweepMinus2To1() {
    std::vector<double> v;
    for (int i = 0; i <= 300; ++i) v.push_back(-2.0 + 0.01 * i);
    return v;
}

// The central difference (f(v + h) − f(v − h))/(2h) of a scalar function of v.
template <class F>
double centralDifference(F f, double v, double h) {
    return (f(v + h) - f(v - h)) / (2.0 * h);
}

// The test's diodes: the reference's 1N914 (no recombination term) and SFD108 (with it).
acfx::Diode diode1N914() {
    acfx::Diode d{acfx::NodeId{1}, acfx::kGround, 4.352e-9, 1.906, kThermalVoltage};
    d.Rs = 0.6458;
    return d;
}

acfx::Diode diodeSfd108() {
    acfx::Diode d{acfx::NodeId{1}, acfx::kGround, 1.943e-5, 2.986, kThermalVoltage};
    d.Isr = 2.787e-6;
    d.nr = 1.954;
    d.Rs = 65.98;
    return d;
}

// The BC169 stand-in (qn09.ts): IS 1.8e-14 A, NF 0.9955, BF 400, ISE 5e-14 A, NE 1.46.
acfx::ForwardActiveBjt bc169() {
    return acfx::ForwardActiveBjt{1.8e-14, 0.9955, 400.0, 5e-14, 1.46, kThermalVoltage};
}

struct DiodeValues {
    double Is, n, Vt;
};

// The diode values the existing circuit tests use (circuit-solver, newton-*, integration-*,
// mna-assembler-companions, the clippers' siliconSignalDiode), and the A-type encoder's 1N914
// and SFD108 main junctions at the reference's V_T.
const DiodeValues kExistingDiodeValues[] = {
    {1.0e-14, 1.0, 0.025852},
    {1.0e-14, 1.0, 0.02585},
    {1.0e-12, 1.0, 0.025852},
    {4.352e-9, 1.906, 1.380649e-23 * 300.15 / 1.602176634e-19},
    {1.943e-5, 2.986, 1.380649e-23 * 300.15 / 1.602176634e-19},
};

}  // namespace

TEST_SUITE("junction laws") {

TEST_CASE("Diode evaluate, vCrit and limitJunctionVoltage are bit-identical to the frozen copy") {
    const std::vector<double> sweep = sweepMinus5To1();
    for (const DiodeValues& d : kExistingDiodeValues) {
        INFO("Is " << d.Is << ", n " << d.n << ", Vt " << d.Vt);
        const acfx::Diode now{acfx::NodeId{1}, acfx::kGround, d.Is, d.n, d.Vt};
        const acfx::frozen_31ffbc5::Diode frozen{acfx::NodeId{1}, acfx::kGround, d.Is, d.n, d.Vt};
        CHECK(bitEqual(now.vte(), frozen.vte()));
        CHECK(bitEqual(now.vCrit(), frozen.vCrit()));
        int mismatches = 0;
        for (const double v : sweep) {
            const acfx::DiodeSample a = now.evaluate(v);
            const acfx::frozen_31ffbc5::DiodeSample b = frozen.evaluate(v);
            if (!bitEqual(a.current, b.current) || !bitEqual(a.conductance, b.conductance)) ++mismatches;
            for (const double vOld : sweep) {
                if (!bitEqual(now.limitJunctionVoltage(v, vOld), frozen.limitJunctionVoltage(v, vOld))) ++mismatches;
            }
        }
        CHECK(mismatches == 0);
    }
}

TEST_CASE("a Diode built with its original five fields keeps the Shockley-only defaults") {
    const acfx::Diode d{acfx::NodeId{1}, acfx::kGround, 1.0e-14, 1.0, 0.025852};
    CHECK(bitEqual(d.Isr, 0.0));
    CHECK(bitEqual(d.nr, 1.0));
    CHECK(bitEqual(d.Rs, 0.0));
}

TEST_CASE("1N914: evaluateJunction is the Shockley law and its derivative") {
    const acfx::Diode d = diode1N914();
    const double nvt = 1.906 * kThermalVoltage;
    for (const double v : sweepMinus2To1()) {
        INFO("vj " << v);
        CHECK(withinRelative(d.evaluateJunction(v).current, 4.352e-9 * std::expm1(v / nvt), 1e-15));
    }
    const auto current = [&](double v) { return d.evaluateJunction(v).current; };
    for (int i = 0; i <= 125; ++i) {
        const double v = -0.25 + 0.01 * i;
        INFO("vj " << v);
        CHECK(withinRelative(d.evaluateJunction(v).conductance, centralDifference(current, v, 1e-6), 1e-6));
    }
}

TEST_CASE("SFD108: evaluateJunction carries both the diffusion and the recombination term") {
    const acfx::Diode d = diodeSfd108();
    const double nvt = 2.986 * kThermalVoltage;
    const double nrvt = 1.954 * kThermalVoltage;
    for (const double v : sweepMinus2To1()) {
        INFO("vj " << v);
        const double want = 1.943e-5 * std::expm1(v / nvt) + 2.787e-6 * std::expm1(v / nrvt);
        CHECK(withinRelative(d.evaluateJunction(v).current, want, 1e-15));
    }
    const auto current = [&](double v) { return d.evaluateJunction(v).current; };
    for (int i = 0; i <= 125; ++i) {
        const double v = -0.25 + 0.01 * i;
        INFO("vj " << v);
        CHECK(withinRelative(d.evaluateJunction(v).conductance, centralDifference(current, v, 1e-6), 1e-6));
    }
}

TEST_CASE("each junction's limiting constants: the steeper exponential and vcrit from the summed saturation currents") {
    const auto vcrit = [](double nvt, double isat) { return nvt * std::log(nvt / (std::sqrt(2.0) * isat)); };

    const acfx::JunctionLimit d1 = diode1N914().junctionLimit();
    const double nvt1 = 1.906 * kThermalVoltage;
    CHECK(withinRelative(d1.nvt, nvt1, 1e-15));
    CHECK(withinRelative(d1.vcrit, vcrit(nvt1, 4.352e-9), 1e-15));
    CHECK(d1.vcrit == doctest::Approx(0.78366).epsilon(1e-5));

    const acfx::JunctionLimit d2 = diodeSfd108().junctionLimit();
    const double nvt2 = 1.954 * kThermalVoltage;  // min(N 2.986, NR 1.954)
    CHECK(withinRelative(d2.nvt, nvt2, 1e-15));
    CHECK(withinRelative(d2.vcrit, vcrit(nvt2, 1.943e-5 + 2.787e-6), 1e-15));
    CHECK(d2.vcrit == doctest::Approx(0.37314).epsilon(1e-5));

    const acfx::JunctionLimit q = bc169().junctionLimit();
    const double nvtq = 0.9955 * kThermalVoltage;  // min(NF 0.9955, NE 1.46)
    CHECK(withinRelative(q.nvt, nvtq, 1e-15));
    CHECK(withinRelative(q.vcrit, vcrit(nvtq, 1.8e-14 + 5e-14), 1e-15));
    CHECK(q.vcrit == doctest::Approx(0.67753).epsilon(1e-5));

    // Without a recombination term the existing vCrit is the same constant.
    CHECK(withinRelative(d1.vcrit, diode1N914().vCrit(), 1e-15));
}

TEST_CASE("limitJunctionStep: the reverse floors, the forward logarithmic step, and untouched small steps") {
    const acfx::JunctionLimit lim = diode1N914().junctionLimit();
    // Reverse: from a forward vOld the floor is −vOld − 1; from vOld ≤ 0 it is 2·vOld − 1.
    CHECK(bitEqual(acfx::limitJunctionStep(-3.0, 0.5, lim), -1.5));
    CHECK(bitEqual(acfx::limitJunctionStep(-5.0, -0.2, lim), 2.0 * -0.2 - 1.0));
    CHECK(acfx::limitJunctionStep(-5.0, -0.2, lim) == doctest::Approx(-1.4).epsilon(1e-15));
    CHECK(bitEqual(acfx::limitJunctionStep(-0.3, 0.5, lim), -0.3));
    CHECK(bitEqual(acfx::limitJunctionStep(-1.5, 0.5, lim), -1.5));  // exactly at the floor
    // Forward, above vcrit with a step over 2·nvt: pnjlim's logarithmic step.
    CHECK(bitEqual(acfx::limitJunctionStep(1.5, 0.5, lim), 0.5 + lim.nvt * std::log(1.0 + (1.5 - 0.5) / lim.nvt)));
    CHECK(bitEqual(acfx::limitJunctionStep(1.2, -0.1, lim), lim.nvt * std::log(1.2 / lim.nvt)));
    CHECK(bitEqual(acfx::limitJunctionStep(0.9, 3.0, lim), lim.vcrit));  // log argument ≤ 0
    // Small or sub-vcrit steps are untouched.
    CHECK(bitEqual(acfx::limitJunctionStep(0.80, 0.78, lim), 0.80));  // above vcrit, step < 2·nvt
    CHECK(bitEqual(acfx::limitJunctionStep(0.5, -0.3, lim), 0.5));    // below vcrit
    CHECK(bitEqual(acfx::limitJunctionStep(0.7, 0.7, lim), 0.7));     // a settled iterate
    // The forward branch is the existing pnjlim exactly for a Shockley-only diode.
    const acfx::Diode d = diode1N914();
    for (const double vOld : {-0.5, 0.0, 0.3, 0.7, 2.0}) {
        for (const double vNew : {0.79, 0.9, 1.5, 4.0}) {
            CHECK(bitEqual(acfx::limitJunctionStep(vNew, vOld, lim), d.limitJunctionVoltage(vNew, vOld)));
        }
    }
}

TEST_CASE("forward-active BJT: Vbe follows NF·V_T·ln of the collector current") {
    const acfx::ForwardActiveBjt q = bc169();
    // The test's own inverse: Vbe at collector current iC, by bisection of evaluate().iC.
    const auto vbeAt = [&](double iC) {
        double lo = 0.0, hi = 1.5;
        for (int k = 0; k < 200 && hi - lo > 0.0; ++k) {
            const double mid = 0.5 * (lo + hi);
            if (mid == lo || mid == hi) break;
            (q.evaluate(mid).iC < iC ? lo : hi) = mid;
        }
        return 0.5 * (lo + hi);
    };
    const double iC0 = 20e-6;
    const double vbe0 = vbeAt(iC0);
    for (int k = 0; k <= 24; ++k) {
        const double iC = 1e-9 * std::pow(10.0, k / 4.0);  // 1 nA .. 1 mA
        INFO("iC " << iC);
        const double want = 0.9955 * kThermalVoltage * std::log((1.8e-14 + iC) / (1.8e-14 + iC0));
        CHECK(std::fabs((vbeAt(iC) - vbe0) - want) < 1e-12);
    }
}

TEST_CASE("forward-active BJT: base and emitter currents, cut-off, and conductances") {
    const acfx::ForwardActiveBjt q = bc169();
    const double nfvt = 0.9955 * kThermalVoltage;
    const double nevt = 1.46 * kThermalVoltage;
    for (int i = 1; i <= 80; ++i) {
        const double vbe = 0.01 * i;
        INFO("vbe " << vbe);
        const acfx::BjtSample s = q.evaluate(vbe);
        const double iC = 1.8e-14 * std::expm1(vbe / nfvt);
        const double iB = iC / 400.0 + 5e-14 * std::expm1(vbe / nevt);
        CHECK(s.active);
        CHECK(withinRelative(s.iC, iC, 1e-15));
        CHECK(withinRelative(s.iB, iB, 1e-15));
        CHECK(withinRelative(s.iE, iC + iB, 1e-15));
    }
    for (const double vbe : {0.0, -0.0, -1e-300, -0.1, -5.0}) {
        INFO("vbe " << vbe);
        const acfx::BjtSample s = q.evaluate(vbe);
        CHECK_FALSE(s.active);
        CHECK(bitEqual(s.iC, 0.0));
        CHECK(bitEqual(s.iB, 0.0));
        CHECK(bitEqual(s.iE, 0.0));
        CHECK(bitEqual(s.gB, 0.0));
        CHECK(bitEqual(s.gE, 0.0));
    }
    const auto iB = [&](double v) { return q.evaluate(v).iB; };
    const auto iE = [&](double v) { return q.evaluate(v).iE; };
    for (int i = 5; i <= 80; ++i) {
        const double vbe = 0.01 * i;
        INFO("vbe " << vbe);
        const acfx::BjtSample s = q.evaluate(vbe);
        CHECK(withinRelative(s.gB, centralDifference(iB, vbe, 1e-6), 1e-6));
        CHECK(withinRelative(s.gE, centralDifference(iE, vbe, 1e-6), 1e-6));
    }
}

}  // TEST_SUITE
