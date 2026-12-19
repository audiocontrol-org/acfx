// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-signals-test.cpp: an `atype` run interrupted by SIGINT or SIGTERM (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; Task 8 re-review minor
// fix 4): it removes the temporary files it was writing, leaves the existing output and metadata as
// they were, and dies of the same signal. (SIGKILL cannot be caught: it leaves them.) POSIX only.

#include "atype-cli-test-support.h"

#include <doctest/doctest.h>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace atype_cli_test;

#ifndef _WIN32

namespace {

void writeText(const fs::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary);
    f << text;
}

bool temporaryPresent(const fs::path& dir) {
    for (const fs::directory_entry& e : fs::directory_iterator(dir))
        if (e.path().filename().string().find("atype-tmp") != std::string::npos) return true;
    return false;
}

// A long input (a sparse file: 20 minutes of silence, stereo 16-bit at 48 kHz, no disk blocks), so
// the run is still encoding when the signal comes.
void writeLongInput(const fs::path& p) {
    const std::uint32_t dataBytes = 20u * 60u * 48000u * 4u;
    std::vector<std::uint8_t> header = wavBytes(makeWav({}, 2, 48000, SampleFormat::pcm16));
    for (int i = 0; i < 4; ++i) {
        header[40 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>((dataBytes >> (8 * i)) & 0xff);
        header[4 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(((36 + dataBytes) >> (8 * i)) & 0xff);
    }
    writeBytes(p, header);
    fs::resize_file(p, 44 + static_cast<std::uintmax_t>(dataBytes));
}

// Starts atype in `dir`, waits until its temporary files exist, sends `sig`, and returns the
// wait status.
int interruptedRun(const fs::path& dir, int sig) {
    const pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        if (chdir(dir.c_str()) != 0) _exit(127);
        const int devNull = open("/dev/null", O_WRONLY);
        dup2(devNull, 1);
        dup2(devNull, 2);
        execl(ACFX_ATYPE_EXECUTABLE, "atype", "encode", "long.wav", "out.wav", "--metadata", "meta.json", static_cast<char*>(nullptr));
        _exit(127);
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!temporaryPresent(dir) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(temporaryPresent(dir));
    kill(pid, sig);
    int status = 0;
    waitpid(pid, &status, 0);
    return status;
}

}  // namespace

TEST_CASE("atype cli: SIGINT or SIGTERM removes the temporary files and keeps the previous outputs") {
    for (int sig : {SIGINT, SIGTERM}) {
        CAPTURE(sig);
        const fs::path dir = workDirectory("signals-" + std::to_string(sig));
        writeLongInput(dir / "long.wav");
        writeText(dir / "out.wav", "a previous output");
        writeText(dir / "meta.json", "a previous metadata file");
        const int status = interruptedRun(dir, sig);
        CHECK(WIFSIGNALED(status));
        if (WIFSIGNALED(status)) CHECK(WTERMSIG(status) == sig);
        CHECK_FALSE(temporaryPresent(dir));
        CHECK(fileText(dir / "out.wav") == "a previous output");
        CHECK(fileText(dir / "meta.json") == "a previous metadata file");
        fs::remove(dir / "long.wav");
    }
}

#endif
