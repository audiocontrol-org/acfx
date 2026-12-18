// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-encode-test.cpp: the `atype` CLI's audio path (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10):
//   - a round trip in each format (16-, 24-, 32-bit integer and 32-bit float), mono and stereo:
//     the output keeps the input's format, rate, channels and length, and holds the effect's
//     output in that format;
//   - --format sets the output format;
//   - the CLI's output equals the effect's output on the same input, run in 512-sample blocks,
//     bit for bit, for several configurations and both engine paths.

#include "atype-cli-test-support.h"

#include "effects/a-type-encoder/a-type-encoder-presets.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace atype_cli_test;
namespace effect = acfx::a_type_encoder_effect;

namespace {

// Samples of `got` equal those of `want` (both interleaved), exactly; reports the first difference.
void checkSameSamples(const std::vector<float>& got, const std::vector<float>& want) {
    REQUIRE(got.size() == want.size());
    std::size_t differing = 0, first = 0;
    for (std::size_t i = 0; i < got.size(); ++i) {
        if (std::memcmp(&got[i], &want[i], sizeof(float)) != 0) {
            if (differing == 0) first = i;
            ++differing;
        }
    }
    INFO("first differing sample " << first << ": got " << got[first] << ", want " << want[first]);
    CHECK(differing == 0);
}

// The effect's output on `input` (as the file holds it), quantized to `format` as the CLI writes it.
std::vector<float> expectedInFormat(const std::vector<float>& input, int channels, double rate, const effect::PlainValues& v,
                                    SampleFormat format) {
    const std::vector<float> y = effectOutput(input, channels, rate, v);
    WavFile w = makeWav(y, channels, static_cast<std::uint32_t>(rate), format);
    return decodeSamples(w);
}

}  // namespace

TEST_CASE("atype cli: a round trip in each format keeps the format and holds the effect's output") {
    const double rate = 48000.0;
    const int frames = 3 * 512 + 77;
    for (SampleFormat format : {SampleFormat::pcm16, SampleFormat::pcm24, SampleFormat::pcm32, SampleFormat::float32}) {
        for (int channels : {1, 2}) {
            CAPTURE(nameOf(format));
            CAPTURE(channels);
            const fs::path dir = workDirectory(std::string("round-trip-") + nameOf(format) + "-" + std::to_string(channels));
            const WavFile in = makeWav(testSignal(channels, frames, rate), channels, static_cast<std::uint32_t>(rate), format);
            writeBytes(dir / "in.wav", wavBytes(in));
            const RunResult r = runAtype(dir, {"encode", "in.wav", "out.wav"});
            INFO(r.err);
            REQUIRE(r.exitCode == 0);
            const WavFile out = parseWav(readBytes(dir / "out.wav"));
            CHECK(out.formatTag == in.formatTag);
            CHECK(out.bitsPerSample == in.bitsPerSample);
            CHECK(out.channels == in.channels);
            CHECK(out.sampleRate == in.sampleRate);
            CHECK(out.data.size() == in.data.size());
            const std::vector<float> input = decodeSamples(in);
            checkSameSamples(decodeSamples(out), expectedInFormat(input, channels, rate, effect::defaultValues(), format));
        }
    }
}

TEST_CASE("atype cli: --format sets the output format") {
    const double rate = 44100.0;
    const int frames = 2000;
    struct Case {
        SampleFormat in, out;
    };
    for (const Case& c : {Case{SampleFormat::pcm16, SampleFormat::float32}, Case{SampleFormat::float32, SampleFormat::pcm24},
                          Case{SampleFormat::pcm24, SampleFormat::pcm32}, Case{SampleFormat::pcm32, SampleFormat::pcm16}}) {
        CAPTURE(nameOf(c.in));
        CAPTURE(nameOf(c.out));
        const fs::path dir = workDirectory(std::string("format-") + nameOf(c.in) + "-to-" + nameOf(c.out));
        const WavFile in = makeWav(testSignal(2, frames, rate), 2, static_cast<std::uint32_t>(rate), c.in);
        writeBytes(dir / "in.wav", wavBytes(in));
        const RunResult r = runAtype(dir, {"encode", "in.wav", "out.wav", "--format", nameOf(c.out)});
        INFO(r.err);
        REQUIRE(r.exitCode == 0);
        const WavFile out = parseWav(readBytes(dir / "out.wav"));
        CHECK(out.formatTag == (isFloat(c.out) ? 3 : 1));
        CHECK(out.bitsPerSample == bitsOf(c.out));
        CHECK(out.channels == 2);
        CHECK(out.sampleRate == in.sampleRate);
        checkSameSamples(decodeSamples(out), expectedInFormat(decodeSamples(in), 2, rate, effect::defaultValues(), c.out));
    }
}

TEST_CASE("atype cli: the output equals the effect's output in 512-sample blocks") {
    const int frames = 7 * 512 + 301;  // a short last block
    struct Case {
        const char* name;
        std::vector<std::string> flags;
        effect::PlainValues values;
        int channels;
        double rate;
        acfx::ATypeEncoderEffect::EnginePath path;
    };
    using acfx::ATypeEncoderEffect;
    effect::PlainValues adjusted = effect::presetValues(effect::kPresets[0]);
    adjusted[acfx::kATypeInput] = 3.0f;
    adjusted[acfx::kATypeOutput] = -2.5f;
    adjusted[acfx::kATypeReference] = -20.0f;
    adjusted[acfx::kATypeAmount] = 50.0f;
    adjusted[acfx::kATypeStereoLink] = 1.0f;
    adjusted[acfx::kATypeBand3Gain] = -6.0f;
    adjusted[acfx::kATypeTiming] = 2.0f;
    const std::vector<std::string> adjustedFlags{"--preset", "original", "--input-gain", "3", "--output-gain", "-2.5",
                                                 "--reference", "-20", "--amount", "50", "--link", "--band-gain", "3=-6",
                                                 "--timing", "2"};
    const std::vector<Case> cases{
        {"defaults-stereo-48k", {}, effect::defaultValues(), 2, 48000.0, ATypeEncoderEffect::EnginePath::automatic},
        {"defaults-mono-96k", {}, effect::defaultValues(), 1, 96000.0, ATypeEncoderEffect::EnginePath::automatic},
        {"adjusted-stereo-44k", adjustedFlags, adjusted, 2, 44100.0, ATypeEncoderEffect::EnginePath::automatic},
        {"defaults-scalar-48k", {"--engine-path", "scalar"}, effect::defaultValues(), 2, 48000.0, ATypeEncoderEffect::EnginePath::scalar},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        const fs::path dir = workDirectory(std::string("equals-effect-") + c.name);
        const WavFile in = makeWav(testSignal(c.channels, frames, c.rate), c.channels, static_cast<std::uint32_t>(c.rate),
                                   SampleFormat::float32);
        writeBytes(dir / "in.wav", wavBytes(in));
        std::vector<std::string> args{"encode", "in.wav", "out.wav"};
        args.insert(args.end(), c.flags.begin(), c.flags.end());
        const RunResult r = runAtype(dir, args);
        INFO(r.err);
        REQUIRE(r.exitCode == 0);
        const std::vector<float> want = effectOutput(decodeSamples(in), c.channels, c.rate, c.values, c.path);
        checkSameSamples(decodeSamples(parseWav(readBytes(dir / "out.wav"))), want);
    }
}
