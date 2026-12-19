// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-detector-system-test.cpp: the A-type encoder lab's dense solve and detector system
// (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 6).
//
// Models: solveDenseInPlace against systems whose answers are built here (a known solution; an
//   exactly singular matrix; a NaN entry, each failing column derived by hand); evaluateInto's
//   Jacobian against central differences of its own rows, both drives, rest and step modes; the
//   junction rows at a point whose junctions are set here by bisection from the laws written out
//   (a-type-encoder-detector-hand.h); every KCL row against the sum of its branch currents written
//   out here, in the Newton form and, at that consistent point, in the node-voltage form.
// Omits: the Newton iteration and the residual check's limits (Tasks 7-8); any comparison with the
//   reference fixture (Task 14).
// Reference: tools/a-type-encoder-research/src/detector-elements-system.ts and -solve.ts.

#include <doctest/doctest.h>

#include "core/a-type-encoder-detector-hand.h"
#include "primitives/a-type-encoder/dense-solve.h"
#include "primitives/a-type-encoder/detector-system.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <random>

namespace {

namespace lab = acfx::a_type_encoder;
namespace hand = acfx::test_support::detector_hand;
namespace gen = acfx::a_type_encoder::generated;
using lab::DriveNode;
using Splitter = lab::DetectorLayout<DriveNode::splitter>;
using Tp66 = lab::DetectorLayout<DriveNode::tp66>;

constexpr int kN = 13;

// A point near a band's rest (numbers typed from the reference's band-1 rest, rounded), each node
// and junction moved by up to ±1 mV (a2, near 0, by up to ±1 µV), seeded.
std::array<double, kN> pointNearRest(unsigned seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> wiggle(-1e-3, 1e-3);
    std::array<double, kN> x{3.797, 3.797, 3.573, 3.570, 3.028, 2.977, 0.224, 0.224, 0.0015, 0.542, 0.0513, 2.6e-5, -0.0513};
    for (double& v : x) {
        v += (v == 2.6e-5 ? 1e-3 : 1.0) * wiggle(rng);
    }
    return x;
}

lab::StepMode stepModeNearRest(const lab::DetectorElements& e, double sampleRateHz) {
    const double h = 1.0 / sampleRateHz;
    return lab::StepMode{false,
                         lab::Companion{h / (2.0 * e.c08), -3.7968, 1.5e-6},
                         lab::Companion{h / (2.0 * e.c09), -3.7975, -2.0e-6},
                         lab::Companion{h / (2.0 * e.c10), 3.5695, 3.0e-8},
                         lab::Companion{h / (2.0 * e.c06), 2.9771, -4.0e-7}};
}

lab::StepMode restMode() {
    return lab::StepMode{true, {}, {}, {}, {}};
}

template <DriveNode D>
void checkJacobianAgainstCentralDifferences(const lab::DetectorElements& e, const lab::StepMode& mode, double drive,
                                            const double* x0) {
    constexpr int n = lab::DetectorLayout<D>::size;
    lab::Workspace<D> ws{};
    lab::evaluateInto<D>(ws, e, mode, drive, x0, false);
    const auto jac = ws.jac;
    const double h = 1e-6;
    for (int c = 0; c < n; ++c) {
        std::array<double, n> plus{};
        std::array<double, n> minus{};
        std::copy(x0, x0 + n, plus.begin());
        std::copy(x0, x0 + n, minus.begin());
        plus[c] += h;
        minus[c] -= h;
        lab::evaluateInto<D>(ws, e, mode, drive, plus.data(), false);
        const auto fPlus = ws.f;
        lab::evaluateInto<D>(ws, e, mode, drive, minus.data(), false);
        const auto fMinus = ws.f;
        for (int r = 0; r < n; ++r) {
            double rowMax = 0.0;
            for (int j = 0; j < n; ++j) rowMax = std::max(rowMax, std::fabs(jac[r * n + j]));
            const double fd = (fPlus[r] - fMinus[r]) / (plus[c] - minus[c]);
            const double analytic = jac[r * n + c];
            INFO("row " << r << ", column " << c << ": analytic " << analytic << ", central difference " << fd);
            CHECK(std::fabs(analytic - fd) <= 1e-6 * std::fabs(analytic) + 1e-12 * rowMax);
        }
    }
}

// Branch currents written out from the laws (the Newton form: each junction at its unknown).
struct Expected {
    std::array<double, 6> kcl;  // anode1, anode2, tp67, tp66, tp65, line (NaN where absent)
    std::array<double, 6> magnitude;
};

double base(const lab::Companion& c) {
    return c.v + c.k * c.i;
}

Expected splitterKclByHand(const lab::DetectorElements& e, const lab::StepMode& m, double a, const double* x) {
    const gen::DiodeParameters& d = gen::kDiode1N914;
    const double va1 = x[Splitter::anode1], va2 = x[Splitter::anode2], p = x[Splitter::tp67], q = x[Splitter::tp66];
    const double t = x[Splitter::tp65], l = x[Splitter::line];
    const double iD1 = hand::junctionCurrent(d, x[Splitter::d1]);
    const double iD2 = hand::junctionCurrent(d, x[Splitter::d2]);
    const double iPre = hand::junctionCurrent(d, x[Splitter::vj]);
    const double iAtt = hand::junctionCurrent(d, x[Splitter::a1]);
    const double iRel = hand::junctionCurrent(d, x[Splitter::r]);
    const hand::Qn09Currents qn = hand::qn09Currents(x[Splitter::vbe]);
    const double c09 = m.rest ? 0.0 : (a - va1 - base(m.c09)) / m.c09.k;
    const double c08 = m.rest ? 0.0 : (-a - va2 - base(m.c08)) / m.c08.k;
    const double c10 = m.rest ? 0.0 : (q - base(m.c10)) / (e.r37 + m.c10.k);
    const double c06 = m.rest ? 0.0 : (l - base(m.c06)) / m.c06.k;
    const double r34 = (e.rail38 - va1) / e.r34, r33 = (e.rail38 - va2) / e.r33;
    const double r35 = (p - e.rail32) / e.r35, r36 = (p - q) / e.r36;
    const double rb = (t - e.theveninEb) / e.rb, r40 = (t - l) / e.r40, leak = l / e.leakOhm;
    Expected out{};
    out.kcl = {r34 + c09 - iD1, r33 + c08 - iD2, iD1 + iD2 - r35 - r36 - iPre, r36 + iPre - c10 - qn.iB,
               qn.iE - rb - r40 - iAtt + iRel, r40 + iAtt - iRel - leak - c06};
    const auto s = [](std::initializer_list<double> v) {
        double sum = 0.0;
        for (double u : v) sum += std::fabs(u);
        return sum;
    };
    out.magnitude = {s({r34, c09, iD1}), s({r33, c08, iD2}), s({iD1, iD2, r35, r36, iPre}), s({r36, iPre, c10, qn.iB}),
                     s({qn.iE, rb, r40, iAtt, iRel}), s({r40, iAtt, iRel, leak, c06})};
    return out;
}

void checkKclRows(const double* f, const std::array<int, 6>& rows, const Expected& want) {
    for (int k = 0; k < 6; ++k) {
        if (rows[k] == lab::kAbsent) continue;
        INFO("KCL row of node " << k << ": system " << f[rows[k]] << ", by hand " << want.kcl[k]);
        CHECK(std::fabs(f[rows[k]] - want.kcl[k]) <= 1e-14 * want.magnitude[k]);
    }
}

}  // namespace

TEST_SUITE("a-type-encoder detector system") {

TEST_CASE("solveDenseInPlace recovers a known 13-unknown solution, pivoting where it must") {
    std::mt19937_64 rng(20261216);
    std::uniform_real_distribution<double> entry(-1.0, 1.0);
    lab::DenseScratch<kN> s{};
    std::array<double, kN> truth{};
    for (double& v : truth) v = entry(rng) * 10.0;
    for (int r = 0; r < kN; ++r) {
        for (int c = 0; c < kN; ++c) s.a[r * kN + c] = entry(rng);
        // A tiny leading diagonal forces row exchanges; the matrix stays well conditioned.
        s.a[r * kN + r] = r % 3 == 0 ? 1e-9 : s.a[r * kN + r] + 4.0;
    }
    const auto a = s.a;
    for (int r = 0; r < kN; ++r) {
        long double sum = 0.0L;
        for (int c = 0; c < kN; ++c) sum += static_cast<long double>(a[r * kN + c]) * truth[c];
        s.b[r] = static_cast<double>(sum);
    }
    REQUIRE(lab::solveDenseInPlace(s) == -1);
    for (int i = 0; i < kN; ++i) {
        INFO("unknown " << i);
        CHECK(std::fabs(s.x[i] - truth[i]) <= 1e-12 * std::fabs(truth[i]));
    }
}

TEST_CASE("solveDenseInPlace pivots on the scaled magnitude") {
    // Rows [2, 1e20 | 1e20] and [1, 1 | 2] in the identity's first two rows. Scaled, row 0's
    // column-0 entry is 2/1e20 and row 1's is 1/1, so row 1 pivots and x0 = x1 = 1 (to rounding:
    // the exact x0 = 1e20/(1e20 - 2)). Pivoting on the unscaled 2 > 1 would leave
    // x1 = (2 - 1e20/2)/(1 - 1e20/2) = 1 and x0 = (1e20 - 1e20·x1)/2 = 0.
    lab::DenseScratch<kN> s{};
    for (int i = 0; i < kN; ++i) s.a[i * kN + i] = 1.0;
    s.a[0] = 2.0;
    s.a[1] = 1e20;
    s.b[0] = 1e20;
    s.a[kN + 0] = 1.0;
    s.a[kN + 1] = 1.0;
    s.b[1] = 2.0;
    for (int i = 2; i < kN; ++i) s.b[i] = static_cast<double>(i);
    REQUIRE(lab::solveDenseInPlace(s) == -1);
    CHECK(s.x[0] == 1.0);
    CHECK(s.x[1] == 1.0);
    for (int i = 2; i < kN; ++i) CHECK(s.x[i] == static_cast<double>(i));
}

TEST_CASE("solveDenseInPlace returns the column of a zero or NaN pivot") {
    // The identity with row 12 a copy of row 11: column 11 pivots on row 11, elimination leaves row
    // 12 exactly zero, so column 12's pivot is 0.
    lab::DenseScratch<kN> s{};
    for (int i = 0; i < kN; ++i) s.a[i * kN + i] = 1.0;
    s.a[12 * kN + 12] = 0.0;
    s.a[12 * kN + 11] = 1.0;
    CHECK(lab::solveDenseInPlace(s) == 12);
    // A zero column: nothing can pivot there.
    lab::DenseScratch<kN> z{};
    for (int i = 0; i < kN; ++i) z.a[i * kN + i] = i == 4 ? 0.0 : 2.0;
    CHECK(lab::solveDenseInPlace(z) == 4);
    // A diagonal matrix with a NaN on row 7: that row's scale is NaN, so at column 7 its scaled
    // entry is NaN and every other row's is 0; the best scaled pivot is 0, not above 0.
    for (int k : {0, 7, 12}) {
        lab::DenseScratch<kN> d{};
        for (int i = 0; i < kN; ++i) d.a[i * kN + i] = 3.0;
        d.a[k * kN + k] = std::numeric_limits<double>::quiet_NaN();
        CHECK(lab::solveDenseInPlace(d) == k);
    }
}

TEST_CASE("the Jacobian equals central differences of the rows, both drives, rest and step") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const std::array<double, kN> x = pointNearRest(100u + static_cast<unsigned>(band));
        checkJacobianAgainstCentralDifferences<DriveNode::splitter>(e, restMode(), 0.0, x.data());
        checkJacobianAgainstCentralDifferences<DriveNode::splitter>(e, stepModeNearRest(e, 48000.0), 0.013, x.data());
        const std::array<double, 6> y{x[Splitter::tp65], x[Splitter::line], x[Splitter::vbe],
                                      x[Splitter::a1],   x[Splitter::a2],   x[Splitter::r]};
        checkJacobianAgainstCentralDifferences<DriveNode::tp66>(e, restMode(), 3.5712, y.data());
        checkJacobianAgainstCentralDifferences<DriveNode::tp66>(e, stepModeNearRest(e, 64000.0), 3.5712, y.data());
    }
}

TEST_CASE("the Jacobian equals central differences where the series-resistance terms show") {
    // vj, a1 and r forward-biased near 0.45-0.5 V: a 1N914's g there is about 1e-3 S, so rs·g is
    // about 1e-3 and each rs·g term moves its Jacobian entry by far more than the 1e-6 tolerance.
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        std::array<double, kN> x = pointNearRest(400u + static_cast<unsigned>(band));
        x[Splitter::vj] = 0.48;
        x[Splitter::a1] = 0.47;
        x[Splitter::r] = 0.46;
        CHECK(e.pre.Rs * e.pre.evaluateJunction(x[Splitter::vj]).conductance > 5e-4);
        checkJacobianAgainstCentralDifferences<DriveNode::splitter>(e, restMode(), 0.0, x.data());
        checkJacobianAgainstCentralDifferences<DriveNode::splitter>(e, stepModeNearRest(e, 48000.0), 0.013, x.data());
        const std::array<double, 6> y{x[Splitter::tp65], x[Splitter::line], x[Splitter::vbe],
                                      x[Splitter::a1],   x[Splitter::a2],   x[Splitter::r]};
        checkJacobianAgainstCentralDifferences<DriveNode::tp66>(e, stepModeNearRest(e, 48000.0), 3.5712, y.data());
    }
}

TEST_CASE("every KCL row is the sum of its branch currents, written out here (Newton form)") {
    const std::array<int, 6> splitterRows{Splitter::anode1, Splitter::anode2, Splitter::tp67,
                                          Splitter::tp66,   Splitter::tp65,   Splitter::line};
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const std::array<double, kN> x = pointNearRest(200u + static_cast<unsigned>(band));
        for (const lab::StepMode& m : {restMode(), stepModeNearRest(e, 48000.0)}) {
            lab::Workspace<DriveNode::splitter> ws{};
            lab::evaluateInto<DriveNode::splitter>(ws, e, m, 0.021, x.data(), false);
            checkKclRows(ws.f.data(), splitterRows, splitterKclByHand(e, m, 0.021, x.data()));
            // The tp66 drive: tp65 and the line only, Qn09 driven from the imposed tp66, its base
            // current into a fixed node.
            const std::array<double, 6> y{x[Splitter::tp65], x[Splitter::line], x[Splitter::vbe],
                                          x[Splitter::a1],   x[Splitter::a2],   x[Splitter::r]};
            lab::Workspace<DriveNode::tp66> wt{};
            lab::evaluateInto<DriveNode::tp66>(wt, e, m, x[Splitter::tp66], y.data(), false);
            const Expected want = splitterKclByHand(e, m, 0.021, x.data());
            CHECK(std::fabs(wt.f[Tp66::tp65] - want.kcl[4]) <= 1e-14 * want.magnitude[4]);
            CHECK(std::fabs(wt.f[Tp66::line] - want.kcl[5]) <= 1e-14 * want.magnitude[5]);
        }
    }
}

TEST_CASE("at a consistent point every junction row is 0 and both KCL forms agree") {
    const std::array<int, 6> rows{Splitter::anode1, Splitter::anode2, Splitter::tp67,
                                  Splitter::tp66,   Splitter::tp65,   Splitter::line};
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        std::array<double, kN> x = pointNearRest(300u + static_cast<unsigned>(band));
        // Node voltages as chosen; each junction from its own row (closed form where the row is
        // linear in it, bisection of the laws otherwise).
        const double p = x[Splitter::tp67], q = x[Splitter::tp66], t = x[Splitter::tp65], l = x[Splitter::line];
        x[Splitter::d1] = x[Splitter::anode1] - p;
        x[Splitter::d2] = x[Splitter::anode2] - p;
        x[Splitter::vj] = hand::pairJunction(p - q);
        x[Splitter::vbe] = q - t;
        const hand::AttackJunctions att = hand::attackJunctions(t - l);
        x[Splitter::a1] = att.a1;
        x[Splitter::a2] = att.a2;
        x[Splitter::r] = hand::releaseJunction(l - t);
        const lab::StepMode m = stepModeNearRest(e, 48000.0);
        lab::Workspace<DriveNode::splitter> ws{};
        lab::evaluateInto<DriveNode::splitter>(ws, e, m, 0.0, x.data(), false);
        for (int j : {Splitter::d1, Splitter::d2, Splitter::vj, Splitter::vbe, Splitter::a2, Splitter::r}) {
            INFO("junction row " << j << " = " << ws.f[j] << " V");
            CHECK(std::fabs(ws.f[j]) <= 1e-12);
        }
        INFO("attack current row = " << ws.f[Splitter::a1] << " A");
        CHECK(std::fabs(ws.f[Splitter::a1]) <= 1e-12 * std::fabs(att.current) + 1e-24);
        const auto newtonForm = ws.f;
        const auto magnitude = ws.absF;
        lab::evaluateInto<DriveNode::splitter>(ws, e, m, 0.0, x.data(), true);
        for (int k = 0; k < 6; ++k) {
            INFO("KCL row " << rows[k] << ": Newton form " << newtonForm[rows[k]] << ", node-voltage form "
                            << ws.f[rows[k]]);
            CHECK(std::fabs(newtonForm[rows[k]] - ws.f[rows[k]]) <= 1e-12 * magnitude[rows[k]]);
        }
    }
}

}  // TEST_SUITE
