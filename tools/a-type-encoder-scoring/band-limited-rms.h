#pragma once

// band-limited-rms.h: the AC RMS of a window of whole cycles, exact for a band-limited periodic
// signal (host-side tool code, not core code).
//
// Models: the C3/C4 level measurement as the operator ruled it on 2026-12-16 (plan
//   docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, "Operator, 2026-12-16";
//   validation-method.md, C3): in place of the 64-phase Catmull-Rom cycle RMS, which under-reads
//   a sine at 48 kHz (−0.019 dB at 5 kHz, −0.18 dB at 9 kHz, about −1.3 dB at 15 kHz), the
//   window's samples are fitted by least squares with a constant and every harmonic of the known
//   frequency f strictly below Nyquist, k·f < fs/2, k = 1..K:
//       x[m] ≈ c + Σ_k (a_k·cos(k·ω·m) + b_k·sin(k·ω·m)),   ω = 2π·f/fs,  m = 0..n−1,
//   and the AC RMS is √(Σ_k (a_k² + b_k²)/2), the RMS over a period of the fitted periodic signal
//   with its mean removed. For a signal that is periodic at f and band-limited below Nyquist the
//   fit is exact, whatever the window's alignment to the sample grid (a cycle need not be a whole
//   number of samples), so the window is exactly the whole cycles it names. The window holds the
//   samples whose times n/fs lie in [stop − cycles/f, stop).
//   The normal equations' Gram matrix is formed in closed form (Σ cos(a·m) and Σ sin(a·m) over
//   m = 0..n−1, the Dirichlet sums) and factored once per (fs, f, n) by Cholesky; each window then
//   costs one pass over its samples (the harmonics' phasors by recurrence from e^(jωm), computed
//   directly per sample) and two triangular solves.
// Omits: content not at a multiple of f (noise, an unsettled transient, an alias of a harmonic
//   above Nyquist), which the fit leaves in its residual; a component exactly at Nyquist
//   (k·f = fs/2, whose sine column vanishes), which is not modelled. A Gram matrix that is not
//   numerically positive definite is an error naming f, fs and n, never worked around.
// Reference: no TypeScript counterpart; the TypeScript scorer and the baseline report use the
//   Catmull-Rom cycle RMS (settled-run.ts cycleRms, kept in settling.h for the comparison and
//   for C6).

#include <cmath>
#include <complex>
#include <cstddef>
#include <map>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

// The samples a window of whole cycles ending at stopSeconds covers: n/fs in [stop − cycles/f, stop).
struct SampleWindow {
    std::size_t first;
    std::size_t count;
};

inline SampleWindow sampleWindow(double sampleRateHz, double frequencyHz, double stopSeconds, int cycles) {
    if (!(sampleRateHz > 0) || !(frequencyHz > 0) || cycles <= 0) {
        throw std::invalid_argument("sampleWindow: the rate, the frequency and the cycle count must be positive");
    }
    const double start = stopSeconds - cycles / frequencyHz;
    if (start < 0) {
        throw std::invalid_argument("sampleWindow: " + std::to_string(cycles) + " cycles do not fit before " +
                                    std::to_string(stopSeconds) + " s");
    }
    const auto first = static_cast<std::size_t>(std::ceil(start * sampleRateHz - 1e-9));
    const auto end = static_cast<std::size_t>(std::ceil(stopSeconds * sampleRateHz - 1e-9));
    return {first, end - first};
}

// The number of harmonics of f strictly below Nyquist at fs.
inline int harmonicsBelowNyquist(double sampleRateHz, double frequencyHz) {
    int k = 0;
    while ((k + 1) * frequencyHz < sampleRateHz / 2) {
        ++k;
    }
    if (k == 0) {
        throw std::invalid_argument("harmonicsBelowNyquist: " + std::to_string(frequencyHz) +
                                    " Hz is not below Nyquist at " + std::to_string(sampleRateHz) + " Hz");
    }
    return k;
}

// The least-squares fit of a constant and the harmonics below Nyquist over n consecutive samples.
class HarmonicWindowFit {
public:
    HarmonicWindowFit(double sampleRateHz, double frequencyHz, std::size_t n)
        : sampleRateHz_(sampleRateHz), frequencyHz_(frequencyHz), n_(n),
          harmonics_(harmonicsBelowNyquist(sampleRateHz, frequencyHz)),
          omega_(2.0 * std::numbers::pi * frequencyHz / sampleRateHz) {
        const std::size_t dim = dimension();
        if (n_ < 2 * dim) {
            throw std::invalid_argument("HarmonicWindowFit: " + std::to_string(n_) + " samples for " +
                                        std::to_string(dim) + " unknowns at " + std::to_string(frequencyHz_) + " Hz");
        }
        factor_.assign(dim * (dim + 1) / 2, 0.0);
        for (std::size_t i = 0; i < dim; ++i) {
            for (std::size_t j = 0; j <= i; ++j) {
                at(i, j) = gram(i, j);
            }
        }
        choleskyInPlace();
    }

    int harmonics() const { return harmonics_; }
    std::size_t samples() const { return n_; }

    // The fitted coefficients: [c, a_1, b_1, ..., a_K, b_K], phases counted from the window's first sample.
    std::vector<double> coefficients(std::span<const double> window) const {
        if (window.size() != n_) {
            throw std::invalid_argument("HarmonicWindowFit: a window of " + std::to_string(window.size()) +
                                        " samples given to a fit for " + std::to_string(n_));
        }
        const std::size_t dim = dimension();
        std::vector<double> rhs(dim, 0.0);
        for (std::size_t m = 0; m < n_; ++m) {
            const double y = window[m];
            if (!std::isfinite(y)) {
                throw std::invalid_argument("HarmonicWindowFit: sample " + std::to_string(m) + " is not finite");
            }
            const double theta = omega_ * static_cast<double>(m);
            const std::complex<double> z(std::cos(theta), std::sin(theta));
            std::complex<double> w(1.0, 0.0);
            rhs[0] += y;
            for (int k = 1; k <= harmonics_; ++k) {
                w *= z;
                rhs[2 * k - 1] += y * w.real();
                rhs[2 * k] += y * w.imag();
            }
        }
        // L·L^T·x = rhs.
        for (std::size_t i = 0; i < dim; ++i) {
            double s = rhs[i];
            for (std::size_t j = 0; j < i; ++j) s -= at(i, j) * rhs[j];
            rhs[i] = s / at(i, i);
        }
        for (std::size_t ii = dim; ii-- > 0;) {
            double s = rhs[ii];
            for (std::size_t j = ii + 1; j < dim; ++j) s -= at(j, ii) * rhs[j];
            rhs[ii] = s / at(ii, ii);
        }
        return rhs;
    }

    // The AC RMS of the fitted periodic signal.
    double acRms(std::span<const double> window) const {
        const std::vector<double> c = coefficients(window);
        double power = 0;
        for (int k = 1; k <= harmonics_; ++k) {
            power += c[2 * k - 1] * c[2 * k - 1] + c[2 * k] * c[2 * k];
        }
        return std::sqrt(power / 2.0);
    }

private:
    std::size_t dimension() const { return 2 * static_cast<std::size_t>(harmonics_) + 1; }
    double& at(std::size_t i, std::size_t j) { return factor_[i * (i + 1) / 2 + j]; }
    double at(std::size_t i, std::size_t j) const { return factor_[i * (i + 1) / 2 + j]; }

    // Σ cos(a·m) and Σ sin(a·m), m = 0..n−1, a = q·ω for a whole q.
    void dirichlet(long q, double& cosSum, double& sinSum) const {
        const double a = std::remainder(static_cast<double>(q) * omega_, 2.0 * std::numbers::pi);
        if (a == 0.0) {
            cosSum = static_cast<double>(n_);
            sinSum = 0.0;
            return;
        }
        const double n = static_cast<double>(n_);
        const double ratio = std::sin(n * a / 2.0) / std::sin(a / 2.0);
        cosSum = ratio * std::cos((n - 1.0) * a / 2.0);
        sinSum = ratio * std::sin((n - 1.0) * a / 2.0);
    }

    // Column i: 0 the constant; 2k−1 cos(kωm); 2k sin(kωm).
    double gram(std::size_t i, std::size_t j) const {
        const long ki = static_cast<long>((i + 1) / 2), kj = static_cast<long>((j + 1) / 2);
        const bool si = i != 0 && i % 2 == 0, sj = j != 0 && j % 2 == 0;
        double cMinus, sMinus, cPlus, sPlus;
        dirichlet(ki - kj, cMinus, sMinus);
        dirichlet(ki + kj, cPlus, sPlus);
        if (!si && !sj) return 0.5 * (cMinus + cPlus);      // cos·cos
        if (si && sj) return 0.5 * (cMinus - cPlus);        // sin·sin
        if (si && !sj) return 0.5 * (sPlus + sMinus);       // sin(ki)·cos(kj)
        return 0.5 * (sPlus - sMinus);                      // cos(ki)·sin(kj)
    }

    void choleskyInPlace() {
        const std::size_t dim = dimension();
        double largest = 0;
        for (std::size_t i = 0; i < dim; ++i) largest = std::fmax(largest, at(i, i));
        const double floor = static_cast<double>(dim) * 1e-13 * largest;
        for (std::size_t j = 0; j < dim; ++j) {
            double d = at(j, j);
            for (std::size_t k = 0; k < j; ++k) d -= at(j, k) * at(j, k);
            if (!(d > floor)) {
                throw std::runtime_error("HarmonicWindowFit: the Gram matrix is not numerically positive definite at " +
                                         std::to_string(frequencyHz_) + " Hz, " + std::to_string(sampleRateHz_) +
                                         " Hz, " + std::to_string(n_) + " samples (column " + std::to_string(j) + ")");
            }
            const double ljj = std::sqrt(d);
            at(j, j) = ljj;
            for (std::size_t i = j + 1; i < dim; ++i) {
                double s = at(i, j);
                const double* ri = &factor_[i * (i + 1) / 2];
                const double* rj = &factor_[j * (j + 1) / 2];
                for (std::size_t k = 0; k < j; ++k) s -= ri[k] * rj[k];
                at(i, j) = s / ljj;
            }
        }
    }

    double sampleRateHz_;
    double frequencyHz_;
    std::size_t n_;
    int harmonics_;
    double omega_;
    std::vector<double> factor_;  // the Cholesky factor, packed lower triangle
};

// The band-limited AC RMS of windows at one rate and frequency, the fit for each window length
// factored once and kept. Not thread-safe: one per worker.
class BandLimitedWindowMeter {
public:
    BandLimitedWindowMeter(double sampleRateHz, double frequencyHz)
        : sampleRateHz_(sampleRateHz), frequencyHz_(frequencyHz) {}

    double frequencyHz() const { return frequencyHz_; }
    double sampleRateHz() const { return sampleRateHz_; }

    // AC RMS of the `cycles` whole cycles ending at stopSeconds.
    double windowRms(std::span<const double> samples, double stopSeconds, int cycles) {
        const SampleWindow w = sampleWindow(sampleRateHz_, frequencyHz_, stopSeconds, cycles);
        if (w.first + w.count > samples.size()) {
            throw std::out_of_range("BandLimitedWindowMeter: the window ending at " + std::to_string(stopSeconds) +
                                    " s needs samples to " + std::to_string(w.first + w.count) + ", " +
                                    std::to_string(samples.size()) + " rendered");
        }
        return fitFor(w.count).acRms(samples.subspan(w.first, w.count));
    }

private:
    const HarmonicWindowFit& fitFor(std::size_t n) {
        auto it = fits_.find(n);
        if (it == fits_.end()) {
            it = fits_.emplace(n, HarmonicWindowFit(sampleRateHz_, frequencyHz_, n)).first;
        }
        return it->second;
    }

    double sampleRateHz_;
    double frequencyHz_;
    std::map<std::size_t, HarmonicWindowFit> fits_;
};

}  // namespace acfx::tools::a_type_encoder_scoring
