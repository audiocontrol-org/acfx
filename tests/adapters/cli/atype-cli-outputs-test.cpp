// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-outputs-test.cpp: how the `atype` CLI treats the files it writes (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; Task 8 review C1, I1,
// I2, I3):
//   - the audio and the metadata are written to temporary files beside their targets and renamed
//     over them only when the run succeeds; a failed run leaves every existing file as it was
//     (a previous output, a previous metadata file, a read-only output) and leaves no temporary
//     file behind (C1);
//   - an output path that is a directory, or an existing output that is not writable, is refused
//     with exit 5 and left alone (C1), as is a writable output in a read-only directory (re-review
//     minor 7);
//   - an output that is the input under another name (a hard link) is refused with exit 2, and
//     the input is left intact (I3);
//   - a write failure is detected (/dev/full, where the system has it), exit 5 (I1);
//   - an output too large for a RIFF WAV (over 4 GiB) is refused before anything is written,
//     exit 7 (I2), on a sparse input file whose header declares the length (no real 4 GiB file).

#include "atype-cli-test-support.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

using namespace atype_cli_test;

namespace {

fs::path directoryWithInputs(const std::string& name) {
    const fs::path dir = workDirectory(name);
    writeBytes(dir / "in.wav", wavBytes(makeWav(testSignal(2, 1500, 48000.0), 2, 48000, SampleFormat::pcm16)));
    // A float input with a NaN in its middle: the run fails after it has started writing.
    std::vector<float> x = testSignal(1, 3000, 48000.0);
    x[2000] = std::nanf("");
    writeBytes(dir / "fails-midway.wav", wavBytes(makeWav(x, 1, 48000, SampleFormat::float32)));
    return dir;
}

void writeText(const fs::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary);
    f << text;
}

// The directory's entries, by name.
std::vector<std::string> entries(const fs::path& dir) {
    std::vector<std::string> names;
    for (const fs::directory_entry& e : fs::directory_iterator(dir)) names.push_back(e.path().filename().string());
    std::sort(names.begin(), names.end());
    return names;
}

void checkNoTemporaryFiles(const fs::path& dir) {
    for (const std::string& n : entries(dir)) {
        CAPTURE(n);
        CHECK(n.find("atype-tmp") == std::string::npos);
    }
}

bool runningAsRoot() {
#ifndef _WIN32
    return geteuid() == 0;
#else
    return false;
#endif
}

}  // namespace

TEST_CASE("atype cli: a failed run leaves an existing output and metadata file as they were") {
    const fs::path dir = directoryWithInputs("outputs-failed-run-keeps-files");
    writeText(dir / "out.wav", "a previous output");
    writeText(dir / "meta.json", "a previous metadata file");
    const RunResult r = runAtype(dir, {"encode", "fails-midway.wav", "out.wav", "--metadata", "meta.json"});
    INFO(r.err);
    CHECK(r.exitCode != 0);
    CHECK(fileText(dir / "out.wav") == "a previous output");
    CHECK(fileText(dir / "meta.json") == "a previous metadata file");
    checkNoTemporaryFiles(dir);
}

TEST_CASE("atype cli: a successful run replaces an existing output and leaves no temporary file") {
    const fs::path dir = directoryWithInputs("outputs-success-replaces");
    writeText(dir / "out.wav", "a previous output");
    writeText(dir / "meta.json", "a previous metadata file");
    const RunResult r = runAtype(dir, {"encode", "in.wav", "out.wav", "--metadata", "meta.json"});
    INFO(r.err);
    REQUIRE(r.exitCode == 0);
    CHECK(parseWav(readBytes(dir / "out.wav")).channels == 2);
    CHECK(fileText(dir / "meta.json").find("\"tool\": \"atype\"") != std::string::npos);
    checkNoTemporaryFiles(dir);
}

TEST_CASE("atype cli: an output path that is a directory is refused and left alone") {
    const fs::path dir = directoryWithInputs("outputs-directory");
    fs::create_directory(dir / "out.wav");
    writeText(dir / "out.wav" / "inside", "kept");
    fs::create_directory(dir / "meta.json");
    for (const std::vector<std::string>& args : {std::vector<std::string>{"encode", "in.wav", "out.wav"},
                                                 std::vector<std::string>{"encode", "in.wav", "o.wav", "--metadata", "meta.json"}}) {
        const RunResult r = runAtype(dir, args);
        INFO(r.err);
        CHECK(r.exitCode == 5);
        CHECK(r.err.find("is a directory") != std::string::npos);
    }
    CHECK(fs::is_directory(dir / "out.wav"));
    CHECK(fileText(dir / "out.wav" / "inside") == "kept");
    CHECK(fs::is_directory(dir / "meta.json"));
    CHECK_FALSE(fs::exists(dir / "o.wav"));
    checkNoTemporaryFiles(dir);
}

TEST_CASE("atype cli: an existing read-only output is refused and left alone") {
    if (runningAsRoot()) {
        MESSAGE("skipped: running as root, so a read-only file is still writable");
        return;
    }
    const fs::path dir = directoryWithInputs("outputs-read-only");
    writeText(dir / "out.wav", "a read-only output");
    fs::permissions(dir / "out.wav", fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read);
    for (const char* input : {"in.wav", "fails-midway.wav"}) {
        const RunResult r = runAtype(dir, {"encode", input, "out.wav"});
        INFO(r.err);
        CHECK(r.exitCode == 5);
        CHECK(r.err.find("not writable") != std::string::npos);
        CHECK(fileText(dir / "out.wav") == "a read-only output");
    }
    checkNoTemporaryFiles(dir);
    fs::permissions(dir / "out.wav", fs::perms::owner_write, fs::perm_options::add);
}

TEST_CASE("atype cli: a writable output in a read-only directory is refused and left alone") {
    if (runningAsRoot()) {
        MESSAGE("skipped: running as root, so a read-only directory is still writable");
        return;
    }
    // Re-review minor 7: the temporary file beside it cannot be created.
    const fs::path dir = directoryWithInputs("outputs-read-only-directory");
    fs::create_directory(dir / "locked");
    writeText(dir / "locked" / "out.wav", "a writable output");
    fs::permissions(dir / "locked", fs::perms::owner_read | fs::perms::owner_exec);
    const RunResult r = runAtype(dir, {"encode", "in.wav", "locked/out.wav"});
    fs::permissions(dir / "locked", fs::perms::owner_all);
    INFO(r.err);
    CHECK(r.exitCode == 5);
    CHECK(r.err.find("locked/out.wav") != std::string::npos);
    CHECK(fileText(dir / "locked" / "out.wav") == "a writable output");
    checkNoTemporaryFiles(dir / "locked");
}

TEST_CASE("atype cli: an output that is a hard link to the input is refused, and the input kept") {
    const fs::path dir = directoryWithInputs("outputs-hard-link");
    const std::vector<std::uint8_t> before = readBytes(dir / "in.wav");
    fs::create_hard_link(dir / "in.wav", dir / "linked.wav");
    const RunResult r = runAtype(dir, {"encode", "in.wav", "linked.wav"});
    INFO(r.err);
    CHECK(r.exitCode == 2);
    CHECK(r.err.find("is the input file") != std::string::npos);
    CHECK(readBytes(dir / "in.wav") == before);
    const RunResult m = runAtype(dir, {"encode", "in.wav", "out.wav", "--metadata", "linked.wav"});
    CHECK(m.exitCode == 2);
    CHECK(readBytes(dir / "in.wav") == before);
}

TEST_CASE("atype cli: a write failure is detected (/dev/full)") {
    if (!fs::exists("/dev/full")) {
        MESSAGE("skipped: no /dev/full on this system");
        return;
    }
    const fs::path dir = directoryWithInputs("outputs-device-full");
    const RunResult audio = runAtype(dir, {"encode", "in.wav", "/dev/full"});
    INFO(audio.err);
    CHECK(audio.exitCode == 5);
    CHECK(audio.err.find("/dev/full") != std::string::npos);
    const RunResult meta = runAtype(dir, {"encode", "in.wav", "out.wav", "--metadata", "/dev/full"});
    INFO(meta.err);
    CHECK(meta.exitCode == 5);
    CHECK(meta.err.find("/dev/full") != std::string::npos);
    CHECK_FALSE(fs::exists(dir / "out.wav"));
    checkNoTemporaryFiles(dir);
}

TEST_CASE("atype cli: an output over a RIFF WAV's 4 GiB is refused before anything is written") {
    const fs::path dir = workDirectory("outputs-too-large");
    // A sparse 16-bit mono input declaring 1.1 G frames (2.2 GB of zeros, no disk blocks): as
    // 32-bit float its output would hold 4.4 GB of audio.
    const std::uint32_t dataBytes = 2u * 1100000000u;
    WavFile w = makeWav({}, 1, 48000, SampleFormat::pcm16);
    std::vector<std::uint8_t> header = wavBytes(w);
    header[40] = static_cast<std::uint8_t>(dataBytes & 0xff);
    header[41] = static_cast<std::uint8_t>((dataBytes >> 8) & 0xff);
    header[42] = static_cast<std::uint8_t>((dataBytes >> 16) & 0xff);
    header[43] = static_cast<std::uint8_t>((dataBytes >> 24) & 0xff);
    const std::uint32_t riff = 36 + dataBytes;
    for (int i = 0; i < 4; ++i) header[4 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>((riff >> (8 * i)) & 0xff);
    writeBytes(dir / "long.wav", header);
    fs::resize_file(dir / "long.wav", 44 + static_cast<std::uintmax_t>(dataBytes));
    const RunResult r = runAtype(dir, {"encode", "long.wav", "out.wav", "--format", "float32", "--metadata", "meta.json"});
    INFO(r.err);
    CHECK(r.exitCode == 7);
    CHECK(r.err.find("4 GiB") != std::string::npos);
    CHECK(r.err.find("4400000000") != std::string::npos);
    CHECK_FALSE(fs::exists(dir / "out.wav"));
    CHECK_FALSE(fs::exists(dir / "meta.json"));
    checkNoTemporaryFiles(dir);
    fs::remove(dir / "long.wav");
}
