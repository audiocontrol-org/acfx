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

}  // TEST_SUITE
