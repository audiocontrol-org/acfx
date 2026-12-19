// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// atype-wav-file.h: the atype CLI's WAV input and output, over dr_wav (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10, "Formats").
//
// Models:
//   - the supported formats: RIFF WAV, 16-, 24- and 32-bit integer PCM and 32-bit IEEE float,
//     any channel count here (the effect refuses more than two);
//   - the sample convention: an n-bit integer sample s stands for s / 2^(n−1) (computed in double,
//     then float); a float y is written as n-bit integer y·2^(n−1) rounded to nearest, ties away
//     from zero, and clamped to [−2^(n−1), 2^(n−1) − 1] (each clamped sample is counted); 32-bit
//     float is read and written as is;
//   - WavReader: opens and checks an input (CliError kExitUnreadableInput when it cannot be read as
//     RIFF WAV, kExitUnsupportedInput for any other format), reads float frames, and refuses a file
//     holding fewer frames than its header declares (truncated), a data chunk declared with the
//     streaming size 0xFFFFFFFF, declared empty with audio after it, or not a whole number of
//     frames (review M5), and a float sample that is NaN or
//     infinite (kExitUnsupportedInput, naming its frame and channel; review I4);
//   - WavWriter: writes an output in a given format into a stream it does not own (an OutputFile's),
//     through dr_wav with its own write and seek callbacks, so every failed write or seek is seen
//     (CliError kExitUnwritableOutput); close() finalises the header and checks that nothing
//     failed and, for a regular file, that the file holds exactly the expected bytes.
// Omits: WAVE_FORMAT_EXTENSIBLE output (the WAV spec recommends it above 16 bits; review M9): dr_wav
//   0.14.6's writer refuses that format (dr_wav.h, drwav_init_write__internal), so 24- and 32-bit
//   integer output is written with the plain PCM fmt chunk, which readers accept. Extensible input
//   is read. dr_wav itself (atype-wav-file.cpp holds its implementation, and nothing else includes it).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace acfx::atype_cli {

enum class SampleFormat { pcm16, pcm24, pcm32, float32 };

const char* sampleFormatName(SampleFormat f) noexcept;
std::optional<SampleFormat> sampleFormatFromName(const std::string& name) noexcept;
// "pcm16, pcm24, pcm32, float32", for messages.
std::string sampleFormatNames();
// Throws CliError (kExitUnsupportedOutput) when `frames` frames of `channels` channels in `format`
// would not fit a RIFF WAV (its RIFF size field, 4 bytes: at most 4 GiB − 1 in all; review I2).
// RF64 is not written.
void checkFitsRiffWav(std::uint64_t frames, int channels, SampleFormat format, const std::string& name);
// dr_wav's version ("0.14.6").
const char* drWavVersion() noexcept;

class WavReader {
public:
    explicit WavReader(const std::string& path);
    ~WavReader();
    WavReader(const WavReader&) = delete;
    WavReader& operator=(const WavReader&) = delete;

    int channels() const noexcept { return channels_; }
    std::uint32_t sampleRate() const noexcept { return sampleRate_; }
    std::uint64_t frames() const noexcept { return frames_; }
    SampleFormat format() const noexcept { return format_; }

    // Up to `maxFrames` frames, interleaved, into `out` (at least maxFrames·channels long). Returns
    // the frames read; 0 at the end. Throws CliError when the file ends before its declared length.
    std::size_t read(float* out, std::size_t maxFrames);

private:
    void checkDeclaredData(bool seen, std::uint64_t bytes) const;
    bool chunkFollows() const;

    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string path_;
    int channels_ = 0;
    std::uint32_t sampleRate_ = 0;
    std::uint64_t frames_ = 0, framesRead_ = 0;
    SampleFormat format_ = SampleFormat::pcm16;
    std::vector<std::uint8_t> raw_;
};

class WavWriter {
public:
    // `name` is the target's name in messages; `regularFile`: the path of the regular file the
    // stream writes, whose size close() checks, or empty for a device.
    WavWriter(std::FILE* stream, const std::string& name, const std::string& regularFile, SampleFormat format, int channels, std::uint32_t sampleRate);
    ~WavWriter();
    WavWriter(const WavWriter&) = delete;
    WavWriter& operator=(const WavWriter&) = delete;

    // `frames` interleaved float frames. Throws CliError on a write failure or a NaN sample.
    void write(const float* in, std::size_t frames);
    // Finalises the header (the stream stays open: its owner closes it). Throws CliError on failure.
    void close();
    std::int64_t clippedSamples() const noexcept { return clipped_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string path_;
    std::string regularFile_;
    SampleFormat format_;
    int channels_;
    std::int64_t clipped_ = 0;
    std::uint64_t framesWritten_ = 0;
    std::vector<std::uint8_t> raw_;
};

}  // namespace acfx::atype_cli
