// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-metadata-test.cpp: the `atype` CLI's metadata JSON (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.3, §5, §8, §10): every
// field present with its value:
//   - the input and output (path, format, channels, rate, frames; clipped samples on output);
//   - the configuration (the parameters, preset, band switches and their class) and the
//     reference status;
//   - the rate, the engine path (requested and used), the ceiling and the real-time warning, as
//     the effect itself reports them for the same input (this test target is compiled with the
//     measured flags, as `atype` is, so it has the same build identity);
//   - the failure flag and the counters (failures, resets, rescues, channel mismatches);
//   - the build's provenance stamps (identity, measured flags, git commit and state, compiler,
//     configuration, dr_wav's version); on a measurable host outside Debug the identity is a
//     measured build's and the measured flags are on (review I5).

#include "atype-cli-test-support.h"

#include "effects/a-type-encoder/a-type-encoder-presets.h"
#include "primitives/a-type-encoder/a-type-encoder-ceilings.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace atype_cli_test;
namespace effect = acfx::a_type_encoder_effect;
using nlohmann::json;

namespace {

struct Run {
    json meta;
    std::vector<float> input;
};

Run runWithMetadata(const std::string& name, int channels, double rate, SampleFormat format, const std::vector<std::string>& flags,
                    double amp = 0.25) {
    const fs::path dir = workDirectory(name);
    const WavFile in = makeWav(testSignal(channels, 4096, rate, amp), channels, static_cast<std::uint32_t>(rate), format);
    writeBytes(dir / "in.wav", wavBytes(in));
    std::vector<std::string> args{"encode", "in.wav", "out.wav", "--metadata", "meta.json"};
    args.insert(args.end(), flags.begin(), flags.end());
    const RunResult r = runAtype(dir, args);
    INFO(r.err);
    REQUIRE(r.exitCode == 0);
    return {json::parse(fileText(dir / "meta.json")), decodeSamples(in)};
}

const char* realtimeName(effect::RealtimeWarning w) {
    switch (w) {
        case effect::RealtimeWarning::within: return "within";
        case effect::RealtimeWarning::warning: return "warning";
        case effect::RealtimeWarning::unmeasured: return "unmeasured";
    }
    return "?";
}

// The real-time fields equal the effect's own status for the same input and configuration.
void checkRealtime(const json& meta, const acfx::ATypeEncoderEffect::Status& s, int channels, bool linked) {
    const json& rt = meta.at("realtime");
    CHECK(rt.at("status").get<std::string>() == realtimeName(s.realtime));
    CHECK(rt.at("fullScaleDbv").get<double>() == s.fullScaleDbv);
    CHECK(rt.at("marginDb").get<double>() == effect::kRealtimeWarningMarginDb);
    CHECK(rt.at("channels").get<int>() == channels);
    CHECK(rt.at("linked").get<bool>() == linked);
    if (std::isnan(s.ceilingDbv)) {
        CHECK(rt.at("ceiling").get<std::string>() == "unmeasured");
        CHECK(rt.at("ceilingDbv").is_null());
    } else if (std::isinf(s.ceilingDbv)) {
        CHECK(rt.at("ceiling").get<std::string>() == "at-or-below-floor");
        CHECK(rt.at("ceilingDbv").is_null());
    } else {
        CHECK(rt.at("ceiling").get<std::string>() == "pinned");
        CHECK(rt.at("ceilingDbv").get<double>() == s.ceilingDbv);
    }
    CHECK(meta.at("enginePath").at("used").get<std::string>() == (s.vectorPath ? "avx2" : "scalar"));
}

}  // namespace

TEST_CASE("atype cli: the metadata holds every field with its value") {
    const double rate = 48000.0;
    const Run run = runWithMetadata("metadata-defaults", 2, rate, SampleFormat::pcm24, {});
    const json& m = run.meta;
    CHECK(m.at("tool").get<std::string>() == "atype");
    CHECK(m.at("command").get<std::string>() == "encode");
    CHECK(m.at("blockSize").get<int>() == 512);

    CHECK(m.at("input").at("path").get<std::string>() == "in.wav");
    CHECK(m.at("input").at("format").get<std::string>() == "pcm24");
    CHECK(m.at("input").at("channels").get<int>() == 2);
    CHECK(m.at("input").at("sampleRateHz").get<double>() == rate);
    CHECK(m.at("input").at("frames").get<std::int64_t>() == 4096);
    CHECK(m.at("output").at("path").get<std::string>() == "out.wav");
    CHECK(m.at("output").at("format").get<std::string>() == "pcm24");
    CHECK(m.at("output").at("clippedSamples").get<std::int64_t>() == 0);
    CHECK(m.at("sampleRateHz").get<double>() == rate);

    CHECK(m.at("configuration").at("bandClass").get<std::string>() == "estimated");
    CHECK(m.at("reference").get<bool>() == false);
    CHECK(m.at("enginePath").at("requested").get<std::string>() == "automatic");

    acfx::ATypeEncoderEffect::Status s;
    (void)effectOutput(run.input, 2, rate, effect::defaultValues(), acfx::ATypeEncoderEffect::EnginePath::automatic, &s);
    checkRealtime(m, s, 2, false);
    // FS = 20·log10(0.300) − R + G dBV at pin 10 (design §5): +7.54 at the defaults.
    CHECK(std::fabs(m.at("realtime").at("fullScaleDbv").get<double>() - (20.0 * std::log10(0.3) + 18.0)) < 1e-12);

    const json& f = m.at("failures");
    CHECK(f.at("failed").get<bool>() == false);
    CHECK(f.at("first").is_null());
    CHECK(f.at("count").get<std::int64_t>() == s.failures);
    CHECK(f.at("resets").get<std::int64_t>() == s.resets);
    CHECK(f.at("rescues").get<std::int64_t>() == s.rescues);
    CHECK(f.at("channelMismatches").get<std::int64_t>() == 0);

    const json& b = m.at("build");
    const char* identity = acfx::a_type_encoder::thisBuild();
    MESSAGE("build identity of the CLI tests (the same flags as atype): " << std::string(identity ? identity : "none"));
    if (identity == nullptr) {
        CHECK(b.at("identity").is_null());
    } else {
        CHECK(b.at("identity").get<std::string>() == identity);
    }
#ifdef ACFX_A_TYPE_ENCODER_MEASURED_FLAGS
    CHECK(b.at("measuredFlags").get<bool>() == true);
#else
    CHECK(b.at("measuredFlags").get<bool>() == false);
#endif
#if ACFX_ATYPE_EXPECT_IDENTITY
    // Review I5: on a measurable host, outside Debug, atype has a measured build's identity.
    REQUIRE(b.at("identity").is_string());
    const std::string id = b.at("identity").get<std::string>();
    CHECK((id == "x86_64" || id == "x86_64_v3"));
    CHECK(b.at("measuredFlags").get<bool>() == true);
#endif
    const std::string commit = b.at("gitCommit").get<std::string>();
    CHECK(commit.size() == 40);
    CHECK(commit.find_first_not_of("0123456789abcdef") == std::string::npos);
    CHECK(b.at("gitDirty").is_boolean());
    CHECK(!b.at("compiler").get<std::string>().empty());
    CHECK(!b.at("buildType").get<std::string>().empty());
    CHECK(b.at("drWav").get<std::string>() == "0.14.6");
}

TEST_CASE("atype cli: the metadata's reference status follows the configuration (design §4.3)") {
    struct Case {
        const char* name;
        int channels;
        std::vector<std::string> flags;
        bool reference;
        const char* bandClass;
    };
    const std::vector<Case> cases{
        {"original-mono", 1, {"--preset", "original"}, true, "hardware-reference"},
        {"original-stereo", 2, {"--preset", "original"}, true, "hardware-reference"},
        {"original-mono-link", 1, {"--preset", "original", "--link"}, true, "hardware-reference"},
        {"original-stereo-link", 2, {"--preset", "original", "--link"}, false, "hardware-reference"},
        {"original-amount", 2, {"--preset", "original", "--amount", "50"}, false, "hardware-reference"},
        {"original-reference", 2, {"--preset", "original", "--reference", "-20"}, false, "hardware-reference"},
        {"studio-trick", 2, {"--preset", "studio-trick"}, false, "estimated"},
        {"all-bands", 2, {"--bands", "1,2,3,4"}, true, "hardware-reference"},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        const Run run = runWithMetadata(std::string("metadata-reference-") + c.name, c.channels, 44100.0, SampleFormat::float32, c.flags);
        CHECK(run.meta.at("reference").get<bool>() == c.reference);
        CHECK(run.meta.at("configuration").at("bandClass").get<std::string>() == c.bandClass);
    }
}

TEST_CASE("atype cli: the metadata's real-time fields follow the rate, path, channels and link") {
    struct Case {
        const char* name;
        int channels;
        double rate;
        std::vector<std::string> flags;
        effect::PlainValues values;
        acfx::ATypeEncoderEffect::EnginePath path;
    };
    using acfx::ATypeEncoderEffect;
    effect::PlainValues linked = effect::defaultValues();
    linked[acfx::kATypeStereoLink] = 1.0f;
    effect::PlainValues hot = effect::defaultValues();
    hot[acfx::kATypeInput] = 24.0f;
    hot[acfx::kATypeReference] = -30.0f;
    const std::vector<Case> cases{
        {"mono-44k", 1, 44100.0, {}, effect::defaultValues(), ATypeEncoderEffect::EnginePath::automatic},
        {"stereo-96k", 2, 96000.0, {}, effect::defaultValues(), ATypeEncoderEffect::EnginePath::automatic},
        {"stereo-linked-48k", 2, 48000.0, {"--link"}, linked, ATypeEncoderEffect::EnginePath::automatic},
        {"scalar-48k", 2, 48000.0, {"--engine-path", "scalar"}, effect::defaultValues(), ATypeEncoderEffect::EnginePath::scalar},
        {"hot-mono-48k", 1, 48000.0, {"--input-gain", "24", "--reference", "-30"}, hot, ATypeEncoderEffect::EnginePath::automatic},
        {"mono-192k", 1, 192000.0, {}, effect::defaultValues(), ATypeEncoderEffect::EnginePath::automatic},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        const Run run = runWithMetadata(std::string("metadata-realtime-") + c.name, c.channels, c.rate, SampleFormat::float32, c.flags);
        CHECK(run.meta.at("sampleRateHz").get<double>() == c.rate);
        ATypeEncoderEffect::Status s;
        (void)effectOutput(run.input, c.channels, c.rate, c.values, c.path, &s);
        checkRealtime(run.meta, s, c.channels, c.values[acfx::kATypeStereoLink] >= 0.5f);
        CHECK(run.meta.at("enginePath").at("requested").get<std::string>() ==
              (c.path == ATypeEncoderEffect::EnginePath::scalar ? "scalar" : "automatic"));
    }
}

TEST_CASE("atype cli: the metadata counts the samples clipped by an integer output format") {
    const double rate = 48000.0;
    const Run run = runWithMetadata("metadata-clipped", 1, rate, SampleFormat::float32, {"--format", "pcm16", "--output-gain", "12"});
    effect::PlainValues v = effect::defaultValues();
    v[acfx::kATypeOutput] = 12.0f;
    const std::vector<float> y = effectOutput(run.input, 1, rate, v);
    std::int64_t clipped = 0;
    for (float s : y) {
        const double q = std::round(static_cast<double>(s) * 32768.0);
        if (q < -32768.0 || q > 32767.0) ++clipped;
    }
    REQUIRE(clipped > 0);
    CHECK(run.meta.at("output").at("clippedSamples").get<std::int64_t>() == clipped);
    CHECK(run.meta.at("output").at("format").get<std::string>() == "pcm16");
    CHECK(run.meta.at("input").at("format").get<std::string>() == "float32");
}

TEST_CASE("atype cli: the metadata stays valid JSON for a path that is not valid UTF-8 (review M1)") {
    const fs::path dir = workDirectory("metadata-invalid-utf8");
    // 0xFF never appears in UTF-8; 0xC3 alone is a truncated sequence; "é" (C3 A9) is valid.
    const std::string name = std::string("bad\xff-") + "\xc3" + "-\xc3\xa9.wav";
    writeBytes(dir / name, wavBytes(makeWav(testSignal(1, 600, 48000.0), 1, 48000, SampleFormat::pcm16)));
    const RunResult r = runAtype(dir, {"encode", name, "out.wav", "--metadata", "meta.json"});
    INFO(r.err);
    REQUIRE(r.exitCode == 0);
    const json m = json::parse(fileText(dir / "meta.json"));  // throws on invalid UTF-8
    CHECK(m.at("input").at("path").get<std::string>() == "bad\xef\xbf\xbd-\xef\xbf\xbd-\xc3\xa9.wav");
}
