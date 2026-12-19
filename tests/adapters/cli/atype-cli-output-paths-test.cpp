// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-output-paths-test.cpp: what an `atype` output path may name (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; Task 8 re-review minor
// fixes 1, 5, 6):
//   - an output that is a symbolic link is written through it: the file it names is replaced, and
//     the link survives; a dangling link is refused, exit 5, and left alone;
//   - /dev/null may take both the audio and the metadata;
//   - a FIFO for the audio (which the WAV writer must seek back in to finish its header) is
//     refused before anything is encoded or written, exit 5.
// POSIX only (symbolic links, FIFOs, /dev/null).

#include "atype-cli-test-support.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace atype_cli_test;

namespace {

fs::path directoryWithInput(const std::string& name) {
    const fs::path dir = workDirectory(name);
    writeBytes(dir / "in.wav", wavBytes(makeWav(testSignal(2, 1500, 48000.0), 2, 48000, SampleFormat::pcm16)));
    return dir;
}

void writeText(const fs::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary);
    f << text;
}

// No temporary or backup file left in the directory.
void checkNoLeftovers(const fs::path& dir) {
    for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
        const std::string n = e.path().filename().string();
        CAPTURE(n);
        CHECK(n.find("atype-tmp") == std::string::npos);
        CHECK(n.find("atype-backup") == std::string::npos);
    }
}

}  // namespace

#ifndef _WIN32

TEST_CASE("atype cli: an output that is a symbolic link is written through it, and the link survives") {
    const fs::path dir = directoryWithInput("paths-symlink");
    fs::create_directory(dir / "elsewhere");
    writeText(dir / "elsewhere" / "real.wav", "a previous output");
    writeText(dir / "elsewhere" / "real.json", "a previous metadata file");
    fs::create_symlink("elsewhere/real.wav", dir / "link.wav");
    fs::create_symlink("elsewhere/real.json", dir / "link.json");
    const RunResult r = runAtype(dir, {"encode", "in.wav", "link.wav", "--metadata", "link.json"});
    INFO(r.err);
    REQUIRE(r.exitCode == 0);
    CHECK(fs::is_symlink(fs::symlink_status(dir / "link.wav")));
    CHECK(fs::read_symlink(dir / "link.wav") == fs::path("elsewhere/real.wav"));
    CHECK(fs::is_symlink(fs::symlink_status(dir / "link.json")));
    CHECK(parseWav(readBytes(dir / "elsewhere" / "real.wav")).channels == 2);
    CHECK(fileText(dir / "elsewhere" / "real.json").find("\"tool\": \"atype\"") != std::string::npos);
    checkNoLeftovers(dir);
    checkNoLeftovers(dir / "elsewhere");
}

TEST_CASE("atype cli: a symbolic link to a file not yet there is refused, and left alone") {
    const fs::path dir = directoryWithInput("paths-dangling-symlink");
    fs::create_symlink("missing/real.wav", dir / "dangling.wav");
    fs::create_symlink("nothing.json", dir / "dangling.json");
    for (const std::vector<std::string>& args : {std::vector<std::string>{"encode", "in.wav", "dangling.wav"},
                                                 std::vector<std::string>{"encode", "in.wav", "o.wav", "--metadata", "dangling.json"}}) {
        const RunResult r = runAtype(dir, args);
        INFO(r.err);
        CHECK(r.exitCode == 5);
        CHECK(r.err.find("symbolic link") != std::string::npos);
        CHECK(r.err.find("does not exist") != std::string::npos);
    }
    CHECK(fs::read_symlink(dir / "dangling.wav") == fs::path("missing/real.wav"));
    CHECK_FALSE(fs::exists(dir / "nothing.json"));
    CHECK_FALSE(fs::exists(dir / "o.wav"));
    checkNoLeftovers(dir);
}

TEST_CASE("atype cli: a FIFO for the audio is refused before anything is encoded") {
    const fs::path dir = directoryWithInput("paths-fifo");
    const fs::path fifo = dir / "out.fifo";
    REQUIRE(mkfifo(fifo.c_str(), 0600) == 0);
    // A reader holds the FIFO open (without blocking), so opening it to write would not block:
    // the refusal must come from what it is, not from a blocked open.
    const int reader = open(fifo.c_str(), O_RDONLY | O_NONBLOCK);
    REQUIRE(reader >= 0);
    const RunResult r = runAtype(dir, {"encode", "in.wav", "out.fifo"});
    INFO(r.err);
    CHECK(r.exitCode == 5);
    CHECK(r.err.find("out.fifo") != std::string::npos);
    CHECK(r.err.find("cannot seek") != std::string::npos);
    char byte = 0;
    CHECK(read(reader, &byte, 1) <= 0);  // nothing was written to it
    close(reader);
    checkNoLeftovers(dir);
}

TEST_CASE("atype cli: /dev/null may take both the audio and the metadata") {
    const fs::path dir = directoryWithInput("paths-dev-null");
    const RunResult r = runAtype(dir, {"encode", "in.wav", "/dev/null", "--metadata", "/dev/null"});
    INFO(r.err);
    CHECK(r.exitCode == 0);
    // Still refused: the same regular file for both.
    const RunResult same = runAtype(dir, {"encode", "in.wav", "out.wav", "--metadata", "out.wav"});
    CHECK(same.exitCode == 2);
    checkNoLeftovers(dir);
}

#endif
