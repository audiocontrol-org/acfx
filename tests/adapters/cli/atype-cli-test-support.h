// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// atype-cli-test-support.h: test support for the `atype` CLI's tests (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10).
//
// Models, independently of the CLI's own code (no dr_wav here):
//   - a WAV writer and reader over raw RIFF bytes (PCM format tag 1, IEEE float tag 3), so a
//     test both feeds the CLI files it did not write and checks the bytes the CLI wrote;
//   - the sample convention the CLI documents: an n-bit integer sample s stands for s / 2^(n−1);
//     a float y written as n-bit integer is y·2^(n−1) rounded to nearest (ties away from zero) and
//     clamped to [−2^(n−1), 2^(n−1) − 1]; 32-bit float is written as is;
//   - the effect's reference output: ATypeEncoderEffect run in-process on the same samples in
//     blocks of 512, as the CLI is specified to run it (this target is compiled with the same
//     measured flags as `atype`, so the two are bit for bit the same code), and its status after;
//     (optionally with engine options, the forced-failure cap, and another block size);
//   - running `atype` (ACFX_ATYPE_EXECUTABLE), or the test-only forced-failure build
//     (ACFX_ATYPE_FORCED_FAILURE_EXECUTABLE), in a fresh work directory, with its exit code, stdout
//     and stderr.
// Omits: anything the CLI itself does (tested through the executable).

#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace atype_cli_test {

namespace fs = std::filesystem;

enum class SampleFormat { pcm16, pcm24, pcm32, float32 };

inline int bitsOf(SampleFormat f) {
    switch (f) {
        case SampleFormat::pcm16: return 16;
        case SampleFormat::pcm24: return 24;
        case SampleFormat::pcm32: return 32;
        case SampleFormat::float32: return 32;
    }
    return 0;
}
inline bool isFloat(SampleFormat f) { return f == SampleFormat::float32; }
inline const char* nameOf(SampleFormat f) {
    switch (f) {
        case SampleFormat::pcm16: return "pcm16";
        case SampleFormat::pcm24: return "pcm24";
        case SampleFormat::pcm32: return "pcm32";
        case SampleFormat::float32: return "float32";
    }
    return "?";
}

// A WAV file's contents, samples interleaved as the file stores them (raw integers or float bits).
struct WavFile {
    std::uint16_t formatTag = 1;
    std::uint16_t channels = 1;
    std::uint32_t sampleRate = 48000;
    std::uint16_t bitsPerSample = 16;
    std::vector<std::uint8_t> data;  // the data chunk's bytes
};

inline void put16(std::vector<std::uint8_t>& b, std::uint32_t v) {
    b.push_back(static_cast<std::uint8_t>(v & 0xff));
    b.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
}
inline void put32(std::vector<std::uint8_t>& b, std::uint32_t v) {
    put16(b, v & 0xffff);
    put16(b, v >> 16);
}
inline std::uint32_t get16(const std::uint8_t* p) { return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8); }
inline std::uint32_t get32(const std::uint8_t* p) { return get16(p) | (get16(p + 2) << 16); }

inline std::vector<std::uint8_t> wavBytes(const WavFile& w) {
    std::vector<std::uint8_t> b;
    const std::uint32_t blockAlign = static_cast<std::uint32_t>(w.channels) * w.bitsPerSample / 8;
    b.insert(b.end(), {'R', 'I', 'F', 'F'});
    put32(b, static_cast<std::uint32_t>(4 + 8 + 16 + 8 + w.data.size() + (w.data.size() & 1)));
    b.insert(b.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    put32(b, 16);
    put16(b, w.formatTag);
    put16(b, w.channels);
    put32(b, w.sampleRate);
    put32(b, w.sampleRate * blockAlign);
    put16(b, blockAlign);
    put16(b, w.bitsPerSample);
    b.insert(b.end(), {'d', 'a', 't', 'a'});
    put32(b, static_cast<std::uint32_t>(w.data.size()));
    b.insert(b.end(), w.data.begin(), w.data.end());
    if (w.data.size() & 1) b.push_back(0);
    return b;
}

inline void writeBytes(const fs::path& p, const std::vector<std::uint8_t>& b) {
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    if (!f) throw std::runtime_error("cannot write " + p.string());
}

inline std::vector<std::uint8_t> readBytes(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("cannot read " + p.string());
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Parses a plain RIFF WAV (fmt and data chunks; other chunks skipped).
inline WavFile parseWav(const std::vector<std::uint8_t>& b) {
    if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0)
        throw std::runtime_error("not a RIFF WAVE file");
    WavFile w;
    bool haveFmt = false, haveData = false;
    std::size_t at = 12;
    while (at + 8 <= b.size()) {
        const std::uint32_t size = get32(b.data() + at + 4);
        const std::uint8_t* body = b.data() + at + 8;
        if (at + 8 + size > b.size()) throw std::runtime_error("chunk runs past the end of the file");
        if (std::memcmp(b.data() + at, "fmt ", 4) == 0) {
            w.formatTag = static_cast<std::uint16_t>(get16(body));
            w.channels = static_cast<std::uint16_t>(get16(body + 2));
            w.sampleRate = get32(body + 4);
            w.bitsPerSample = static_cast<std::uint16_t>(get16(body + 14));
            haveFmt = true;
        } else if (std::memcmp(b.data() + at, "data", 4) == 0) {
            w.data.assign(body, body + size);
            haveData = true;
        }
        at += 8 + size + (size & 1);
    }
    if (!haveFmt || !haveData) throw std::runtime_error("missing fmt or data chunk");
    return w;
}

// Float samples (interleaved) to a file's data bytes in format f, by the CLI's convention.
inline std::int64_t quantize(float y, int bits) {
    const double scale = std::ldexp(1.0, bits - 1);
    const double v = std::round(static_cast<double>(y) * scale);  // ties away from zero
    const double lo = -scale, hi = scale - 1.0;
    return static_cast<std::int64_t>(v < lo ? lo : v > hi ? hi : v);
}

inline std::vector<std::uint8_t> encodeSamples(const std::vector<float>& x, SampleFormat f) {
    std::vector<std::uint8_t> b;
    for (float y : x) {
        if (isFloat(f)) {
            std::uint32_t u = 0;
            std::memcpy(&u, &y, 4);
            put32(b, u);
            continue;
        }
        const int bits = bitsOf(f);
        const auto q = static_cast<std::uint32_t>(static_cast<std::int32_t>(quantize(y, bits)));
        for (int byte = 0; byte < bits / 8; ++byte) b.push_back(static_cast<std::uint8_t>((q >> (8 * byte)) & 0xff));
    }
    return b;
}

// A file's data bytes to float samples, by the CLI's convention.
inline std::vector<float> decodeSamples(const WavFile& w) {
    std::vector<float> x;
    const int bytes = w.bitsPerSample / 8;
    for (std::size_t at = 0; at + static_cast<std::size_t>(bytes) <= w.data.size(); at += static_cast<std::size_t>(bytes)) {
        const std::uint8_t* p = w.data.data() + at;
        if (w.formatTag == 3) {
            const std::uint32_t u = get32(p);
            float y = 0.0f;
            std::memcpy(&y, &u, 4);
            x.push_back(y);
            continue;
        }
        std::uint32_t u = 0;
        for (int byte = 0; byte < bytes; ++byte) u |= static_cast<std::uint32_t>(p[byte]) << (8 * byte);
        const int shift = 32 - w.bitsPerSample;
        const std::int32_t s = static_cast<std::int32_t>(u << shift) >> shift;  // sign-extend
        x.push_back(static_cast<float>(static_cast<double>(s) / std::ldexp(1.0, w.bitsPerSample - 1)));
    }
    return x;
}

// A WAV in format f from interleaved float samples (quantized by the CLI's convention).
inline WavFile makeWav(const std::vector<float>& interleaved, int channels, std::uint32_t rate, SampleFormat f) {
    WavFile w;
    w.formatTag = isFloat(f) ? 3 : 1;
    w.channels = static_cast<std::uint16_t>(channels);
    w.sampleRate = rate;
    w.bitsPerSample = static_cast<std::uint16_t>(bitsOf(f));
    w.data = encodeSamples(interleaved, f);
    return w;
}

// Test material: a 1 kHz sine at peak `amp` on channel 0, and on channel 1 a 3.1 kHz sine with a
// little deterministic noise (so the channels differ), `frames` long, interleaved.
inline std::vector<float> testSignal(int channels, int frames, double rate, double amp = 0.25) {
    std::vector<float> x(static_cast<std::size_t>(channels) * static_cast<std::size_t>(frames));
    std::uint32_t seed = 12345u;
    const double twoPi = 6.283185307179586;
    for (int i = 0; i < frames; ++i) {
        for (int ch = 0; ch < channels; ++ch) {
            seed = seed * 1664525u + 1013904223u;
            const double noise = (static_cast<double>(seed >> 8) / 16777216.0 - 0.5) * 0.02;
            const double v = ch == 0 ? amp * std::sin(twoPi * 1000.0 * i / rate)
                                     : 0.5 * amp * std::sin(twoPi * 3100.0 * i / rate) + noise;
            x[static_cast<std::size_t>(i) * static_cast<std::size_t>(channels) + static_cast<std::size_t>(ch)] = static_cast<float>(v);
        }
    }
    return x;
}

// The effect's output on interleaved input, in blocks of 512, as the CLI is specified to run it.
inline std::vector<float> effectOutput(const std::vector<float>& interleaved, int channels, double rate,
                                       const acfx::a_type_encoder_effect::PlainValues& values,
                                       acfx::ATypeEncoderEffect::EnginePath path = acfx::ATypeEncoderEffect::EnginePath::automatic,
                                       acfx::ATypeEncoderEffect::Status* statusOut = nullptr,
                                       const acfx::a_type_encoder::RealtimeNewtonOptions* engineOptions = nullptr, int blockSize = 512) {
    const int kBlock = blockSize;
    auto effect = std::make_unique<acfx::ATypeEncoderEffect>();
    effect->setEnginePath(path);
    if (engineOptions != nullptr) effect->setEngineOptions(*engineOptions);
    effect->setPlainValues(values);
    effect->prepare({rate, kBlock, channels});
    const int frames = static_cast<int>(interleaved.size()) / channels;
    std::vector<float> out(interleaved.size());
    std::vector<float> planar[2] = {std::vector<float>(static_cast<std::size_t>(kBlock)), std::vector<float>(static_cast<std::size_t>(kBlock))};
    float* ptrs[2] = {planar[0].data(), planar[1].data()};
    for (int start = 0; start < frames; start += kBlock) {
        const int n = frames - start < kBlock ? frames - start : kBlock;
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < channels; ++ch)
                planar[ch][static_cast<std::size_t>(i)] = interleaved[static_cast<std::size_t>((start + i) * channels + ch)];
        acfx::AudioBlock block(ptrs, channels, n);
        effect->process(block);
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < channels; ++ch)
                out[static_cast<std::size_t>((start + i) * channels + ch)] = planar[ch][static_cast<std::size_t>(i)];
    }
    if (statusOut != nullptr) *statusOut = effect->status();
    return out;
}

struct RunResult {
    int exitCode = -1;
    std::string out, err;
};

// A fresh, empty work directory for one test case.
inline fs::path workDirectory(const std::string& name) {
    const fs::path dir = fs::path(ACFX_ATYPE_TEST_WORK_DIR) / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

inline std::string shellQuote(const std::string& s) {
    std::string q = "'";
    for (char c : s) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return q + "'";
}

inline std::string fileText(const fs::path& p) {
    std::ifstream f(p);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

// Runs `atype` with the given arguments in `dir`; stdout and stderr captured.
inline RunResult runAtype(const fs::path& dir, const std::vector<std::string>& args, const char* executable = ACFX_ATYPE_EXECUTABLE) {
    std::string cmd = "cd " + shellQuote(dir.string()) + " && " + shellQuote(executable);
    for (const std::string& a : args) cmd += " " + shellQuote(a);
    const fs::path out = dir / "atype.stdout", err = dir / "atype.stderr";
    cmd += " >" + shellQuote(out.string()) + " 2>" + shellQuote(err.string());
    const int status = std::system(cmd.c_str());
    RunResult r;
#ifndef _WIN32
    r.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
    r.exitCode = status;
#endif
    r.out = fileText(out);
    r.err = fileText(err);
    return r;
}

}  // namespace atype_cli_test
