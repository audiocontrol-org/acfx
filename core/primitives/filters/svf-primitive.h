#pragma once

#include <cstdint>

#include "Filters/svf.h" // DaisySP — pinned via CPM (cmake/dependencies.cmake)

// A thin, allocation-free, mode-selectable wrapper over DaisySP's proven Svf
// (research.md decision 1). DaisySP is a platform-independent pure-DSP math
// library, so wrapping it here keeps core/ free of any platform headers
// (Constitution IV). The wrapper owns mode selection + reset; the per-sample math
// is DaisySP's.

namespace acfx {

enum class SvfMode : std::uint8_t { lowpass, highpass, bandpass };

// The setRes() value that makes this filter a Butterworth (Q = 1/sqrt(2))
// section. DaisySP's Svf is a Chamberlin state-variable filter whose damping
// term is 1/Q, and SetRes maps r to damping as
//     damp = 2 * (1 - r^(1/4))
// (DaisySP Source/Filters/svf.cpp, Svf::SetRes; capped by
// min(2, 2/freq - freq/2), which does not bind far below fs/3). Butterworth
// needs damp = sqrt(2), so
//     r^(1/4) = 1 - sqrt(2)/2  =>  r = (1 - sqrt(2)/2)^4 ~= 0.0073593.
inline constexpr float kSvfButterworthRootRes = 1.0f - 0.70710678118654752f;
inline constexpr float kSvfButterworthRes = kSvfButterworthRootRes * kSvfButterworthRootRes *
                                            kSvfButterworthRootRes * kSvfButterworthRootRes;

class SvfPrimitive {
public:
    // Prepare the filter for a sample rate. Clears internal state.
    void init(float sampleRate) noexcept {
        sampleRate_ = sampleRate;
        svf_.Init(sampleRate);
    }

    // f in Hz. DaisySP requires 0 < f < sampleRate/3; the caller (SvfEffect)
    // clamps cutoff into that range before calling.
    void setFreq(float hz) noexcept { svf_.SetFreq(hz); }

    // r in [0, 1] (DaisySP stability bound).
    void setRes(float r) noexcept { svf_.SetRes(r); }

    // Drive of DaisySP's cubic band-state soft clip, d in [0, 10]. The applied
    // cubic coefficient is (d / 10) * res, recomputed on every setRes/setDrive;
    // DaisySP's Init leaves it at 0.5 until one of them is called. d = 0 is the
    // neutral (linear) value.
    void setDrive(float d) noexcept { svf_.SetDrive(d); }

    void setMode(SvfMode mode) noexcept { mode_ = mode; }
    SvfMode mode() const noexcept { return mode_; }

    // Re-initialize to a cleared-but-prepared state (DaisySP's Init clears state).
    void reset() noexcept { svf_.Init(sampleRate_); }

    // Process one sample, returning the currently-selected mode's output.
    // Allocation-free, bounded work (Constitution VI).
    float process(float in) noexcept {
        svf_.Process(in);
        switch (mode_) {
        case SvfMode::highpass:
            return svf_.High();
        case SvfMode::bandpass:
            return svf_.Band();
        case SvfMode::lowpass:
        default:
            return svf_.Low();
        }
    }

private:
    daisysp::Svf svf_{};
    float sampleRate_ = 48000.0f;
    SvfMode mode_ = SvfMode::lowpass;
};

} // namespace acfx
