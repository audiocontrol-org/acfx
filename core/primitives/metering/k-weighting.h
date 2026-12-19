// SPDX-License-Identifier: MIT
#pragma once

// K-weighting for loudness metering (ITU-R BS.1770): a high-shelf "head" stage
// followed by a 38 Hz high-pass (RLB) stage, one biquad each. Coefficients for
// any sample rate come from the bilinear transform of the BS.1770 analogue
// parameters, using the libebur128 derivation (shelf f0 1681.97 Hz, +4 dB,
// Q 0.7072; high-pass f0 38.14 Hz, Q 0.5003). At 48 kHz this reproduces the
// published BS.1770 table. Models one channel's weighting filter only; it does
// not gate, integrate or apply channel weights (see short-term-loudness.h).
// Subnormals: an input whose magnitude is below 1e-30 (-600 dB, far below
// anything a loudness reading can show) becomes a zero of its own sign, and so
// do a stage's two state values together once both are below it (one alone
// would break the near-cancelling pair and ring at that level). With nothing
// driving it the filter settles at exactly zero instead of decaying through the
// subnormal range (the 38 Hz high-pass's poles sit near 1), and the squares a
// meter takes of its output stay normal. A metering filter only: it never
// touches an audio output. NaN and infinities pass unchanged.
// The process() path is allocation-free and noexcept. Portable core: stdlib only.

#include <cmath>
#include <stdexcept>

namespace acfx::metering {

struct Biquad {
    double b0, b1, b2, a1, a2;
};

struct KWeightingCoefficients {
    Biquad shelf;
    Biquad highPass;
};

// Throws std::invalid_argument for a sample rate <= 0.
inline KWeightingCoefficients kWeightingFor(double sampleRate) {
    if (!(sampleRate > 0.0))
        throw std::invalid_argument("kWeightingFor: sample rate must be positive");
    const double pi = 3.14159265358979323846;

    const double shelfF0 = 1681.974450955533;
    const double shelfGainDb = 3.999843853973347;
    const double shelfQ = 0.7071752369554196;
    const double kS = std::tan(pi * shelfF0 / sampleRate);
    const double vh = std::pow(10.0, shelfGainDb / 20.0);
    const double vb = std::pow(vh, 0.499666774155);
    const double a0S = 1.0 + kS / shelfQ + kS * kS;
    Biquad shelf{(vh + vb * kS / shelfQ + kS * kS) / a0S,
                 2.0 * (kS * kS - vh) / a0S,
                 (vh - vb * kS / shelfQ + kS * kS) / a0S,
                 2.0 * (kS * kS - 1.0) / a0S,
                 (1.0 - kS / shelfQ + kS * kS) / a0S};

    const double hpF0 = 38.13547087602444;
    const double hpQ = 0.5003270373238773;
    const double kH = std::tan(pi * hpF0 / sampleRate);
    const double a0H = 1.0 + kH / hpQ + kH * kH;
    Biquad highPass{1.0, -2.0, 1.0,
                    2.0 * (kH * kH - 1.0) / a0H,
                    (1.0 - kH / hpQ + kH * kH) / a0H};

    return {shelf, highPass};
}

// Below this magnitude an input or state value is flushed to a zero of its sign.
inline constexpr double kKWeightingFlushBelow = 1e-30;

// One channel of K-weighting, each stage a transposed direct form II biquad.
class KWeighting {
public:
    void prepare(double sampleRate) {
        const KWeightingCoefficients c = kWeightingFor(sampleRate);
        shelf_ = c.shelf;
        highPass_ = c.highPass;
        reset();
    }

    void reset() noexcept { s1a_ = s2a_ = s1b_ = s2b_ = 0.0; }

    double process(double input) noexcept {
        const double x = flush(input);
        const double y1 = shelf_.b0 * x + s1a_;
        s1a_ = shelf_.b1 * x - shelf_.a1 * y1 + s2a_;
        s2a_ = shelf_.b2 * x - shelf_.a2 * y1;
        flushPair(s1a_, s2a_);
        const double y2 = highPass_.b0 * y1 + s1b_;
        s1b_ = highPass_.b1 * y1 - highPass_.a1 * y2 + s2b_;
        s2b_ = highPass_.b2 * y1 - highPass_.a2 * y2;
        flushPair(s1b_, s2b_);
        return y2;
    }

    // Calls fn(double) on each of the four state values (the tests' subnormal and finiteness checks).
    template <class Fn>
    void visitState(Fn&& fn) const {
        fn(s1a_);
        fn(s2a_);
        fn(s1b_);
        fn(s2b_);
    }

private:
    static double flush(double v) noexcept { return std::fabs(v) < kKWeightingFlushBelow ? v * 0.0 : v; }
    static void flushPair(double& s1, double& s2) noexcept {
        if (std::fabs(s1) < kKWeightingFlushBelow && std::fabs(s2) < kKWeightingFlushBelow) {
            s1 *= 0.0;
            s2 *= 0.0;
        }
    }

    Biquad shelf_{1, 0, 0, 0, 0};
    Biquad highPass_{1, 0, 0, 0, 0};
    double s1a_ = 0.0, s2a_ = 0.0, s1b_ = 0.0, s2b_ = 0.0;
};

}  // namespace acfx::metering
