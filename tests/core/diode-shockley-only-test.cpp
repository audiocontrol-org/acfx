// diode-shockley-only-test.cpp: the netlist solvers refuse a diode whose extended junction terms
// are not at their defaults (operator, 2026-12-16, after plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md Task 5).
//
// Models: Diode's Isr, nr and Rs (core/primitives/circuit/models/diode.h) are consumed only by
//   evaluateJunction and junctionLimit; NewtonSolver and the component-abstractions,
//   diode-clippers and opamp-stages lab solvers model the Shockley law, so each throws
//   std::invalid_argument, naming the component, for a diode with any non-default term, and a
//   default diode in the same netlist is accepted.
// Omits: any solve of a non-Shockley diode (no solver here models one).
// Reference: newton-solver.h validateDiode; newton-clipper.h collectClipper;
//   transient-clipper.h and opamp-clipper-solver.h collectPort.

#include <doctest/doctest.h>

#include "labs/component-abstractions/solver/newton-clipper.h"
#include "labs/diode-clippers/solver/transient-clipper.h"
#include "labs/opamp-stages/solver/opamp-clipper-solver.h"
#include "primitives/circuit/components.h"
#include "primitives/circuit/mna/mna-assembler.h"
#include "primitives/circuit/mna/mna-system.h"
#include "primitives/circuit/models/companion.h"
#include "primitives/circuit/models/diode.h"
#include "primitives/circuit/netlist.h"
#include "primitives/circuit/newton/newton-solver.h"

#include <stdexcept>
#include <string>

using acfx::Diode;
using acfx::Netlist;
using acfx::NodeId;
using acfx::Resistor;
using acfx::VoltageSource;
using acfx::kGround;

namespace {

using TestNetlist = Netlist<8, 8>;

enum class NonDefaultTerm { none, recombination, recombinationEmission, seriesResistance };

// Vs -- R -- port; the diode, component index 2, from the port to ground.
TestNetlist sourceResistorDiode(NonDefaultTerm term) {
    TestNetlist nl;
    const NodeId n1 = nl.addNode();
    const NodeId n2 = nl.addNode();
    nl.add(VoltageSource{n1, kGround, 0.7});
    nl.add(Resistor{n1, n2, 1000.0});
    Diode d{n2, kGround, 1.0e-14, 1.0, 0.025852};
    if (term == NonDefaultTerm::recombination) d.Isr = 1.0e-12;
    if (term == NonDefaultTerm::recombinationEmission) d.nr = 2.0;
    if (term == NonDefaultTerm::seriesResistance) d.Rs = 0.5;
    nl.add(d);
    nl.prepare();
    return nl;
}

constexpr NonDefaultTerm kNonDefaultTerms[] = {NonDefaultTerm::recombination,
                                               NonDefaultTerm::recombinationEmission,
                                               NonDefaultTerm::seriesResistance};

// Runs `call`, requiring std::invalid_argument whose text names component 2 and the
// Shockley-only reason.
template <class Call>
void requireShockleyOnlyRefusal(Call call) {
    bool threw = false;
    try {
        call();
    } catch (const std::invalid_argument& e) {
        threw = true;
        const std::string what = e.what();
        CHECK(what.find("component 2") != std::string::npos);
        CHECK(what.find("Shockley law only") != std::string::npos);
    }
    CHECK(threw);
}

struct ZeroCompanionSupply {
    acfx::Companion at(int /*componentIndex*/) const noexcept {
        return acfx::Companion{0.0, 0.0};
    }
};

using Solver = acfx::newton::NewtonSolver<8, 8, 4>;
using Assembler = acfx::mna::MnaAssembler<8, 8, 4>;
using System = acfx::mna::MnaSystem<8, 4>;

}  // namespace

TEST_SUITE("diode shockley-only solvers") {

TEST_CASE("Diode::isShockleyOnly is true only with every extended term at its default") {
    CHECK(Diode{1, kGround, 1.0e-14, 1.0, 0.025852}.isShockleyOnly());
    for (const NonDefaultTerm term : kNonDefaultTerms) {
        const TestNetlist nl = sourceResistorDiode(term);
        CHECK_FALSE(std::get<Diode>(nl.components()[2]).isShockleyOnly());
    }
}

TEST_CASE("NewtonSolver::plan refuses a diode with a non-default term and accepts the default") {
    for (const NonDefaultTerm term : kNonDefaultTerms) {
        const TestNetlist nl = sourceResistorDiode(term);
        Solver solver(50, 1e-9, 1e-12);
        Assembler assembler;
        System sys;
        requireShockleyOnlyRefusal([&] { solver.plan(nl, assembler, sys); });
    }
    const TestNetlist nl = sourceResistorDiode(NonDefaultTerm::none);
    Solver solver(50, 1e-9, 1e-12);
    Assembler assembler;
    System sys;
    CHECK_NOTHROW(solver.plan(nl, assembler, sys));
}

TEST_CASE("NewtonClipper refuses a diode with a non-default term and accepts the default") {
    using acfx::labs::component_abstractions::NewtonClipper;
    for (const NonDefaultTerm term : kNonDefaultTerms) {
        const TestNetlist nl = sourceResistorDiode(term);
        NewtonClipper<8, 8> clipper;
        requireShockleyOnlyRefusal([&] { clipper.solve(nl, 1.0e-5); });
    }
    const TestNetlist nl = sourceResistorDiode(NonDefaultTerm::none);
    NewtonClipper<8, 8> clipper;
    CHECK_NOTHROW(clipper.solve(nl, 1.0e-5));
}

TEST_CASE("TransientClipper refuses a diode with a non-default term and accepts the default") {
    using acfx::labs::diode_clippers::TransientClipper;
    for (const NonDefaultTerm term : kNonDefaultTerms) {
        const TestNetlist nl = sourceResistorDiode(term);
        TransientClipper<8, 8> solver;
        requireShockleyOnlyRefusal([&] { solver.step(nl, 1.0e-5); });
    }
    const TestNetlist nl = sourceResistorDiode(NonDefaultTerm::none);
    TransientClipper<8, 8> solver;
    CHECK_NOTHROW(solver.step(nl, 1.0e-5));
}

TEST_CASE("OpAmpClipperSolver refuses a diode with a non-default term") {
    using acfx::labs::opamp_stages::OpAmpClipperSolver;
    for (const NonDefaultTerm term : kNonDefaultTerms) {
        const TestNetlist nl = sourceResistorDiode(term);
        OpAmpClipperSolver<8, 8> solver;
        requireShockleyOnlyRefusal([&] { solver.step(nl, 1.0e-5); });
    }
}

}  // TEST_SUITE
