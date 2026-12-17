#pragma once
// Scratch prototype: candidate 2 (+1): the reduced formulation, Newton on the 6 node voltages with the
// loop folded in (joint). The three junction strings with series resistance (Dn04-Dn05 pair, the
// Dn06-Dn07 attack string, the Dn08 release) are 1-D current laws of their terminal voltage,
// tabulated once from the lab's own seriesCurrent (cubic Hermite, uniform grid); the rectifier
// diodes and Qn09 (no series resistance) are evaluated directly. Junction limiting: pnjlim on the
// three exponential junction voltages (d1, d2, vbe), applied as one damping factor on the whole step.
#include "labs/a-type-encoder/detector-circuit.h"
#include "primitives/a-type-encoder/detector-rest.h"
#include "primitives/a-type-encoder/gain-stage.h"
#include "primitives/a-type-encoder/limiter-tables.h"
#include <array>
#include <cmath>
#include <vector>
#include <cstdio>

namespace proto {
namespace lab = acfx::labs::a_type_encoder;
namespace gen = acfx::labs::a_type_encoder::generated;

// I(v) of a junction string, cubic Hermite on a uniform grid; linear beyond the ends.
struct StringTable {
    double v0 = 0, h = 0, invH = 0;
    std::vector<double> i, d;  // current and dI/dv at each node
    void build(const lab::JunctionString& s, double vmin, double vmax, double step) {
        v0 = vmin; h = step; invH = 1.0 / step;
        const std::size_t n = std::size_t(std::llround((vmax - vmin) / step)) + 1;
        i.resize(n); d.resize(n);
        for (std::size_t k = 0; k < n; ++k) {
            const double v = vmin + k * step;
            i[k] = lab::seriesCurrent(s, v, NAN);
            const double dv = 1e-6;
            d[k] = (lab::seriesCurrent(s, v + dv, NAN) - lab::seriesCurrent(s, v - dv, NAN)) / (2 * dv);
        }
    }
    // current and its slope at v
    inline void eval(double v, double& I, double& G) const {
        const double s = (v - v0) * invH;
        const std::size_t last = i.size() - 1;
        if (s <= 0.0) { G = d[0]; I = i[0] + G * (v - v0); return; }
        if (s >= double(last)) { G = d[last]; I = i[last] + G * (v - (v0 + last * h)); return; }
        const std::size_t k = std::size_t(s);
        const double t = s - double(k);
        const double y0 = i[k], y1 = i[k + 1], m0 = d[k] * h, m1 = d[k + 1] * h;
        const double t2 = t * t, t3 = t2 * t;
        I = (2 * t3 - 3 * t2 + 1) * y0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * y1 + (t3 - t2) * m1;
        G = ((6 * t2 - 6 * t) * y0 + (3 * t2 - 4 * t + 1) * m0 + (-6 * t2 + 6 * t) * y1 + (3 * t2 - 2 * t) * m1) * invH;
    }
};

struct StringTables {
    StringTable pre, attack, release;
    void build(const lab::DetectorElements& e, double step) {
        pre.build(e.preString, -1.0, 3.0, step);
        attack.build(e.attackString, -1.0, 20.0, step);
        release.build(e.releaseString, -1.0, 3.0, step);
    }
};

struct R6Options {
    double newtonTolV = 1e-10;
    int maxIterations = 100;
    bool predictor = false;
};

class R6Compressor {
public:
    // tables: shared, built from band 1's elements (the diode laws are the same in every band)
    void prepare(int band, double rate, const lab::LimiterTables& lt, const StringTables& st, R6Options o) {
        o_ = o;
        st_ = &st;
        e_ = lab::detectorElementsForBand(band);
        const auto rest = lab::solveDetectorRest<lab::DriveNode::splitter>(e_, lab::kReferenceSolverTolerances);
        restLine_ = rest.line;
        gain_.prepare(band, rate, lt);
        table_ = &lt.band(band);
        const gen::BandParameters& p = gen::kBandParameters[band - 1];
        baseline_ = p.baselineControlV; wIn_ = p.detectorWeightInput; wOut_ = p.detectorWeightOutput;
        K_ = p.amplifierGain * p.gainCorrection;
        b0_ = gain_.makeupTrial(1.0) - gain_.makeupTrial(0.0);
        const double h = 1.0 / rate;
        k08_ = h / (2 * e_.c08); k09_ = h / (2 * e_.c09); k10_ = h / (2 * e_.c10); k06_ = h / (2 * e_.c06);
        c09_ = {-rest.anode1, 0}; c08_ = {-rest.anode2, 0}; c10_ = {rest.tp66, 0}; c06_ = {rest.line, 0};
        X_ = {rest.anode1, rest.anode2, rest.tp67, rest.tp66, rest.tp65, rest.line};
        prev_ = X_;
        ok_ = true; iters_ = 0; maxIt_ = 0; samples_ = 0; damped_ = 0;
        rd_ = e_.rectifier; nvtR_ = rd_.n * rd_.Vt;
    }

    double step(double xin) {
        if (!ok_) return NAN;
        const double base09 = c09_.v + k09_ * c09_.i, base08 = c08_.v + k08_ * c08_.i;
        const double r10 = e_.r37 + k10_, base10 = c10_.v + k10_ * c10_.i, base06 = c06_.v + k06_ * c06_.i;
        std::array<double, 6> x = X_;
        if (o_.predictor && samples_ > 1) for (int i = 0; i < 6; ++i) x[i] = 2 * X_[i] - prev_[i];
        double drive = 0, u = 0, y = 0;
        int it = 0;
        bool conv = false;
        double trustL = 1e30, lastDl = 0.0;
        for (; it < o_.maxIterations; ++it) {
            // loop: drive(l)
            const double vc = baseline_ + x[5] - restLine_;
            const double A = gain_.attenuatorFactor(vc);
            const double dA = (gain_.attenuatorFactor(vc + 1e-7) - gain_.attenuatorFactor(vc - 1e-7)) * 5e6;
            u = A * xin;
            double slope = 0;
            y = clip(gain_.g0() * gain_.makeupTrial(u), slope);
            if (!std::isfinite(y)) { ok_ = false; return NAN; }
            drive = K_ * (wIn_ * xin + wOut_ * y);
            const double dD = K_ * wOut_ * slope * gain_.g0() * b0_ * xin * dA;
            const double va1 = x[0], va2 = x[1], p = x[2], q = x[3], t = x[4], l = x[5];
            // branch laws
            const double e1 = std::exp((va1 - p) / nvtR_), e2 = std::exp((va2 - p) / nvtR_);
            const double i1 = rd_.Is * (e1 - 1), g1 = rd_.Is * e1 / nvtR_;
            const double i2 = rd_.Is * (e2 - 1), g2 = rd_.Is * e2 / nvtR_;
            double ip, gp, ia, ga, ir, gr;
            st_->pre.eval(p - q, ip, gp);
            st_->attack.eval(t - l, ia, ga);
            st_->release.eval(l - t, ir, gr);
            const acfx::BjtSample qn = e_.qn09.evaluate(q - t);
            double f[6], J[36] = {0};
            f[0] = (e_.rail38 - va1) / e_.r34 + (drive - va1 - base09) / k09_ - i1;
            J[0 * 6 + 0] = -1 / e_.r34 - 1 / k09_ - g1; J[0 * 6 + 2] = g1; J[0 * 6 + 5] = dD / k09_;
            f[1] = (e_.rail38 - va2) / e_.r33 + (-drive - va2 - base08) / k08_ - i2;
            J[1 * 6 + 1] = -1 / e_.r33 - 1 / k08_ - g2; J[1 * 6 + 2] = g2; J[1 * 6 + 5] = -dD / k08_;
            f[2] = i1 + i2 - (p - e_.rail32) / e_.r35 - (p - q) / e_.r36 - ip;
            J[2 * 6 + 0] = g1; J[2 * 6 + 1] = g2; J[2 * 6 + 2] = -g1 - g2 - 1 / e_.r35 - 1 / e_.r36 - gp;
            J[2 * 6 + 3] = 1 / e_.r36 + gp;
            f[3] = (p - q) / e_.r36 + ip - qn.iB - (q - base10) / r10;
            J[3 * 6 + 2] = 1 / e_.r36 + gp; J[3 * 6 + 3] = -1 / e_.r36 - gp - qn.gB - 1 / r10; J[3 * 6 + 4] = qn.gB;
            f[4] = qn.iE - (t - e_.theveninEb) / e_.rb - (t - l) / e_.r40 - ia + ir;
            J[4 * 6 + 3] = qn.gE; J[4 * 6 + 4] = -qn.gE - 1 / e_.rb - 1 / e_.r40 - ga - gr; J[4 * 6 + 5] = 1 / e_.r40 + ga + gr;
            f[5] = (t - l) / e_.r40 + ia - ir - l / e_.leakOhm - (l - base06) / k06_;
            J[5 * 6 + 4] = 1 / e_.r40 + ga + gr; J[5 * 6 + 5] = -1 / e_.r40 - ga - gr - 1 / e_.leakOhm - 1 / k06_;
            double dx[6];
            if (!solve6(J, f, dx)) { ok_ = false; return NAN; }  // solves J dx = -f
            // pnjlim on d1, d2, vbe as one damping factor
            double lambda = 1.0;
            const auto limitOn = [&](double vold, double dv, const acfx::JunctionLimit& lim) {
                if (dv == 0) return;
                const double want = vold + dv;
                const double got = acfx::limitJunctionStep(want, vold, lim);
                if (got != want) lambda = std::fmin(lambda, (got - vold) / dv);
            };
            limitOn(va1 - p, dx[0] - dx[2], e_.rectifierLimit);
            limitOn(va2 - p, dx[1] - dx[2], e_.rectifierLimit);
            limitOn(q - t, dx[3] - dx[4], e_.vbeLimit);
            // adaptive trust region on the line (the loop variable): a reversal halves the allowed step
            if (dx[5] * lastDl < 0.0 && std::fabs(dx[5]) > 1e-3) trustL = 0.5 * std::fabs(dx[5]); else trustL *= 2.0;
            if (std::fabs(lambda * dx[5]) > trustL) { lambda = trustL / std::fabs(dx[5]); }
            lastDl = lambda * dx[5];
            double maxStep = 0;
            for (int i = 0; i < 6; ++i) { maxStep = std::fmax(maxStep, std::fabs(dx[i])); x[i] += lambda * dx[i]; }
            if (lambda < 1.0) ++damped_;
            if (debug) std::printf("   s%ld it%d lambda %.3e maxStep %.3e d1 %.4f d2 %.4f vbe %.4f l %.6f drive %.4f\n", samples_, it, lambda, maxStep, x[0]-x[2], x[1]-x[2], x[3]-x[4], x[5], drive);
            if (!(maxStep < 1e3)) { ok_ = false; return NAN; }
            if (lambda == 1.0 && maxStep < o_.newtonTolV) { conv = true; ++it; break; }
        }
        if (!conv) { ok_ = false; return NAN; }
        {
            const double vc = baseline_ + x[5] - restLine_;
            u = gain_.attenuatorFactor(vc) * xin;
            double slope;
            y = clip(gain_.g0() * gain_.makeupTrial(u), slope);
            drive = K_ * (wIn_ * xin + wOut_ * y);
        }
        c09_ = {drive - x[0], ((drive - x[0]) - base09) / k09_};
        c08_ = {-drive - x[1], ((-drive - x[1]) - base08) / k08_};
        const double i10 = (x[3] - base10) / r10;
        c10_ = {base10 + k10_ * i10, i10};
        c06_ = {x[5], (x[5] - base06) / k06_};
        prev_ = X_; X_ = x;
        gain_.makeupAccept(u);
        iters_ += it; maxIt_ = it > maxIt_ ? it : maxIt_; ++samples_;
        return y;
    }
    double controlVolts() const { return ok_ ? baseline_ + X_[5] - restLine_ : NAN; }
    bool ok() const { return ok_; }
    double meanIterations() const { return samples_ ? double(iters_) / samples_ : 0; }
    int maxIterations() const { return maxIt_; }
    double dampedPerSample() const { return samples_ ? double(damped_) / samples_ : 0; }
    const std::array<double, 6>& nodes() const { return X_; }

private:
    struct Committed { double v, i; };
    // Gaussian elimination with partial pivoting, 6x6, J dx = -f
    static bool solve6(double* J, const double* f, double* dx) {
        double b[6];
        for (int i = 0; i < 6; ++i) b[i] = -f[i];
        for (int c = 0; c < 6; ++c) {
            int piv = c; double best = std::fabs(J[c * 6 + c]);
            for (int r = c + 1; r < 6; ++r) { const double v = std::fabs(J[r * 6 + c]); if (v > best) { best = v; piv = r; } }
            if (best == 0) return false;
            if (piv != c) { for (int k = 0; k < 6; ++k) std::swap(J[c * 6 + k], J[piv * 6 + k]); std::swap(b[c], b[piv]); }
            const double inv = 1.0 / J[c * 6 + c];
            for (int r = c + 1; r < 6; ++r) {
                const double m = J[r * 6 + c] * inv;
                if (m == 0) continue;
                for (int k = c; k < 6; ++k) J[r * 6 + k] -= m * J[c * 6 + k];
                b[r] -= m * b[c];
            }
        }
        for (int r = 5; r >= 0; --r) {
            double s = b[r];
            for (int k = r + 1; k < 6; ++k) s -= J[r * 6 + k] * dx[k];
            dx[r] = s / J[r * 6 + r];
        }
        return true;
    }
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
public:
    bool debug = false;
private:
    R6Options o_{};
    const StringTables* st_ = nullptr;
    lab::DetectorElements e_{};
    acfx::Diode rd_{};
    double nvtR_ = 0, restLine_ = 0;
    lab::GainStage gain_{};
    const lab::LimiterTable* table_ = nullptr;
    double baseline_ = 0, wIn_ = 0, wOut_ = 0, K_ = 0, b0_ = 0;
    double k08_ = 0, k09_ = 0, k10_ = 0, k06_ = 0;
    Committed c08_{}, c09_{}, c10_{}, c06_{};
    std::array<double, 6> X_{}, prev_{};
    bool ok_ = false;
    long iters_ = 0, samples_ = 0, damped_ = 0;
    int maxIt_ = 0;
};
}  // namespace proto
