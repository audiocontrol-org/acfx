// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-parameters-test.cpp: the `atype` CLI's flags against the effect's parameter table
// (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.1, §9, §10):
//   - --preset sets every parameter to the preset's values (presetValues), and the metadata
//     reports them row for row by the table's names;
//   - --bands sets the four band switches (the listed bands on, the rest off; "none" for all off),
//     after the preset;
//   - each continuous flag sets its own row, accepted at the table's minimum and maximum and
//     refused just beyond either, the refusal naming the table's range;
//   - without flags every parameter is at the table's default;
//   - in every case the effect's own latched configuration (reported from the effect) is the one
//     the table's values give (review M7).

#include "atype-cli-test-support.h"

#include "effects/a-type-encoder/a-type-encoder-presets.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <sstream>
#include <string>
#include <vector>

using namespace atype_cli_test;
namespace effect = acfx::a_type_encoder_effect;
using nlohmann::json;

namespace {

fs::path stereoInput(const std::string& name) {
    const fs::path dir = workDirectory(name);
    writeBytes(dir / "in.wav", wavBytes(makeWav(testSignal(2, 1024, 48000.0), 2, 48000, SampleFormat::float32)));
    return dir;
}

// Runs `atype encode in.wav out.wav <flags> --metadata meta.json` and returns the metadata.
json metadataFor(const fs::path& dir, const std::vector<std::string>& flags) {
    std::vector<std::string> args{"encode", "in.wav", "out.wav"};
    args.insert(args.end(), flags.begin(), flags.end());
    args.insert(args.end(), {"--metadata", "meta.json"});
    const RunResult r = runAtype(dir, args);
    INFO(r.err);
    REQUIRE(r.exitCode == 0);
    return json::parse(fileText(dir / "meta.json"));
}

// The effect's latched configuration, as the metadata reports it from the effect, equals the one
// the effect builds from `want` (review M7: the values reached the effect, not only the copy).
void checkLatched(const json& meta, const effect::PlainValues& want) {
    const effect::Configuration c = effect::configurationFrom(want);
    const json& l = meta.at("configuration").at("latched");
    for (std::size_t b = 0; b < 4; ++b) {
        CHECK(l.at("bandsOn")[b].get<bool>() == c.bandsOn[b]);
        CHECK(l.at("bandGains")[b].get<double>() == c.bandGains[b]);
    }
    CHECK(l.at("inputGain").get<double>() == c.inputGain);
    CHECK(l.at("inputDb").get<double>() == c.inputDb);
    CHECK(l.at("outputGain").get<double>() == c.outputGain);
    CHECK(l.at("referenceDbfs").get<double>() == c.referenceDbfs);
    CHECK(l.at("amount").get<double>() == c.amount);
    CHECK(l.at("timing").get<double>() == c.timing);
    CHECK(l.at("linked").get<bool>() == c.linked);
    CHECK(l.at("bypass").get<bool>() == c.bypass);
    CHECK(l.at("referencePositions").get<bool>() == c.referencePositions);
}

// The metadata's parameter rows equal `want`, row for row, by the table's names and order, and the
// effect latched the configuration they give.
void checkParameters(const json& meta, const effect::PlainValues& want) {
    checkLatched(meta, want);
    const json& rows = meta.at("configuration").at("parameters");
    REQUIRE(rows.size() == acfx::kATypeEncoderParams.size());
    for (std::size_t p = 0; p < acfx::kATypeEncoderParams.size(); ++p) {
        CAPTURE(acfx::kATypeEncoderParams[p].name);
        CHECK(rows[p].at("id").get<int>() == static_cast<int>(p));
        CHECK(rows[p].at("name").get<std::string>() == std::string(acfx::kATypeEncoderParams[p].name));
        // The value is written as the shortest text that reads back as the same float (review M10).
        CHECK(static_cast<float>(rows[p].at("value").get<double>()) == want[p]);
        if (acfx::kATypeEncoderParams[p].kind == acfx::ParamKind::discrete) {
            CHECK(rows[p].at("label").get<std::string>() ==
                  std::string(acfx::kATypeEncoderParams[p].choices[static_cast<std::size_t>(want[p])]));
        }
    }
}

std::string plain(float v) {
    std::ostringstream s;
    s << v;
    return s.str();
}

}  // namespace

TEST_CASE("atype cli: without flags every parameter is at the table's default") {
    const fs::path dir = stereoInput("parameters-defaults");
    const json meta = metadataFor(dir, {});
    checkParameters(meta, effect::defaultValues());
    CHECK(meta.at("configuration").at("preset").is_null());
}

TEST_CASE("atype cli: --preset sets every parameter to the preset's values") {
    for (const effect::Preset& preset : effect::kPresets) {
        CAPTURE(preset.id);
        const fs::path dir = stereoInput(std::string("parameters-preset-") + std::string(preset.id));
        const json meta = metadataFor(dir, {"--preset", std::string(preset.id)});
        checkParameters(meta, effect::presetValues(preset));
        CHECK(meta.at("configuration").at("preset").get<std::string>() == std::string(preset.id));
        CHECK(meta.at("configuration").at("presetLabel").get<std::string>() == std::string(preset.label));
        const json& bands = meta.at("configuration").at("bandsOn");
        for (std::size_t b = 0; b < 4; ++b) CHECK(bands[b].get<bool>() == preset.bandsOn[b]);
    }
}

TEST_CASE("atype cli: --bands sets the four band switches, after the preset") {
    struct Case {
        std::vector<std::string> flags;
        int preset;  // the preset the flags name (kPresets index), or -1 for none
        std::array<bool, 4> on;
    };
    const std::vector<Case> cases{
        {{"--bands", "3,4"}, -1, {false, false, true, true}},
        {{"--bands", "1,3"}, -1, {true, false, true, false}},
        {{"--bands", "2"}, -1, {false, true, false, false}},
        {{"--bands", "1,2,3,4"}, -1, {true, true, true, true}},
        {{"--bands", "none"}, -1, {false, false, false, false}},
        {{"--bands", "4,1"}, -1, {true, false, false, true}},
        {{"--preset", "original", "--bands", "2,3"}, 0, {false, true, true, false}},
        {{"--bands", "2,3", "--preset", "air"}, 3, {false, true, true, false}},
    };
    int n = 0;
    for (const Case& c : cases) {
        CAPTURE(n);
        const fs::path dir = stereoInput("parameters-bands-" + std::to_string(n++));
        const json meta = metadataFor(dir, c.flags);
        effect::PlainValues want =
            c.preset < 0 ? effect::defaultValues() : effect::presetValues(effect::kPresets[static_cast<std::size_t>(c.preset)]);
        for (std::size_t b = 0; b < 4; ++b) want[acfx::kATypeBand1 + b] = c.on[b] ? 1.0f : 0.0f;
        checkParameters(meta, want);
        for (std::size_t b = 0; b < 4; ++b) CHECK(meta.at("configuration").at("bandsOn")[b].get<bool>() == c.on[b]);
    }
}

TEST_CASE("atype cli: each continuous flag sets its row within the table's range, and refuses beyond it") {
    struct Flag {
        std::string flag;
        std::string prefix;  // for --band-gain, "n="
        std::size_t param;
    };
    const std::vector<Flag> flags{
        {"--input-gain", "", acfx::kATypeInput},       {"--output-gain", "", acfx::kATypeOutput},
        {"--reference", "", acfx::kATypeReference},     {"--amount", "", acfx::kATypeAmount},
        {"--band-gain", "1=", acfx::kATypeBand1Gain}, {"--band-gain", "2=", acfx::kATypeBand2Gain},
        {"--band-gain", "3=", acfx::kATypeBand3Gain}, {"--band-gain", "4=", acfx::kATypeBand4Gain},
        {"--timing", "", acfx::kATypeTiming},
    };
    for (const Flag& f : flags) {
        const acfx::ParameterDescriptor& d = acfx::kATypeEncoderParams[f.param];
        CAPTURE(f.flag);
        CAPTURE(f.prefix);
        const fs::path dir = stereoInput("parameters-range-" + std::to_string(f.param));
        for (float v : {d.min, d.max, 0.5f * (d.min + d.max)}) {
            CAPTURE(v);
            const json meta = metadataFor(dir, {f.flag, f.prefix + plain(v)});
            effect::PlainValues want = effect::defaultValues();
            want[f.param] = v;
            checkParameters(meta, want);
        }
        const float span = d.max - d.min;
        for (float v : {d.min - 0.01f * span, d.max + 0.01f * span}) {
            CAPTURE(v);
            const RunResult r = runAtype(dir, {"encode", "in.wav", "out.wav", f.flag, f.prefix + plain(v)});
            CHECK(r.exitCode == 2);
            CHECK(r.err.find(f.flag) != std::string::npos);
            CHECK(r.err.find(plain(d.min) + " to " + plain(d.max)) != std::string::npos);
            CHECK(r.err.find(std::string(d.name)) != std::string::npos);
        }
    }
}

TEST_CASE("atype cli: --link sets the Stereo link row") {
    const fs::path dir = stereoInput("parameters-link");
    const json meta = metadataFor(dir, {"--link"});
    effect::PlainValues want = effect::defaultValues();
    want[acfx::kATypeStereoLink] = 1.0f;
    checkParameters(meta, want);
}

TEST_CASE("atype cli: a number below the smallest double is taken as 0 (review M4)") {
    const fs::path dir = stereoInput("parameters-underflow");
    const json meta = metadataFor(dir, {"--input-gain", "1e-400", "--output-gain", "-1e-400"});
    effect::PlainValues want = effect::defaultValues();
    checkParameters(meta, want);
}

TEST_CASE("atype cli: --bands reaches all 16 band combinations (review M8)") {
    const fs::path dir = stereoInput("parameters-bands-all");
    for (unsigned mask = 0; mask < 16; ++mask) {
        std::string list;
        for (unsigned b = 0; b < 4; ++b)
            if (mask & (1u << b)) list += (list.empty() ? "" : ",") + std::to_string(b + 1);
        if (list.empty()) list = "none";
        CAPTURE(list);
        const json meta = metadataFor(dir, {"--bands", list});
        effect::PlainValues want = effect::defaultValues();
        for (std::size_t b = 0; b < 4; ++b) want[acfx::kATypeBand1 + b] = (mask & (1u << b)) ? 1.0f : 0.0f;
        checkParameters(meta, want);
    }
}

TEST_CASE("atype cli: parameter values are written as the shortest text of their float (review M10)") {
    const fs::path dir = stereoInput("parameters-float-text");
    const json meta = metadataFor(dir, {"--input-gain", "0.1", "--amount", "33.3"});
    const std::string text = fileText(dir / "meta.json");
    CHECK(text.find("\"value\": 0.1,") != std::string::npos);
    CHECK(text.find("\"value\": 33.3,") != std::string::npos);
    effect::PlainValues want = effect::defaultValues();
    want[acfx::kATypeInput] = 0.1f;
    want[acfx::kATypeAmount] = 33.3f;
    checkParameters(meta, want);
}
