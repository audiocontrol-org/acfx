// atype-encode.cpp: the atype CLI's encode command (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10). See atype-encode.h.

#include "atype-encode.h"

#include "atype-errors.h"
#include "atype-metadata.h"

#include <filesystem>
#include <fstream>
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

void removeQuietly(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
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
    try {
        fx->prepare({static_cast<double>(reader.sampleRate()), kBlockSize, reader.channels()});
    } catch (const std::invalid_argument& e) {
        throw CliError(kExitUnsupportedInput, "the input '" + options.inputPath + "': " + e.what());
    }

    std::ofstream metadata;
    if (options.metadataPath) {
        metadata.open(*options.metadataPath, std::ios::out | std::ios::trunc);
        if (!metadata) throw CliError(kExitUnwritableOutput, "cannot create the metadata file '" + *options.metadataPath + "'");
    }
    try {
        {
            WavWriter writer(options.outputPath, report.outputFormat, report.channels, report.sampleRate);
            processAll(reader, *fx, writer);
            writer.close();
            report.clippedSamples = writer.clippedSamples();
        }
        report.frames = reader.frames();
        report.configuration = fx->configuration();
        report.status = fx->status();
        if (options.metadataPath) {
            metadata << metadataJson(report);
            metadata.close();
            if (!metadata) throw CliError(kExitUnwritableOutput, "writing the metadata file '" + *options.metadataPath + "' failed");
        }
    } catch (...) {
        if (metadata.is_open()) metadata.close();
        removeQuietly(options.outputPath);
        if (options.metadataPath) removeQuietly(*options.metadataPath);
        throw;
    }
    return report;
}

}  // namespace acfx::atype_cli
