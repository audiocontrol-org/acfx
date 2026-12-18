// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-errors-test.cpp: every error path of the `atype` CLI (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10): a descriptive
// message on stderr and a non-zero exit code, by kind:
//   2  the command line (no command, an unknown command or flag, a missing or bad value, a value
//      outside the parameter table's range, a repeated flag, the output naming the input);
//   3  the input cannot be read (missing or not openable, not a RIFF WAV, truncated, a data chunk
//      declared empty with audio after it, the streaming size 0xFFFFFFFF, or a size that is not a
//      whole number of frames; review M5, M6);
//   4  the input is not supported (its sample format, more than two channels, its sample rate, a
//      NaN or infinite float sample, review I4);
//   5  an output cannot be written (the audio or the metadata).
// No output file is left behind by a failed run. `--help` prints the usage and exits 0.

#include "atype-cli-test-support.h"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <string>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

using namespace atype_cli_test;

namespace {

struct ErrorCase {
    const char* name;
    std::vector<std::string> args;
    int exitCode;
    std::vector<std::string> messageParts;  // each must appear in stderr
};

void checkError(const fs::path& dir, const ErrorCase& c) {
    CAPTURE(c.name);
    const RunResult r = runAtype(dir, c.args);
    INFO("stderr: " << r.err);
    CHECK(r.exitCode == c.exitCode);
    CHECK(r.err.rfind("atype: ", 0) == 0);
    for (const std::string& part : c.messageParts) {
        CAPTURE(part);
        CHECK(r.err.find(part) != std::string::npos);
    }
    CHECK_FALSE(fs::exists(dir / "out.wav"));
    CHECK_FALSE(fs::exists(dir / "meta.json"));
}

fs::path directoryWithInput(const std::string& name) {
    const fs::path dir = workDirectory(name);
    writeBytes(dir / "in.wav", wavBytes(makeWav(testSignal(2, 600, 48000.0), 2, 48000, SampleFormat::pcm16)));
    return dir;
}

// A mono 16-bit WAV with an empty data chunk, followed by `after` (its RIFF size counting them).
std::vector<std::uint8_t> emptyDataThen(const std::vector<std::uint8_t>& after) {
    std::vector<std::uint8_t> b = wavBytes(makeWav({}, 1, 48000, SampleFormat::pcm16));
    b.insert(b.end(), after.begin(), after.end());
    const std::uint32_t riff = static_cast<std::uint32_t>(b.size() - 8);
    for (int i = 0; i < 4; ++i) b[4 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>((riff >> (8 * i)) & 0xff);
    return b;
}

}  // namespace

TEST_CASE("atype cli: --help prints the usage and exits 0") {
    const fs::path dir = workDirectory("errors-help");
    const RunResult r = runAtype(dir, {"--help"});
    CHECK(r.exitCode == 0);
    CHECK(r.out.find("atype encode") != std::string::npos);
    CHECK(r.out.find("--preset") != std::string::npos);
}

TEST_CASE("atype cli: command-line errors exit 2 with a descriptive message") {
    const fs::path dir = directoryWithInput("errors-command-line");
    const std::vector<ErrorCase> cases{
        {"no arguments", {}, 2, {"no command"}},
        {"unknown command", {"decode", "in.wav", "out.wav"}, 2, {"unknown command", "decode"}},
        {"no files", {"encode"}, 2, {"input and an output"}},
        {"one file", {"encode", "in.wav"}, 2, {"input and an output"}},
        {"three files", {"encode", "in.wav", "out.wav", "more.wav"}, 2, {"more.wav"}},
        {"unknown flag", {"encode", "in.wav", "out.wav", "--loud"}, 2, {"unknown option", "--loud"}},
        {"missing value", {"encode", "in.wav", "out.wav", "--input-gain"}, 2, {"--input-gain", "needs a value"}},
        {"not a number", {"encode", "in.wav", "out.wav", "--input-gain", "loud"}, 2, {"--input-gain", "loud", "not a number"}},
        {"trailing junk", {"encode", "in.wav", "out.wav", "--amount", "50%"}, 2, {"--amount", "50%", "not a number"}},
        {"not finite", {"encode", "in.wav", "out.wav", "--timing", "nan"}, 2, {"--timing", "not a number"}},
        {"out of range", {"encode", "in.wav", "out.wav", "--reference", "-5"}, 2, {"--reference", "-30 to -10", "Reference"}},
        // Review M4: plain decimal numbers only; an overflow is out of the table's range.
        {"leading space", {"encode", "in.wav", "out.wav", "--input-gain", " 3"}, 2, {"--input-gain", "not a number"}},
        {"trailing space", {"encode", "in.wav", "out.wav", "--input-gain", "3 "}, 2, {"--input-gain", "not a number"}},
        {"hex float", {"encode", "in.wav", "out.wav", "--input-gain", "0x1p2"}, 2, {"--input-gain", "0x1p2", "not a number"}},
        {"infinity", {"encode", "in.wav", "out.wav", "--input-gain", "inf"}, 2, {"--input-gain", "not a number"}},
        {"overflow", {"encode", "in.wav", "out.wav", "--input-gain", "1e999"}, 2, {"--input-gain", "1e999", "-24 to 24", "Input"}},
        {"repeated flag", {"encode", "in.wav", "out.wav", "--amount", "50", "--amount", "60"}, 2, {"--amount", "more than once"}},
        {"unknown preset", {"encode", "in.wav", "out.wav", "--preset", "vintage"}, 2,
         {"--preset", "vintage", "original", "studio-trick", "presence", "air"}},
        {"band out of range", {"encode", "in.wav", "out.wav", "--bands", "1,5"}, 2, {"--bands", "5", "1 to 4"}},
        {"band twice", {"encode", "in.wav", "out.wav", "--bands", "3,3"}, 2, {"--bands", "3", "more than once"}},
        {"band not a number", {"encode", "in.wav", "out.wav", "--bands", "3,x"}, 2, {"--bands", "x"}},
        {"bands empty item", {"encode", "in.wav", "out.wav", "--bands", "3,"}, 2, {"--bands"}},
        {"band gain without =", {"encode", "in.wav", "out.wav", "--band-gain", "3"}, 2, {"--band-gain", "n=dB"}},
        {"band gain bad band", {"encode", "in.wav", "out.wav", "--band-gain", "0=-3"}, 2, {"--band-gain", "1 to 4"}},
        {"band gain bad dB", {"encode", "in.wav", "out.wav", "--band-gain", "2=x"}, 2, {"--band-gain", "not a number"}},
        {"band gain out of range", {"encode", "in.wav", "out.wav", "--band-gain", "2=7"}, 2,
         {"--band-gain", "-12 to 6", "Band 2 correction gain"}},
        {"band gain twice", {"encode", "in.wav", "out.wav", "--band-gain", "2=1", "--band-gain", "2=-1"}, 2,
         {"--band-gain", "band 2", "more than once"}},
        {"bad engine path", {"encode", "in.wav", "out.wav", "--engine-path", "gpu"}, 2, {"--engine-path", "gpu", "automatic", "scalar"}},
        {"bad format", {"encode", "in.wav", "out.wav", "--format", "pcm8"}, 2, {"--format", "pcm8", "pcm16", "pcm24", "pcm32", "float32"}},
        {"link with a value", {"encode", "in.wav", "out.wav", "--link=yes"}, 2, {"unknown option", "--link=yes"}},
        {"output is the input", {"encode", "in.wav", "in.wav"}, 2, {"output", "input"}},
        {"metadata is the output", {"encode", "in.wav", "out.wav", "--metadata", "out.wav"}, 2, {"--metadata", "output"}},
        // Review M3: a flag's value is never another flag.
        {"value is a flag", {"encode", "in.wav", "out.wav", "--metadata", "--link"}, 2, {"--metadata", "needs a value", "--link"}},
        {"preset value is a flag", {"encode", "in.wav", "out.wav", "--preset", "--bands", "3"}, 2, {"--preset", "needs a value", "--bands"}},
    };
    for (const ErrorCase& c : cases) checkError(dir, c);
}

TEST_CASE("atype cli: an input that cannot be read exits 3") {
    const fs::path dir = workDirectory("errors-unreadable");
    {
        std::ofstream text(dir / "text.wav");
        text << "this is not a WAV file at all, just some text long enough to look like a header\n";
    }
    // A data chunk declaring 4000 bytes, holding 400.
    std::vector<std::uint8_t> truncated = wavBytes(makeWav(testSignal(1, 2000, 48000.0), 1, 48000, SampleFormat::pcm16));
    truncated.resize(44 + 400);
    writeBytes(dir / "truncated.wav", truncated);
    // Review M5: the data chunk's declared size. setDataSize writes it into a 44-byte header.
    const auto setDataSize = [](std::vector<std::uint8_t> b, std::uint32_t size) {
        for (int i = 0; i < 4; ++i) b[40 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>((size >> (8 * i)) & 0xff);
        return b;
    };
    const std::vector<std::uint8_t> audio = wavBytes(makeWav(testSignal(1, 2000, 48000.0), 1, 48000, SampleFormat::pcm16));
    writeBytes(dir / "zero-declared.wav", setDataSize(audio, 0));
    writeBytes(dir / "streaming.wav", setDataSize(audio, 0xFFFFFFFFu));
    std::vector<std::uint8_t> partial = setDataSize(audio, 3999);
    partial.resize(44 + 3999);
    writeBytes(dir / "partial-frame.wav", partial);
    writeBytes(dir / "unreadable.wav", audio);
    fs::permissions(dir / "unreadable.wav", fs::perms::none);
    std::vector<ErrorCase> cases{
        {"missing", {"encode", "absent.wav", "out.wav"}, 3, {"cannot open", "absent.wav", "No such file"}},
        {"not a WAV", {"encode", "text.wav", "out.wav"}, 3, {"text.wav", "WAV"}},
        {"truncated", {"encode", "truncated.wav", "out.wav"}, 3, {"truncated.wav", "truncated"}},
        {"empty data chunk with audio after it", {"encode", "zero-declared.wav", "out.wav"}, 3,
         {"zero-declared.wav", "declares an empty data chunk", "4000 bytes"}},
        {"streaming size", {"encode", "streaming.wav", "out.wav"}, 3, {"streaming.wav", "0xFFFFFFFF", "unfinished"}},
        {"partial frame", {"encode", "partial-frame.wav", "out.wav"}, 3,
         {"partial-frame.wav", "3999 bytes", "not a whole number of 2-byte frames"}},
        // Re-review minor 2: audio that starts with four letters is not a chunk (its "size" does
        // not fit the file).
        {"empty data chunk with ASCII-like audio after it", {"encode", "zero-asciiaudio.wav", "out.wav"}, 3,
         {"zero-asciiaudio.wav", "declares an empty data chunk", "2048 bytes"}},
    };
    writeBytes(dir / "zero-asciiaudio.wav", emptyDataThen(std::vector<std::uint8_t>(2048, 'A')));
    // Review M6: a file that exists but cannot be opened says so (not as root, who can open it).
#ifndef _WIN32
    if (geteuid() != 0) cases.push_back({"unreadable", {"encode", "unreadable.wav", "out.wav"}, 3, {"cannot open", "unreadable.wav", "Permission denied"}});
#endif
    for (const ErrorCase& c : cases) checkError(dir, c);
    fs::permissions(dir / "unreadable.wav", fs::perms::owner_read | fs::perms::owner_write);
}

TEST_CASE("atype cli: an input with an empty data chunk encodes to an empty output") {
    const fs::path dir = workDirectory("errors-empty-data");
    writeBytes(dir / "empty.wav", wavBytes(makeWav({}, 1, 48000, SampleFormat::pcm16)));
    // Re-review minor 2: followed by a chunk whose ID is any printable ASCII (XMP's "_PMX"), by a
    // LIST chunk, or by a lone pad byte (no chunk at all).
    const auto chunk = [](const std::string& id, const std::string& body) {
        std::vector<std::uint8_t> b(id.begin(), id.end());
        put32(b, static_cast<std::uint32_t>(body.size()));
        b.insert(b.end(), body.begin(), body.end());
        return b;
    };
    writeBytes(dir / "zero-xmp.wav", emptyDataThen(chunk("_PMX", "abcd")));
    writeBytes(dir / "zero-list.wav", emptyDataThen(chunk("LIST", "INFO")));
    writeBytes(dir / "zero-junkpad.wav", emptyDataThen({0}));
    for (const std::string name : {"empty.wav", "zero-xmp.wav", "zero-list.wav", "zero-junkpad.wav"}) {
        CAPTURE(name);
        const RunResult r = runAtype(dir, {"encode", name, "out.wav"});
        INFO(r.err);
        CHECK(r.exitCode == 0);
        CHECK(parseWav(readBytes(dir / "out.wav")).data.empty());
    }
}

TEST_CASE("atype cli: an unsupported input exits 4") {
    const fs::path dir = workDirectory("errors-unsupported");
    WavFile eightBit = makeWav(testSignal(1, 100, 48000.0), 1, 48000, SampleFormat::pcm16);
    eightBit.bitsPerSample = 8;
    eightBit.data.resize(100);
    writeBytes(dir / "eight-bit.wav", wavBytes(eightBit));
    WavFile double64 = makeWav(testSignal(1, 100, 48000.0), 1, 48000, SampleFormat::float32);
    double64.bitsPerSample = 64;
    double64.data.resize(800);
    writeBytes(dir / "double.wav", wavBytes(double64));
    WavFile alaw = makeWav(testSignal(1, 100, 48000.0), 1, 48000, SampleFormat::pcm16);
    alaw.formatTag = 6;
    alaw.bitsPerSample = 8;
    alaw.data.resize(100);
    writeBytes(dir / "alaw.wav", wavBytes(alaw));
    writeBytes(dir / "three.wav", wavBytes(makeWav(testSignal(1, 300, 48000.0), 3, 48000, SampleFormat::pcm16)));
    writeBytes(dir / "rate.wav", wavBytes(makeWav(testSignal(1, 300, 22050.0), 1, 22050, SampleFormat::pcm16)));
    // Non-finite float samples (review I4): a NaN at frame 700 of a mono file (past the first
    // block), an infinity at frame 7, channel 1, of a stereo one.
    std::vector<float> nan = testSignal(1, 1000, 48000.0);
    nan[700] = std::nanf("");
    writeBytes(dir / "nan.wav", wavBytes(makeWav(nan, 1, 48000, SampleFormat::float32)));
    std::vector<float> inf = testSignal(2, 1000, 48000.0);
    inf[7 * 2 + 1] = -std::numeric_limits<float>::infinity();
    writeBytes(dir / "inf.wav", wavBytes(makeWav(inf, 2, 48000, SampleFormat::float32)));
    const std::vector<ErrorCase> cases{
        {"8-bit PCM", {"encode", "eight-bit.wav", "out.wav"}, 4, {"eight-bit.wav", "8-bit", "16-, 24- and 32-bit"}},
        {"64-bit float", {"encode", "double.wav", "out.wav"}, 4, {"double.wav", "64-bit", "32-bit float"}},
        {"A-law", {"encode", "alaw.wav", "out.wav"}, 4, {"alaw.wav", "format tag 6"}},
        {"three channels", {"encode", "three.wav", "out.wav"}, 4, {"three.wav", "3 channels", "1 or 2"}},
        {"22.05 kHz", {"encode", "rate.wav", "out.wav"}, 4, {"rate.wav", "22050", "44100", "192000"}},
        {"NaN sample", {"encode", "nan.wav", "out.wav"}, 4, {"nan.wav", "not finite", "frame 700", "channel 0"}},
        {"infinite sample", {"encode", "inf.wav", "out.wav"}, 4, {"inf.wav", "not finite", "frame 7", "channel 1"}},
    };
    for (const ErrorCase& c : cases) checkError(dir, c);
}

TEST_CASE("atype cli: an output that cannot be written exits 5") {
    const fs::path dir = directoryWithInput("errors-unwritable");
    const std::vector<ErrorCase> cases{
        {"audio", {"encode", "in.wav", "absent-directory/out.wav"}, 5, {"absent-directory/out.wav"}},
        {"metadata", {"encode", "in.wav", "out.wav", "--metadata", "absent-directory/meta.json"}, 5, {"absent-directory/meta.json"}},
    };
    for (const ErrorCase& c : cases) checkError(dir, c);
}
