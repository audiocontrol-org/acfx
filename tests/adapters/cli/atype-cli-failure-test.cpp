// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-failure-test.cpp: an engine failure during an `atype` run (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §8; operator decision
// 2026-12-18 on the Task 8 review):
//   - the run completes, keeps its output and metadata, reports the failure on stderr and in the
//     metadata, and exits 6 (a distinct code);
//   - the output equals the effect's own under the same failures, run in 512-sample blocks: a
//     failed channel is silenced to the end of its block, so this is where the CLI's block size
//     can be seen in its output (review M2; without a failure the output is the same in any block
//     size, as Task 6's block-size independence shows), and the test checks that a 256-sample
//     run differs;
//   - the shipping `atype` has no way to force a failure: on the same input it exits 0;
//   - the test build's metadata says "testBuild": "forced-failure"; the shipping atype's has no
//     such field (re-review minor 9).
// Failures are forced by the test-only build atype_forced_failure (adapters/cli/CMakeLists.txt,
// ACFX_ATYPE_TEST_FORCED_FAILURE): the same sources, with every solve capped at 1 iteration and 1
// rescue, the cap the effect's own failure tests use. It exists only under the test preset.

#include "atype-cli-test-support.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <string>
#include <vector>

using namespace atype_cli_test;
namespace effect = acfx::a_type_encoder_effect;
using nlohmann::json;

TEST_CASE("atype cli: an engine failure keeps the output and metadata and exits 6") {
    const double rate = 48000.0;
    const int frames = 4 * 512 + 100;
    const fs::path dir = workDirectory("failure-forced");
    const WavFile in = makeWav(testSignal(2, frames, rate, 0.5), 2, static_cast<std::uint32_t>(rate), SampleFormat::float32);
    writeBytes(dir / "in.wav", wavBytes(in));

    const RunResult r = runAtype(dir, {"encode", "in.wav", "out.wav", "--metadata", "meta.json"}, ACFX_ATYPE_FORCED_FAILURE_EXECUTABLE);
    INFO(r.err);
    CHECK(r.exitCode == 6);
    CHECK(r.err.find("atype: the engine failed") != std::string::npos);
    REQUIRE(fs::exists(dir / "out.wav"));
    REQUIRE(fs::exists(dir / "meta.json"));

    const json m = json::parse(fileText(dir / "meta.json"));
    // Re-review minor 9: the test build says so in its metadata.
    CHECK(m.value("testBuild", std::string()) == "forced-failure");
    const json& f = m.at("failures");
    CHECK(f.at("failed").get<bool>());
    CHECK(f.at("count").get<std::int64_t>() > 0);
    CHECK(f.at("resets").get<std::int64_t>() > 0);
    CHECK(f.at("first").at("kind").get<std::string>() != "none");

    acfx::a_type_encoder::RealtimeNewtonOptions cap;
    cap.maxIterations = 1;
    cap.rescueMaxIterations = 1;
    acfx::ATypeEncoderEffect::Status s;
    const std::vector<float> input = decodeSamples(in);
    const std::vector<float> want =
        effectOutput(input, 2, rate, effect::defaultValues(), acfx::ATypeEncoderEffect::EnginePath::automatic, &s, &cap, 512);
    CHECK(f.at("count").get<std::int64_t>() == s.failures);
    CHECK(f.at("resets").get<std::int64_t>() == s.resets);
    const std::vector<float> got = decodeSamples(parseWav(readBytes(dir / "out.wav")));
    REQUIRE(got.size() == want.size());
    CHECK(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)) == 0);
    const std::vector<float> other =
        effectOutput(input, 2, rate, effect::defaultValues(), acfx::ATypeEncoderEffect::EnginePath::automatic, nullptr, &cap, 256);
    CHECK(std::memcmp(got.data(), other.data(), got.size() * sizeof(float)) != 0);

    const fs::path shipping = workDirectory("failure-shipping");
    writeBytes(shipping / "in.wav", wavBytes(in));
    const RunResult plain = runAtype(shipping, {"encode", "in.wav", "out.wav", "--metadata", "meta.json"});
    INFO(plain.err);
    CHECK(plain.exitCode == 0);
    CHECK_FALSE(json::parse(fileText(shipping / "meta.json")).contains("testBuild"));
}
