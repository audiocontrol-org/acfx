// SPDX-License-Identifier: MIT
#pragma once

// K-weighting for loudness metering (ITU-R BS.1770): a high-shelf "head" stage
// followed by a 38 Hz high-pass (RLB) stage, one biquad each. Coefficients for
// any sample rate come from the bilinear transform of the BS.1770 analogue
// parameters, using the libebur128 derivation (shelf f0 1681.97 Hz, +4 dB,
// Q 0.7072; high-pass f0 38.14 Hz, Q 0.5003). At 48 kHz this reproduces the
// published BS.1770 table. Models one channel's weighting filter only; it does
// not gate, integrate or apply channel weights (see short-term-loudness.h).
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

    double process(double x) noexcept {
        const double y1 = shelf_.b0 * x + s1a_;
        s1a_ = shelf_.b1 * x - shelf_.a1 * y1 + s2a_;
        s2a_ = shelf_.b2 * x - shelf_.a2 * y1;
        const double y2 = highPass_.b0 * y1 + s1b_;
        s1b_ = highPass_.b1 * y1 - highPass_.a1 * y2 + s2b_;
        s2b_ = highPass_.b2 * y1 - highPass_.a2 * y2;
        return y2;
    }

private:
    Biquad shelf_{1, 0, 0, 0, 0};
    Biquad highPass_{1, 0, 0, 0, 0};
    double s1a_ = 0.0, s2a_ = 0.0, s1b_ = 0.0, s2b_ = 0.0;
};

}  // namespace acfx::metering
