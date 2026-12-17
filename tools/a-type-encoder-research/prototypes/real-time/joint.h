#pragma once
// Scratch prototype: candidate 1, the joint solve. The lab's exact 13-unknown detector system with
// the loop's equation folded in: the drive is a function of the line unknown, d(l) = K·(w_in·x +
// w_out·clip(g0·(b0·A(Vb + l − l_rest)·x + z1))), so the anode rows gain the column ∂/∂l. One Newton
// per sample replaces the bracketed loop's ~3.7 nested ones.
#include "labs/a-type-encoder/detector-circuit.h"
#include "primitives/a-type-encoder/detector-rest.h"
#include "primitives/a-type-encoder/gain-stage.h"
#include "primitives/a-type-encoder/limiter-tables.h"
#include <array>
#include <cmath>

namespace proto {
namespace lab = acfx::labs::a_type_encoder;
namespace gen = acfx::labs::a_type_encoder::generated;
using L = lab::DetectorLayout<lab::DriveNode::splitter>;

struct JointOptions {
    double newtonTolV = 1e-14;
    int maxIterations = 200;
    bool residualCheck = true;
    bool predictor = false;  // start from linear extrapolation of the last two solutions
};

class JointCompressor {
public:
    void prepare(int band, double rate, const lab::LimiterTables& tables, JointOptions o) {
        o_ = o;
        e_ = lab::detectorElementsForBand(band);
        rest_ = lab::solveDetectorRest<lab::DriveNode::splitter>(e_, lab::kReferenceSolverTolerances);
        gain_.prepare(band, rate, tables);
        table_ = &tables.band(band);
        const gen::BandParameters& p = gen::kBandParameters[band - 1];
        baseline_ = p.baselineControlV;
        wIn_ = p.detectorWeightInput;
        wOut_ = p.detectorWeightOutput;
        K_ = p.amplifierGain * p.gainCorrection;
        const double h = 1.0 / rate;
        k08_ = h / (2.0 * e_.c08);
        k09_ = h / (2.0 * e_.c09);
        k10_ = h / (2.0 * e_.c10);
        k06_ = h / (2.0 * e_.c06);
        c09_ = {-rest_.anode1, 0.0};
        c08_ = {-rest_.anode2, 0.0};
        c10_ = {rest_.tp66, 0.0};
        c06_ = {rest_.line, 0.0};
        X_ = rest_.x;
        prev_ = X_;
        ok_ = true;
        iterations_ = 0;
        maxIterations_ = 0;
        samples_ = 0;
        b0_ = gain_.makeupTrial(1.0) - gain_.makeupTrial(0.0);
    }

    double step(double xin) {
        if (!ok_) return NAN;
        lab::StepMode mode{false, {k08_, c08_.v, c08_.i}, {k09_, c09_.v, c09_.i}, {k10_, c10_.v, c10_.i},
                           {k06_, c06_.v, c06_.i}};
        std::array<double, 13> x = X_;
        if (o_.predictor && samples_ > 1) {
            for (int i = 0; i < 13; ++i) x[i] = 2.0 * X_[i] - prev_[i];
            // keep the junction voltages from the committed solution (exponentials)
            for (int j : {L::d1, L::d2, L::vj, L::vbe, L::a1, L::a2, L::r}) x[j] = X_[j];
        }
        const auto junctions = junctionList();
        double drive = 0.0, u = 0.0, y = 0.0;
        int it = 0;
        bool converged = false;
        for (; it < o_.maxIterations; ++it) {
            const double c = x[L::line] - rest_.line;
            const double vc = baseline_ + c;
            const double A = gain_.attenuatorFactor(vc);
            const double hA = 1e-7;
            const double dA = (gain_.attenuatorFactor(vc + hA) - gain_.attenuatorFactor(vc - hA)) / (2.0 * hA);
            u = A * xin;
            const double s = gain_.g0() * gain_.makeupTrial(u);
            double slope = 0.0;
            y = clip(s, slope);
            if (!std::isfinite(y)) { ok_ = false; failure_ = 1; return NAN; }
            drive = K_ * (wIn_ * xin + wOut_ * y);
            const double dD = K_ * wOut_ * slope * gain_.g0() * b0_ * xin * dA;
            lab::evaluateInto<lab::DriveNode::splitter>(ws_, e_, mode, drive, x.data(), false);
            ws_.jac[L::anode1 * 13 + L::line] += dD / k09_;
            ws_.jac[L::anode2 * 13 + L::line] -= dD / k08_;
            ws_.dense.a = ws_.jac;
            for (int i = 0; i < 13; ++i) ws_.dense.b[i] = -ws_.f[i];
            if (lab::solveDenseInPlace(ws_.dense) >= 0) { ok_ = false; failure_ = 2; return NAN; }
            double maxStep = 0.0;
            for (int i = 0; i < 13; ++i) {
                maxStep = std::fmax(maxStep, std::fabs(ws_.dense.x[i]));
                ws_.proposed[i] = x[i] + ws_.dense.x[i];
            }
            bool limited = false;
            for (const auto& j : junctions) {
                const double want = ws_.proposed[j.first];
                const double got = acfx::limitJunctionStep(want, x[j.first], j.second);
                if (got != want) { limited = true; ws_.proposed[j.first] = got; }
            }
            if (limited) ++limitedIterations_;
            x = ws_.proposed;
            for (double v : x) if (!std::isfinite(v)) { ok_ = false; failure_ = 3; return NAN; }
            if (!limited && maxStep < o_.newtonTolV) { converged = true; ++it; break; }
        }
        if (!converged) { ok_ = false; failure_ = 4; return NAN; }
        // the drive, u and y at the converged line (one more gain evaluation)
        {
            const double c = x[L::line] - rest_.line;
            u = gain_.attenuatorFactor(baseline_ + c) * xin;
            double slope = 0.0;
            y = clip(gain_.g0() * gain_.makeupTrial(u), slope);
            drive = K_ * (wIn_ * xin + wOut_ * y);
        }
        if (o_.residualCheck) {
            const lab::ResidualCheck chk = lab::checkSolution<lab::DriveNode::splitter>(ws_, e_, mode, drive, x.data());
            if (!chk.within()) { ok_ = false; failure_ = 5; return NAN; }
        }
        c09_ = advanced(mode.c09, drive - x[L::anode1]);
        c08_ = advanced(mode.c08, -drive - x[L::anode2]);
        const double q = x[L::tp66];
        const double i10 = (q - lab::companionBase(mode.c10)) / (e_.r37 + mode.c10.k);
        c10_ = {lab::companionBase(mode.c10) + mode.c10.k * i10, i10};
        c06_ = advanced(mode.c06, x[L::line]);
        prev_ = X_;
        X_ = x;
        gain_.makeupAccept(u);
        iterations_ += it;
        maxIterations_ = it > maxIterations_ ? it : maxIterations_;
        ++samples_;
        return y;
    }
    double controlVolts() const { return ok_ ? baseline_ + X_[L::line] - rest_.line : NAN; }
    double node(int i) const { return X_[i]; }
    bool ok() const { return ok_; }
    int failure() const { return failure_; }
    double meanIterations() const { return samples_ ? double(iterations_) / samples_ : 0; }
    int maxIterations() const { return maxIterations_; }
    long limitedIterations() const { return limitedIterations_; }
    long samples() const { return samples_; }

private:
    struct Committed { double v, i; };
    static Committed advanced(const lab::Companion& c, double v) { return {v, (v - lab::companionBase(c)) / c.k}; }
    std::array<std::pair<int, acfx::JunctionLimit>, 7> junctionList() const {
        return {{{L::d1, e_.rectifierLimit}, {L::d2, e_.rectifierLimit}, {L::vj, e_.preLimit}, {L::vbe, e_.vbeLimit},
                 {L::a1, e_.attack1Limit}, {L::a2, e_.attack2Limit}, {L::r, e_.releaseLimit}}};
    }
    // the lab's limiter interpolation, with its slope
    double clip(double vth, double& slope) const {
        const double a = std::fabs(vth);
        const auto& d = table_->drive;
        const std::size_t last = d.size() - 1;
        if (!(a <= d[last])) return NAN;
        std::size_t lo = 0, hi = last;
        while (hi - lo > 1) { const std::size_t mid = (lo + hi) >> 1; if (d[mid] <= a) lo = mid; else hi = mid; }
        const double v0 = table_->node[lo], v1 = table_->node[hi];
        slope = (v1 - v0) / (d[hi] - d[lo]);
        const double v = v0 + ((v1 - v0) * (a - d[lo])) / (d[hi] - d[lo]);
        return vth < 0.0 ? -v : v;
    }
    JointOptions o_{};
    lab::DetectorElements e_{};
    lab::DetectorRest<lab::DriveNode::splitter> rest_{};
    lab::GainStage gain_{};
    const lab::LimiterTable* table_ = nullptr;
    lab::Workspace<lab::DriveNode::splitter> ws_{};
    double baseline_ = 0, wIn_ = 0, wOut_ = 0, K_ = 0, b0_ = 0;
    double k08_ = 0, k09_ = 0, k10_ = 0, k06_ = 0;
    Committed c08_{}, c09_{}, c10_{}, c06_{};
    std::array<double, 13> X_{}, prev_{};
    bool ok_ = false;
    int failure_ = 0;
    long iterations_ = 0;
    int maxIterations_ = 0;
    long samples_ = 0;
    long limitedIterations_ = 0;
};
}  // namespace proto
