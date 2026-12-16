#pragma once
// Scratch prototype R6x: R9's iterates (6 nodes + junction unknowns d1, d2, vbe, each limited on its
// own by pnjlim) computed with a 6x6 solve: the identity rows d = node difference are substituted
// (Δd = Δnode-difference − f_d), so the junction voltages stay separate state at the cost of R6.
#include "r6.h"
#include <cstdio>

namespace proto {
#ifdef TRACK_RANGES
inline double gMin[3] = {1e9, 1e9, 1e9}, gMax[3] = {-1e9, -1e9, -1e9};
#endif

struct R6xOptions {
    double newtonTolV = 1e-10;
    int maxIterations = 100;
    bool predictor = false;
    bool pivot = true;
    bool fastBjt = false;  // one exp per Qn09 term (expm1 as exp − 1)
    bool fastGain = false; // analytic attenuator derivative, hunting limiter search
};

class R6xCompressor {
public:
    void prepare(int band, double rate, const lab::LimiterTables& lt, const StringTables& st, R6xOptions o) {
        o_ = o; st_ = &st;
        e_ = lab::detectorElementsForBand(band);
        const auto rest = lab::solveDetectorRest<lab::DriveNode::splitter>(e_, lab::kReferenceSolverTolerances);
        restLine_ = rest.line;
        gain_.prepare(band, rate, lt);
        table_ = &lt.band(band);
        const gen::BandParameters& p = gen::kBandParameters[band - 1];
        bp_ = &p;
        baselineRaw_ = rawA(p.baselineControlV, nullptr);
        hunt_ = 0;
        baseline_ = p.baselineControlV; wIn_ = p.detectorWeightInput; wOut_ = p.detectorWeightOutput;
        K_ = p.amplifierGain * p.gainCorrection;
        b0_ = gain_.makeupTrial(1.0) - gain_.makeupTrial(0.0);
        const double h = 1.0 / rate;
        k08_ = h / (2 * e_.c08); k09_ = h / (2 * e_.c09); k10_ = h / (2 * e_.c10); k06_ = h / (2 * e_.c06);
        c09_ = {-rest.anode1, 0}; c08_ = {-rest.anode2, 0}; c10_ = {rest.tp66, 0}; c06_ = {rest.line, 0};
        X_ = {rest.anode1, rest.anode2, rest.tp67, rest.tp66, rest.tp65, rest.line};
        D_ = {rest.anode1 - rest.tp67, rest.anode2 - rest.tp67, rest.tp66 - rest.tp65};
        prev_ = X_;
        ok_ = true; iters_ = 0; maxIt_ = 0; samples_ = 0; limitedIts_ = 0;
        nvtR_ = e_.rectifier.n * e_.rectifier.Vt; isR_ = e_.rectifier.Is;
        const auto& q = e_.qn09; nf_ = q.nf * q.Vt; ne_ = q.ne * q.Vt;
    }

    double step(double xin) {
        if (!ok_) return NAN;
        const double base09 = c09_.v + k09_ * c09_.i, base08 = c08_.v + k08_ * c08_.i;
        const double r10 = e_.r37 + k10_, base10 = c10_.v + k10_ * c10_.i, base06 = c06_.v + k06_ * c06_.i;
        std::array<double, 6> x = X_;
        std::array<double, 3> d = D_;
        if (o_.predictor && samples_ > 1) for (int i = 0; i < 6; ++i) x[i] = 2 * X_[i] - prev_[i];
        double drive = 0, u = 0, y = 0;
        int it = 0;
        bool conv = false;
        double trustL = 1e30, lastDl = 0.0;
        for (; it < o_.maxIterations; ++it) {
            const double vc = baseline_ + x[5] - restLine_;
            double A, dA;
            if (o_.fastGain) { double dr; A = rawA(vc, &dr) / baselineRaw_; dA = dr / baselineRaw_; }
            else { A = gain_.attenuatorFactor(vc); dA = (gain_.attenuatorFactor(vc + 1e-7) - gain_.attenuatorFactor(vc - 1e-7)) * 5e6; }
            u = A * xin;
            double slope = 0;
            y = o_.fastGain ? clipHunt(gain_.g0() * gain_.makeupTrial(u), slope) : clip(gain_.g0() * gain_.makeupTrial(u), slope);
            if (!std::isfinite(y)) { ok_ = false; return NAN; }
            drive = K_ * (wIn_ * xin + wOut_ * y);
            const double dD = K_ * wOut_ * slope * gain_.g0() * b0_ * xin * dA;
            const double va1 = x[0], va2 = x[1], p = x[2], q = x[3], t = x[4], l = x[5];
            const double e1 = std::exp(d[0] / nvtR_), e2 = std::exp(d[1] / nvtR_);
            const double i1 = isR_ * (e1 - 1), g1 = isR_ * e1 / nvtR_;
            const double i2 = isR_ * (e2 - 1), g2 = isR_ * e2 / nvtR_;
            double ip, gp, ia, ga, ir, gr;
            st_->pre.eval(p - q, ip, gp);
            st_->attack.eval(t - l, ia, ga);
            st_->release.eval(l - t, ir, gr);
            double iB, iE, gB, gE;
            bjt(d[2], iB, iE, gB, gE);
            // the identity rows' residuals
            const double f6 = d[0] - (va1 - p), f7 = d[1] - (va2 - p), f8 = d[2] - (q - t);
            double f[6], J[36] = {0};
            f[0] = (e_.rail38 - va1) / e_.r34 + (drive - va1 - base09) / k09_ - i1 + g1 * f6;
            J[0] = -1 / e_.r34 - 1 / k09_ - g1; J[2] = g1; J[5] = dD / k09_;
            f[1] = (e_.rail38 - va2) / e_.r33 + (-drive - va2 - base08) / k08_ - i2 + g2 * f7;
            J[7] = -1 / e_.r33 - 1 / k08_ - g2; J[8] = g2; J[11] = -dD / k08_;
            f[2] = i1 + i2 - (p - e_.rail32) / e_.r35 - (p - q) / e_.r36 - ip - g1 * f6 - g2 * f7;
            J[12] = g1; J[13] = g2; J[14] = -g1 - g2 - 1 / e_.r35 - 1 / e_.r36 - gp; J[15] = 1 / e_.r36 + gp;
            f[3] = (p - q) / e_.r36 + ip - iB - (q - base10) / r10 + gB * f8;
            J[20] = 1 / e_.r36 + gp; J[21] = -1 / e_.r36 - gp - gB - 1 / r10; J[22] = gB;
            f[4] = iE - (t - e_.theveninEb) / e_.rb - (t - l) / e_.r40 - ia + ir - gE * f8;
            J[27] = gE; J[28] = -gE - 1 / e_.rb - 1 / e_.r40 - ga - gr; J[29] = 1 / e_.r40 + ga + gr;
            f[5] = (t - l) / e_.r40 + ia - ir - l / e_.leakOhm - (l - base06) / k06_;
            J[34] = 1 / e_.r40 + ga + gr; J[35] = -1 / e_.r40 - ga - gr - 1 / e_.leakOhm - 1 / k06_;
            double dx[6];
            if (!(o_.pivot ? solve6p(J, f, dx) : solve6n(J, f, dx))) { ok_ = false; return NAN; }
            double dd[3] = {dx[0] - dx[2] - f6, dx[1] - dx[2] - f7, dx[3] - dx[4] - f8};
            if (dx[5] * lastDl < 0.0 && std::fabs(dx[5]) > 1e-3) trustL = 0.5 * std::fabs(dx[5]); else trustL *= 2.0;
            bool limited = false;
            if (std::fabs(dx[5]) > trustL) {
                const double sc = trustL / std::fabs(dx[5]);
                for (double& v : dx) v *= sc;
                for (double& v : dd) v *= sc;
                limited = true;
            }
            lastDl = dx[5];
            double maxStep = 0;
            for (int i = 0; i < 6; ++i) { maxStep = std::fmax(maxStep, std::fabs(dx[i])); x[i] += dx[i]; }
            const acfx::JunctionLimit* lims[3] = {&e_.rectifierLimit, &e_.rectifierLimit, &e_.vbeLimit};
            for (int j = 0; j < 3; ++j) {
                maxStep = std::fmax(maxStep, std::fabs(dd[j]));
                const double want = d[j] + dd[j];
                const double got = acfx::limitJunctionStep(want, d[j], *lims[j]);
                if (got != want) limited = true;
                d[j] = got;
            }
            if (limited) ++limitedIts_;
            if (!(maxStep < 1e3) || !std::isfinite(maxStep)) { ok_ = false; return NAN; }
            if (!limited && maxStep < o_.newtonTolV) { conv = true; ++it; break; }
        }
        if (!conv) { ok_ = false; return NAN; }
        {
            u = (o_.fastGain ? rawA(baseline_ + x[5] - restLine_, nullptr) / baselineRaw_ : gain_.attenuatorFactor(baseline_ + x[5] - restLine_)) * xin;
            double slope;
            y = o_.fastGain ? clipHunt(gain_.g0() * gain_.makeupTrial(u), slope) : clip(gain_.g0() * gain_.makeupTrial(u), slope);
            drive = K_ * (wIn_ * xin + wOut_ * y);
        }
        c09_ = {drive - x[0], ((drive - x[0]) - base09) / k09_};
        c08_ = {-drive - x[1], ((-drive - x[1]) - base08) / k08_};
        const double i10 = (x[3] - base10) / r10;
        c10_ = {base10 + k10_ * i10, i10};
        c06_ = {x[5], (x[5] - base06) / k06_};
        prev_ = X_; X_ = x; D_ = d;
#ifdef TRACK_RANGES
        { const double v[3] = {x[2] - x[3], x[4] - x[5], x[5] - x[4]}; for (int k = 0; k < 3; ++k) { gMin[k] = std::min(gMin[k], v[k]); gMax[k] = std::max(gMax[k], v[k]); } }
#endif
        gain_.makeupAccept(u);
        iters_ += it; lastIt_ = it; maxIt_ = it > maxIt_ ? it : maxIt_; ++samples_;
        return y;
    }
    double controlVolts() const { return ok_ ? baseline_ + X_[5] - restLine_ : NAN; }
    bool ok() const { return ok_; }
    double meanIterations() const { return samples_ ? double(iters_) / samples_ : 0; }
    int maxIterations() const { return maxIt_; }
    int lastIterations() const { return lastIt_; }
    double dampedPerSample() const { return samples_ ? double(limitedIts_) / samples_ : 0; }

private:
    struct Committed { double v, i; };
    void bjt(double vbe, double& iB, double& iE, double& gB, double& gE) const {
        if (vbe <= 0) { iB = iE = gB = gE = 0; return; }
        const auto& m = e_.qn09;
        double ec, ee, xc, xe;
        if (o_.fastBjt) { ec = std::exp(vbe / nf_); ee = std::exp(vbe / ne_); xc = ec - 1; xe = ee - 1; }
        else { xc = std::expm1(vbe / nf_); ec = std::exp(vbe / nf_); xe = std::expm1(vbe / ne_); ee = std::exp(vbe / ne_); }
        const double iC = m.Is * xc, gC = m.Is / nf_ * ec;
        iB = iC / m.bf + m.Ise * xe; gB = gC / m.bf + m.Ise / ne_ * ee;
        iE = iC + iB; gE = gC + gB;
    }
    static bool solve6p(double* J, const double* f, double* dx) {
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
        for (int r = 5; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < 6; ++k) s -= J[r * 6 + k] * dx[k]; dx[r] = s / J[r * 6 + r]; }
        return true;
    }
    // no pivoting, fixed order (the nodal matrix is diagonally dominant but for the loop column)
    static bool solve6n(double* J, const double* f, double* dx) {
        double b[6];
        for (int i = 0; i < 6; ++i) b[i] = -f[i];
        for (int c = 0; c < 6; ++c) {
            if (J[c * 6 + c] == 0) return false;
            const double inv = 1.0 / J[c * 6 + c];
            for (int r = c + 1; r < 6; ++r) {
                const double m = J[r * 6 + c] * inv;
                for (int k = c; k < 6; ++k) J[r * 6 + k] -= m * J[c * 6 + k];
                b[r] -= m * b[c];
            }
        }
        for (int r = 5; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < 6; ++k) s -= J[r * 6 + k] * dx[k]; dx[r] = s / J[r * 6 + r]; }
        return true;
    }
    // gain-stage.h's rawAttenuator with its derivative in Vc (d may be null)
    double rawA(double vc, double* d) const {
        const auto& p = *bp_;
        const double inf = INFINITY;
        const auto chan = [&](double gs, double src, double& r, double& dr) {
            const double xx = 1.0 - (gs * vc - src) / p.pinchOffV;
            if (xx > 0.0) { r = p.seriesOhm + p.r0Ohm / xx; dr = p.r0Ohm / (xx * xx) * (gs / p.pinchOffV); }
            else { r = inf; dr = 0.0; }
        };
        double r1, d1, r2, d2;
        chan(p.gateScaleQn01, p.sourceVoltsQn01, r1, d1);
        chan(p.gateScaleQn02, p.sourceVoltsQn02, r2, d2);
        const double shunt2 = r2 == inf ? 1.0 : r2 / (p.r08 + r2);
        const double dsh = r2 == inf ? 0.0 : p.r08 / ((p.r08 + r2) * (p.r08 + r2)) * d2;
        const double leg1 = p.r07 + r1, leg2 = r2 == inf ? inf : p.r08 + r2;
        double z, dz;
        if (leg1 == inf && leg2 == inf) { z = inf; dz = 0; }
        else if (leg1 == inf) { z = leg2; dz = d2; }
        else if (leg2 == inf) { z = leg1; dz = d1; }
        else { const double s = leg1 + leg2; z = (leg1 * leg2) / s; dz = (leg2 * leg2 * d1 + leg1 * leg1 * d2) / (s * s); }
        const double first = z == inf ? 1.0 : z / (p.r06 + z);
        const double dfi = z == inf ? 0.0 : p.r06 / ((p.r06 + z) * (p.r06 + z)) * dz;
        if (d) *d = dfi * shunt2 + first * dsh;
        return first * shunt2;
    }
    // the limiter, hunting from the last segment
    double clipHunt(double vth, double& slope) {
        const double a = std::fabs(vth);
        const auto& dr = table_->drive;
        const std::size_t last = dr.size() - 1;
        if (!(a <= dr[last])) return NAN;
        std::size_t k = hunt_;
        while (k > 0 && dr[k] > a) --k;
        while (k + 1 < last && dr[k + 1] <= a) ++k;
        hunt_ = k;
        const double v0 = table_->node[k], v1 = table_->node[k + 1];
        slope = (v1 - v0) / (dr[k + 1] - dr[k]);
        const double v = v0 + ((v1 - v0) * (a - dr[k])) / (dr[k + 1] - dr[k]);
        return vth < 0.0 ? -v : v;
    }
    double clip(double vth, double& slope) const {
        const double a = std::fabs(vth);
        const auto& dr = table_->drive;
        const std::size_t last = dr.size() - 1;
        if (!(a <= dr[last])) return NAN;
        std::size_t lo = 0, hi = last;
        while (hi - lo > 1) { const std::size_t mid = (lo + hi) >> 1; if (dr[mid] <= a) lo = mid; else hi = mid; }
        const double v0 = table_->node[lo], v1 = table_->node[hi];
        slope = (v1 - v0) / (dr[hi] - dr[lo]);
        const double v = v0 + ((v1 - v0) * (a - dr[lo])) / (dr[hi] - dr[lo]);
        return vth < 0.0 ? -v : v;
    }
    R6xOptions o_{};
    const gen::BandParameters* bp_ = nullptr;
    double baselineRaw_ = 1.0;
    std::size_t hunt_ = 0;
    const StringTables* st_ = nullptr;
    lab::DetectorElements e_{};
    double nvtR_ = 0, isR_ = 0, nf_ = 0, ne_ = 0, restLine_ = 0;
    lab::GainStage gain_{};
    const lab::LimiterTable* table_ = nullptr;
    double baseline_ = 0, wIn_ = 0, wOut_ = 0, K_ = 0, b0_ = 0;
    double k08_ = 0, k09_ = 0, k10_ = 0, k06_ = 0;
    Committed c08_{}, c09_{}, c10_{}, c06_{};
    std::array<double, 6> X_{}, prev_{};
    std::array<double, 3> D_{};
    bool ok_ = false;
    long iters_ = 0, samples_ = 0, limitedIts_ = 0;
    int maxIt_ = 0, lastIt_ = 0;
};
}  // namespace proto
