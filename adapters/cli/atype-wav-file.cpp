// SPDX-License-Identifier: GPL-3.0-or-later
// atype-wav-file.cpp: the atype CLI's WAV input and output over dr_wav, and the one translation
// unit holding dr_wav's implementation (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10). See atype-wav-file.h.

#define DR_WAV_IMPLEMENTATION
#include <dr_wav.h>

#include "atype-wav-file.h"

#include "atype-errors.h"

#include <cerrno>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace acfx::atype_cli {
namespace {

constexpr const char* kSupported = "supported: 16-, 24- and 32-bit integer PCM and 32-bit float";

int bitsOf(SampleFormat f) noexcept {
    return f == SampleFormat::pcm16 ? 16 : f == SampleFormat::pcm24 ? 24 : 32;
}

std::string inQuotes(const std::string& path) {
    return "'" + path + "'";
}

// dr_wav's chunk callback: records the data chunk's size as its header declares it (dr_wav itself
// shortens it to what the file holds, so a truncated file would otherwise read as a shorter one).
struct DeclaredData {
    bool seen = false;
    std::uint64_t bytes = 0;
};
drwav_uint64 recordDataChunk(void* user, drwav_read_proc, drwav_seek_proc, void*, const drwav_chunk_header* header, drwav_container container,
                             const drwav_fmt*) {
    if (container == drwav_container_riff && std::memcmp(header->id.fourcc, "data", 4) == 0) {
        auto* d = static_cast<DeclaredData*>(user);
        d->seen = true;
        d->bytes = header->sizeInBytes;
    }
    return 0;
}

}  // namespace

const char* sampleFormatName(SampleFormat f) noexcept {
    switch (f) {
        case SampleFormat::pcm16: return "pcm16";
        case SampleFormat::pcm24: return "pcm24";
        case SampleFormat::pcm32: return "pcm32";
        case SampleFormat::float32: return "float32";
    }
    return "?";
}

std::optional<SampleFormat> sampleFormatFromName(const std::string& name) noexcept {
    for (SampleFormat f : {SampleFormat::pcm16, SampleFormat::pcm24, SampleFormat::pcm32, SampleFormat::float32})
        if (name == sampleFormatName(f)) return f;
    return std::nullopt;
}

std::string sampleFormatNames() {
    return "pcm16, pcm24, pcm32, float32";
}

void checkFitsRiffWav(std::uint64_t frames, int channels, SampleFormat format, const std::string& name) {
    const std::uint64_t data = frames * static_cast<std::uint64_t>(channels) * static_cast<std::uint64_t>(bitsOf(format) / 8);
    // The RIFF size counts "WAVE", the 24-byte fmt chunk, the data chunk's 8-byte header, the data
    // and its pad byte.
    constexpr std::uint64_t kRiffMax = 0xFFFFFFFFull;
    if (4 + 24 + 8 + data + (data & 1) > kRiffMax) {
        throw CliError(kExitUnsupportedOutput, "the output " + inQuotes(name) + " would hold " + std::to_string(data) + " bytes of " +
                                                   sampleFormatName(format) + " audio; a RIFF WAV holds at most " +
                                                   std::to_string(kRiffMax - 36) + " (4 GiB), and RF64 output is not supported");
    }
}

const char* drWavVersion() noexcept {
    return DRWAV_VERSION_STRING;
}

// ---------------------------------------------------------------------------------------------
// WavReader

struct WavReader::Impl {
    drwav wav{};
    bool open = false;
    ~Impl() {
        if (open) drwav_uninit(&wav);
    }
};

WavReader::WavReader(const std::string& path) : impl_(std::make_unique<Impl>()), path_(path) {
    // Opened once first, so a file that is missing or not readable says why (review M6).
    if (std::FILE* probe = std::fopen(path.c_str(), "rb")) {
        std::fclose(probe);
    } else {
        throw CliError(kExitUnreadableInput, "cannot open the input " + inQuotes(path) + " (" + std::strerror(errno) + ")");
    }
    DeclaredData declared;
    if (!drwav_init_file_ex(&impl_->wav, path.c_str(), recordDataChunk, &declared, 0, nullptr))
        throw CliError(kExitUnreadableInput, "the input " + inQuotes(path) + " cannot be read as a RIFF WAV file");
    impl_->open = true;
    const drwav& w = impl_->wav;
    if (w.container != drwav_container_riff)
        throw CliError(kExitUnsupportedInput, "the input " + inQuotes(path) + " is not a RIFF WAV file (only RIFF WAV is supported)");
    const unsigned bits = w.bitsPerSample;
    if (w.translatedFormatTag == DR_WAVE_FORMAT_PCM) {
        if (bits != 16 && bits != 24 && bits != 32)
            throw CliError(kExitUnsupportedInput, "the input " + inQuotes(path) + " is " + std::to_string(bits) + "-bit integer PCM; " + kSupported);
        format_ = bits == 16 ? SampleFormat::pcm16 : bits == 24 ? SampleFormat::pcm24 : SampleFormat::pcm32;
    } else if (w.translatedFormatTag == DR_WAVE_FORMAT_IEEE_FLOAT) {
        if (bits != 32)
            throw CliError(kExitUnsupportedInput, "the input " + inQuotes(path) + " is " + std::to_string(bits) + "-bit float; " + kSupported);
        format_ = SampleFormat::float32;
    } else {
        throw CliError(kExitUnsupportedInput, "the input " + inQuotes(path) + " has WAV format tag " + std::to_string(w.translatedFormatTag) +
                                                  " (neither integer PCM nor IEEE float); " + kSupported);
    }
    if (w.channels < 1 || w.fmt.blockAlign != w.channels * bits / 8)
        throw CliError(kExitUnsupportedInput, "the input " + inQuotes(path) + " has a block alignment of " + std::to_string(w.fmt.blockAlign) +
                                                  " bytes for " + std::to_string(w.channels) + " channels of " + std::to_string(bits) +
                                                  " bits (packed samples are supported)");
    channels_ = static_cast<int>(w.channels);
    sampleRate_ = w.sampleRate;
    frames_ = w.totalPCMFrameCount;
    checkDeclaredData(declared.seen, declared.bytes);
    const std::uint64_t declaredFrames = declared.bytes / w.fmt.blockAlign;
    if (declared.seen && declaredFrames > frames_) {
        throw CliError(kExitUnreadableInput, "the input " + inQuotes(path) + " is truncated: its header declares " +
                                                 std::to_string(declaredFrames) + " frames, the file holds " + std::to_string(frames_));
    }
}

// The data chunk's declared size against the file (review M5): the streaming placeholder
// 0xFFFFFFFF, an empty chunk with audio after it, and a size that is not a whole number of frames
// are each refused, naming the cause (dr_wav would read each as a shorter or empty file).
void WavReader::checkDeclaredData(bool seen, std::uint64_t bytes) const {
    if (!seen) return;
    const drwav& w = impl_->wav;
    if (bytes == 0xFFFFFFFFull) {
        throw CliError(kExitUnreadableInput, "the input " + inQuotes(path_) +
                                                 " declares its data size as 0xFFFFFFFF, a streaming writer's placeholder: the recording "
                                                 "looks unfinished and its length is unknown");
    }
    std::error_code ec;
    const std::uint64_t fileSize = std::filesystem::file_size(path_, ec);
    const std::uint64_t after = !ec && fileSize > w.dataChunkDataPos ? fileSize - w.dataChunkDataPos : 0;
    if (bytes == 0 && after > 0 && !chunkFollows()) {
        throw CliError(kExitUnreadableInput, "the input " + inQuotes(path_) + " declares an empty data chunk, but " + std::to_string(after) +
                                                 " bytes follow it (an unfinished header?)");
    }
    if (bytes % w.fmt.blockAlign != 0) {
        throw CliError(kExitUnreadableInput, "the input " + inQuotes(path_) + " declares a data chunk of " + std::to_string(bytes) +
                                                 " bytes, not a whole number of " + std::to_string(w.fmt.blockAlign) + "-byte frames");
    }
}

// Whether the bytes after an empty data chunk are not audio (re-review minor 2): a lone pad byte
// (no chunk follows), or the 8-byte header of another chunk, whose ID is four printable ASCII
// characters (0x20 to 0x7E: "LIST", XMP's "_PMX") and whose declared size fits in the file. Audio
// that happens to start with four letters fails the size test.
bool WavReader::chunkFollows() const {
    const std::uint64_t start = impl_->wav.dataChunkDataPos;
    std::error_code ec;
    const std::uint64_t fileSize = std::filesystem::file_size(path_, ec);
    if (ec || fileSize <= start) return false;
    if (fileSize - start == 1) return true;
    if (fileSize - start < 8) return false;
    std::ifstream f(path_, std::ios::binary);
    unsigned char header[8] = {};
    if (!f.seekg(static_cast<std::streamoff>(start)) || !f.read(reinterpret_cast<char*>(header), 8)) return false;
    for (int i = 0; i < 4; ++i)
        if (header[i] < 0x20 || header[i] > 0x7E) return false;
    const std::uint64_t size = static_cast<std::uint64_t>(header[4]) | (static_cast<std::uint64_t>(header[5]) << 8) |
                               (static_cast<std::uint64_t>(header[6]) << 16) | (static_cast<std::uint64_t>(header[7]) << 24);
    return start + 8 + size <= fileSize;
}

WavReader::~WavReader() = default;

std::size_t WavReader::read(float* out, std::size_t maxFrames) {
    const std::size_t bytesPerSample = static_cast<std::size_t>(bitsOf(format_) / 8);
    const std::size_t samplesPerFrame = static_cast<std::size_t>(channels_);
    raw_.resize(maxFrames * samplesPerFrame * bytesPerSample);
    const std::size_t n = static_cast<std::size_t>(drwav_read_pcm_frames(&impl_->wav, maxFrames, raw_.data()));
    framesRead_ += n;
    if (n < maxFrames && framesRead_ < frames_) {
        throw CliError(kExitUnreadableInput, "the input " + inQuotes(path_) + " is truncated: its header declares " + std::to_string(frames_) +
                                                 " frames, the file holds " + std::to_string(framesRead_));
    }
    const std::uint8_t* p = raw_.data();
    const int bits = bitsOf(format_);
    const double scale = std::ldexp(1.0, bits - 1);
    for (std::size_t i = 0; i < n * samplesPerFrame; ++i, p += bytesPerSample) {
        if (format_ == SampleFormat::float32) {
            std::memcpy(&out[i], p, sizeof(float));
            if (!std::isfinite(out[i])) {
                const std::uint64_t frame = framesRead_ - n + i / samplesPerFrame;
                throw CliError(kExitUnsupportedInput, "the input " + inQuotes(path_) + " holds a sample that is not finite (" +
                                                          (std::isnan(out[i]) ? "NaN" : out[i] > 0 ? "+infinity" : "-infinity") +
                                                          ") at frame " + std::to_string(frame) + ", channel " +
                                                          std::to_string(i % samplesPerFrame) + " (both counted from 0)");
            }
            continue;
        }
        std::uint32_t u = 0;
        for (std::size_t b = 0; b < bytesPerSample; ++b) u |= static_cast<std::uint32_t>(p[b]) << (8 * b);
        const int shift = 32 - bits;
        const std::int32_t s = static_cast<std::int32_t>(u << shift) >> shift;  // sign-extended
        out[i] = static_cast<float>(static_cast<double>(s) / scale);
    }
    return n;
}

// ---------------------------------------------------------------------------------------------
// WavWriter

// The writer's stream and whether any write or seek on it failed.
struct WavWriter::Impl {
    drwav wav{};
    bool open = false;
    std::FILE* stream = nullptr;
    bool failed = false;
    ~Impl() {
        if (open) drwav_uninit(&wav);
    }
    static size_t onWrite(void* user, const void* data, size_t bytes) {
        auto* self = static_cast<Impl*>(user);
        const size_t written = std::fwrite(data, 1, bytes, self->stream);
        if (written != bytes) self->failed = true;
        return written;
    }
    static drwav_bool32 onSeek(void* user, int offset, drwav_seek_origin origin) {
        auto* self = static_cast<Impl*>(user);
        const int whence = origin == DRWAV_SEEK_SET ? SEEK_SET : origin == DRWAV_SEEK_CUR ? SEEK_CUR : SEEK_END;
        if (std::fseek(self->stream, offset, whence) != 0) {
            self->failed = true;
            return DRWAV_FALSE;
        }
        return DRWAV_TRUE;
    }
};

WavWriter::WavWriter(std::FILE* stream, const std::string& name, const std::string& regularFile, SampleFormat format, int channels, std::uint32_t sampleRate)
    : impl_(std::make_unique<Impl>()), path_(name), regularFile_(regularFile), format_(format), channels_(channels) {
    drwav_data_format f{};
    f.container = drwav_container_riff;
    f.format = format == SampleFormat::float32 ? DR_WAVE_FORMAT_IEEE_FLOAT : DR_WAVE_FORMAT_PCM;
    f.channels = static_cast<drwav_uint32>(channels);
    f.sampleRate = sampleRate;
    f.bitsPerSample = static_cast<drwav_uint32>(bitsOf(format));
    impl_->stream = stream;
    if (!drwav_init_write(&impl_->wav, &f, &Impl::onWrite, &Impl::onSeek, impl_.get(), nullptr) || impl_->failed)
        throw CliError(kExitUnwritableOutput, "writing the header of the output " + inQuotes(name) + " failed");
    impl_->open = true;
}

WavWriter::~WavWriter() = default;

void WavWriter::write(const float* in, std::size_t frames) {
    const std::size_t samples = frames * static_cast<std::size_t>(channels_);
    const std::size_t bytesPerSample = static_cast<std::size_t>(bitsOf(format_) / 8);
    raw_.resize(samples * bytesPerSample);
    std::uint8_t* p = raw_.data();
    const int bits = bitsOf(format_);
    const double scale = std::ldexp(1.0, bits - 1);
    for (std::size_t i = 0; i < samples; ++i, p += bytesPerSample) {
        if (std::isnan(in[i]))
            throw CliError(kExitInternal, "the effect produced a NaN (sample " + std::to_string(i) + " of a block); nothing more is written");
        if (format_ == SampleFormat::float32) {
            std::memcpy(p, &in[i], sizeof(float));
            continue;
        }
        double v = std::round(static_cast<double>(in[i]) * scale);  // ties away from zero
        if (v < -scale) {
            v = -scale;
            ++clipped_;
        } else if (v > scale - 1.0) {
            v = scale - 1.0;
            ++clipped_;
        }
        const auto u = static_cast<std::uint32_t>(static_cast<std::int32_t>(v));
        for (std::size_t b = 0; b < bytesPerSample; ++b) p[b] = static_cast<std::uint8_t>((u >> (8 * b)) & 0xff);
    }
    if (drwav_write_pcm_frames(&impl_->wav, frames, raw_.data()) != frames || impl_->failed)
        throw CliError(kExitUnwritableOutput, "writing the output " + inQuotes(path_) + " failed");
    framesWritten_ += frames;
}

void WavWriter::close() {
    if (!impl_->open) return;
    impl_->open = false;
    if (drwav_uninit(&impl_->wav) != DRWAV_SUCCESS || impl_->failed)
        throw CliError(kExitUnwritableOutput, "finishing the output " + inQuotes(path_) + " failed");
    if (std::fflush(impl_->stream) != 0 || std::ferror(impl_->stream) != 0)
        throw CliError(kExitUnwritableOutput, "writing the output " + inQuotes(path_) + " failed (" + std::strerror(errno) + ")");
    if (!regularFile_.empty()) {
        // RIFF header (44 bytes) and the data, padded to an even length; the file's size read by
        // std::filesystem (64-bit everywhere, unlike ftell's long; re-review minor 8).
        const std::uint64_t data = framesWritten_ * static_cast<std::uint64_t>(channels_) * static_cast<std::uint64_t>(bitsOf(format_) / 8);
        const std::uint64_t expected = 44 + data + (data & 1);
        std::error_code ec;
        const std::uintmax_t size = std::filesystem::file_size(regularFile_, ec);
        if (ec || size != expected)
            throw CliError(kExitUnwritableOutput, "the output " + inQuotes(path_) + " does not hold the " + std::to_string(expected) +
                                                      " bytes written to it");
    }
}

}  // namespace acfx::atype_cli
