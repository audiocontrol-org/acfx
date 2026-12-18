// SPDX-License-Identifier: GPL-3.0-or-later
// atype-encode.cpp: the atype CLI's encode command (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10). See atype-encode.h.

#include "atype-encode.h"

#include "atype-errors.h"
#include "atype-metadata.h"
#include "atype-output-file.h"

#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace acfx::atype_cli {
namespace {

// Streams the input through the effect into the writer, block by block.
void processAll(WavReader& reader, ATypeEncoderEffect& fx, WavWriter& writer) {
    const int channels = reader.channels();
    const std::size_t block = static_cast<std::size_t>(kBlockSize);
    std::vector<float> interleaved(block * static_cast<std::size_t>(channels));
    std::vector<std::vector<float>> planar(static_cast<std::size_t>(channels), std::vector<float>(block));
    std::vector<float*> pointers;
    for (std::vector<float>& ch : planar) pointers.push_back(ch.data());
    while (true) {
        const std::size_t n = reader.read(interleaved.data(), block);
        if (n == 0) break;
        for (std::size_t i = 0; i < n; ++i)
            for (std::size_t ch = 0; ch < planar.size(); ++ch) planar[ch][i] = interleaved[i * planar.size() + ch];
        AudioBlock io(pointers.data(), channels, static_cast<int>(n));
        fx.process(io);
        for (std::size_t i = 0; i < n; ++i)
            for (std::size_t ch = 0; ch < planar.size(); ++ch) interleaved[i * planar.size() + ch] = planar[ch][i];
        writer.write(interleaved.data(), n);
    }
}

}  // namespace

EncodeReport runEncode(const EncodeOptions& options) {
    WavReader reader(options.inputPath);
    EncodeReport report;
    report.options = options;
    report.inputFormat = reader.format();
    report.outputFormat = options.outputFormat.value_or(reader.format());
    report.channels = reader.channels();
    report.sampleRate = reader.sampleRate();

    auto fx = std::make_unique<ATypeEncoderEffect>();
    fx->setEnginePath(options.enginePath);
    fx->setPlainValues(options.values);
#ifdef ACFX_ATYPE_TEST_FORCED_FAILURE
    // Test-only build (atype_forced_failure, never the shipping atype): every solve capped at 1
    // iteration and 1 rescue, so the engine fails and the failure exit path can be tested.
    a_type_encoder::RealtimeNewtonOptions cap;
    cap.maxIterations = 1;
    cap.rescueMaxIterations = 1;
    fx->setEngineOptions(cap);
#endif
    try {
        fx->prepare({static_cast<double>(reader.sampleRate()), kBlockSize, reader.channels()});
    } catch (const std::invalid_argument& e) {
        throw CliError(kExitUnsupportedInput, "the input '" + options.inputPath + "': " + e.what());
    }

    // Before anything is written: the output must fit a RIFF WAV (review I2).
    checkFitsRiffWav(reader.frames(), report.channels, report.outputFormat, options.outputPath);

    // Each output goes to a temporary file beside its target and replaces it only once everything
    // has succeeded (review C1): a failed run leaves every existing file as it was.
    std::optional<OutputFile> metadata;
    if (options.metadataPath) metadata.emplace(*options.metadataPath, "metadata file", OutputFile::Access::sequential);
    OutputFile audio(options.outputPath, "output", OutputFile::Access::seekable);
    {
        WavWriter writer(audio.file(), options.outputPath, audio.regularFile(), report.outputFormat, report.channels, report.sampleRate);
        processAll(reader, *fx, writer);
        writer.close();
        report.clippedSamples = writer.clippedSamples();
    }
    audio.close();
    report.frames = reader.frames();
    report.configuration = fx->configuration();
    report.status = fx->status();
    if (metadata) {
        const std::string json = metadataJson(report);
        if (std::fwrite(json.data(), 1, json.size(), metadata->file()) != json.size())
            throw CliError(kExitUnwritableOutput, "writing the metadata file '" + *options.metadataPath + "' failed");
        metadata->close();
    }
    // Together (re-review minor 3): if either cannot replace its target, both are put back.
    if (metadata) {
        commitOutputs({&*metadata, &audio});
    } else {
        commitOutputs({&audio});
    }
    return report;
}

}  // namespace acfx::atype_cli
