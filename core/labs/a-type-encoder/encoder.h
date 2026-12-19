#pragma once

// encoder.h: the A-type encoder lab's whole encoder, the adopted model: the input low-pass, each
// on band's filter and compressor, the line network, the addition network and the output sum.
//
// Models (tools/a-type-encoder-research/src/block-sim.ts createBlockModel, in its order per
//   sample): v33 = the input low-pass of pin 10 (pin 10 to tp35 a unity buffer, the filter driver
//   unity); for each band that is on, y = compressor.step(bandFilter.step(v33)), an off band's y
//   0 and its filter and compressor not computed; the line network stepped with y1..y4; the
//   addition network stepped with the line voltage; tp33 = v33, pin 8 = the addition network's
//   pin8 node, pin 4 = outputSumGain·(v33 + outputSumRecordScale·tp61). The filters are the
//   generated realisations run in direct form II transposed (block-sim.ts iir).
// Decision 7 (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md): the first band
//   failure is kept by value in status(); from that sample on nothing is solved and every tap,
//   and every controlVolts(), is quiet NaN.
// Omits: the classic detectors and the reference's observer; the small-signal analysis.
//   controlVolts() of a band that is off is quiet NaN (the reference does not compute it).
// Real-time: prepare() throws (a rate with no generated tables or a bandsOn with no generated
//   line configuration, each named; the bands' own refusals); processSample(), process() and the
//   accessors allocate, lock and throw nothing, except compressor(band), which is not for the audio
//   path and throws for a band outside 1-4. process() requires equal span lengths (below).

#include "dsp/span.h"
#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "primitives/a-type-encoder/a-type-encoder-filter-tables.h"
#include "primitives/a-type-encoder/a-type-encoder-summing-tables.h"
#include "primitives/a-type-encoder/generated-filter.h"
#include "primitives/a-type-encoder/solve-status.h"
#include "labs/a-type-encoder/band-compressor.h"
#include "primitives/a-type-encoder/summing-networks.h"

#include <array>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>

namespace acfx::labs::a_type_encoder {

// The lab's own classes stay in the labs namespace; the pieces it shares with the real-time engine
// (the generated tables, the gain stage, the detector system, the solve status) are the
// primitives' (core/primitives/a-type-encoder/, namespace acfx::a_type_encoder), named here one by
// one (no using-directive, so nothing else of the primitives' namespace leaks into the lab's).
namespace generated = ::acfx::a_type_encoder::generated;
using ::acfx::a_type_encoder::DriveNode;
using ::acfx::a_type_encoder::EncoderStatus;
using ::acfx::a_type_encoder::EncoderTaps;
using ::acfx::a_type_encoder::GeneratedFilter;
using ::acfx::a_type_encoder::LimiterTables;
using ::acfx::a_type_encoder::ResidualCheck;
using ::acfx::a_type_encoder::SolveFailure;
using ::acfx::a_type_encoder::SolveStatus;
using ::acfx::a_type_encoder::SolverTolerances;
using ::acfx::a_type_encoder::SummingStepper;

class Encoder {
public:
    using Compressor = BandCompressor<DetectorCircuit<DriveNode::splitter>>;

    void prepare(double sampleRateHz, const std::array<bool, 4>& bandsOn, const LimiterTables& tables,
                 const SolverTolerances& tolerances) {
        status_ = EncoderStatus{};  // notPrepared until this prepare completes (a throw leaves it so)
        const generated::RateFilterTables* filters = nullptr;
        for (const generated::RateFilterTables& r : generated::kFilterTables) {
            if (r.sampleRateHz == sampleRateHz) filters = &r;
        }
        const generated::RateSummingTables* summing = nullptr;
        for (const generated::RateSummingTables& r : generated::kSummingTables) {
            if (r.sampleRateHz == sampleRateHz) summing = &r;
        }
        if (filters == nullptr || summing == nullptr) {
            throw std::invalid_argument("a-type encoder: no generated tables at " + std::to_string(sampleRateHz) +
                                        " Hz (generated: 44100, 48000, 64000, 88200, 96000, 176400, 192000, 320000 Hz)");
        }
        int configuration = -1;
        for (int c = 0; c < generated::kLineConfigurationCount; ++c) {
            bool same = true;
            for (int b = 0; b < 4; ++b) {
                same = same && generated::kLineConfigurationBandsOn[c][b] == bandsOn[static_cast<std::size_t>(b)];
            }
            if (same) configuration = c;
        }
        if (configuration < 0) {
            std::string named;
            for (int b = 0; b < 4; ++b) named += bandsOn[static_cast<std::size_t>(b)] ? "1" : "0";
            throw std::invalid_argument("a-type encoder: bands on " + named +
                                        " (bands 1-4) has no generated line configuration (the generated "
                                        "tables should hold all 16 band combinations)");
        }
        bandsOn_ = bandsOn;
        lowPass_.prepare(filters->inputLowPass);
        for (int b = 0; b < 4; ++b) {
            if (!bandsOn[static_cast<std::size_t>(b)]) {
                compressors_[static_cast<std::size_t>(b)] = Compressor{};  // never prepared: notPrepared
                continue;
            }
            bandFilters_[static_cast<std::size_t>(b)].prepare(filters->bandFilter[b]);
            compressors_[static_cast<std::size_t>(b)].prepare(b + 1, sampleRateHz, tables, tolerances);
        }
        const generated::SummingTable& line = summing->line[configuration];
        line_.prepare(line);
        addition_.prepare(summing->addition);
        lineIndex_ = line.line;
        pin8Index_ = summing->addition.pin8;
        tp61Index_ = summing->addition.tp61;
        status_ = EncoderStatus{SolveStatus{SolveFailure::none, 0, 0, 0, -1, ResidualCheck{}, 0.0}};
    }

    EncoderTaps processSample(double pin10) noexcept {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        if (!status_.ok()) {
            return EncoderTaps{nan, nan, nan};
        }
        const double v33 = lowPass_.step(pin10);
        std::array<double, 4> ys{};
        for (std::size_t b = 0; b < 4; ++b) {
            if (!bandsOn_[b]) continue;
            ys[b] = compressors_[b].step(bandFilters_[b].step(v33));
            if (!compressors_[b].status().ok()) {
                status_.first = compressors_[b].status();
                return EncoderTaps{nan, nan, nan};
            }
        }
        line_.step(ys.data());
        const double lineIn = line_.voltage(lineIndex_);
        addition_.step(&lineIn);
        const double tp61 = addition_.voltage(tp61Index_);
        return EncoderTaps{v33, addition_.voltage(pin8Index_),
                           generated::kOutputSumGain * (v33 + generated::kOutputSumRecordScale * tp61)};
    }

    // processSample() over a block. Precondition, checked once per block before the loop: pin10
    // and the three tap spans have the same length. If they do not, nothing is processed (the
    // encoder's state is untouched), every element of every tap span is quiet NaN, and the call
    // returns false; otherwise it returns true. No block is truncated.
    [[nodiscard]] bool process(span<const double> pin10, span<double> tp33, span<double> pin8, span<double> pin4) noexcept {
        const std::size_t n = pin10.size();
        if (tp33.size() != n || pin8.size() != n || pin4.size() != n) {
            const double nan = std::numeric_limits<double>::quiet_NaN();
            for (double& v : tp33) v = nan;
            for (double& v : pin8) v = nan;
            for (double& v : pin4) v = nan;
            return false;
        }
        for (std::size_t i = 0; i < n; ++i) {
            const EncoderTaps t = processSample(pin10[i]);
            tp33[i] = t.tp33;
            pin8[i] = t.pin8;
            pin4[i] = t.pin4;
        }
        return true;
    }

    // A band's control voltage (band 1-4); quiet NaN for a band that is off or after a failure.
    double controlVolts(int band) const noexcept {
        const std::size_t b = static_cast<std::size_t>(band - 1);
        if (band < 1 || band > 4 || !bandsOn_[b] || !status_.ok()) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        return compressors_[b].controlVolts();
    }

    const EncoderStatus& status() const noexcept {
        return status_;
    }

    // A band's compressor (band 1-4; throws std::out_of_range otherwise), for its stats and
    // detector. An off band's compressor is reset at prepare() and never prepared: its status is
    // notPrepared and its outputs quiet NaN. Not for the audio path.
    const Compressor& compressor(int band) const {
        if (band < 1 || band > 4) {
            throw std::out_of_range("a-type encoder: no compressor for band " + std::to_string(band) + " (bands 1-4)");
        }
        return compressors_[static_cast<std::size_t>(band - 1)];
    }

private:
    std::array<bool, 4> bandsOn_{};
    GeneratedFilter lowPass_{};
    std::array<GeneratedFilter, 4> bandFilters_{};
    std::array<Compressor, 4> compressors_{};
    SummingStepper line_{};
    SummingStepper addition_{};
    int lineIndex_ = 0;
    int pin8Index_ = 0;
    int tp61Index_ = 0;
    EncoderStatus status_{};
};

}  // namespace acfx::labs::a_type_encoder
