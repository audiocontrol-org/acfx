// SPDX-License-Identifier: GPL-3.0-or-later
// atype-cli-commit-test.cpp: the atype CLI commits its audio and metadata together (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; Task 8 re-review minor
// fix 3): commitOutputs (adapters/cli/atype-output-file.h) renames each temporary file over its
// target, keeping each existing target as a backup until every rename has succeeded; if one fails,
// every target is put back as it was (an existing one restored, a new one removed) and no
// temporary or backup file is left. Tested on OutputFile itself: a rename failing after another
// has succeeded cannot be arranged from outside a run.

#include "atype-cli-test-support.h"

#include "atype-errors.h"
#include "atype-output-file.h"

#include <doctest/doctest.h>

#include <cstdio>
#include <string>

using namespace atype_cli_test;
using acfx::atype_cli::CliError;
using acfx::atype_cli::commitOutputs;
using acfx::atype_cli::OutputFile;

namespace {

void writeText(const fs::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary);
    f << text;
}

void put(OutputFile& f, const std::string& text) {
    REQUIRE(std::fwrite(text.data(), 1, text.size(), f.file()) == text.size());
    f.close();
}

void checkNoLeftovers(const fs::path& dir) {
    for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
        const std::string n = e.path().filename().string();
        CAPTURE(n);
        CHECK(n.find("atype-tmp") == std::string::npos);
        CHECK(n.find("atype-backup") == std::string::npos);
    }
}

// The metadata's temporary file removed (as by another process) once written: its rename then
// fails, after the audio's has succeeded.
void removeMetadataTemporary(const fs::path& dir) {
    for (const fs::directory_entry& e : fs::directory_iterator(dir))
        if (e.path().filename().string().rfind(".meta.json.atype-tmp-", 0) == 0) fs::remove(e.path());
}

}  // namespace

TEST_CASE("atype cli: both outputs replace their targets together, and no backup is left") {
    const fs::path dir = workDirectory("commit-success");
    writeText(dir / "out.wav", "old audio");
    writeText(dir / "meta.json", "old metadata");
    {
        OutputFile audio((dir / "out.wav").string(), "output", OutputFile::Access::seekable);
        OutputFile meta((dir / "meta.json").string(), "metadata file", OutputFile::Access::sequential);
        put(audio, "new audio");
        put(meta, "new metadata");
        commitOutputs({&audio, &meta});
    }
    CHECK(fileText(dir / "out.wav") == "new audio");
    CHECK(fileText(dir / "meta.json") == "new metadata");
    checkNoLeftovers(dir);
}

TEST_CASE("atype cli: when the metadata cannot replace its target, the previous audio is restored") {
    const fs::path dir = workDirectory("commit-restores-audio");
    writeText(dir / "out.wav", "old audio");
    writeText(dir / "meta.json", "old metadata");
    {
        OutputFile audio((dir / "out.wav").string(), "output", OutputFile::Access::seekable);
        OutputFile meta((dir / "meta.json").string(), "metadata file", OutputFile::Access::sequential);
        put(audio, "new audio");
        put(meta, "new metadata");
        removeMetadataTemporary(dir);
        CHECK_THROWS_AS(commitOutputs({&audio, &meta}), CliError);
    }
    CHECK(fileText(dir / "out.wav") == "old audio");
    CHECK(fileText(dir / "meta.json") == "old metadata");
    checkNoLeftovers(dir);
}

TEST_CASE("atype cli: when the metadata cannot replace its target, a new audio output is removed") {
    const fs::path dir = workDirectory("commit-removes-new-audio");
    writeText(dir / "meta.json", "old metadata");
    {
        OutputFile audio((dir / "out.wav").string(), "output", OutputFile::Access::seekable);
        OutputFile meta((dir / "meta.json").string(), "metadata file", OutputFile::Access::sequential);
        put(audio, "new audio");
        put(meta, "new metadata");
        removeMetadataTemporary(dir);
        CHECK_THROWS_AS(commitOutputs({&audio, &meta}), CliError);
    }
    CHECK_FALSE(fs::exists(dir / "out.wav"));
    CHECK(fileText(dir / "meta.json") == "old metadata");
    checkNoLeftovers(dir);
}

TEST_CASE("atype cli: a directory put in an output's place is not moved, and nothing is replaced") {
    const fs::path dir = workDirectory("commit-directory-in-place");
    writeText(dir / "out.wav", "old audio");
    writeText(dir / "meta.json", "old metadata");
    {
        OutputFile audio((dir / "out.wav").string(), "output", OutputFile::Access::seekable);
        OutputFile meta((dir / "meta.json").string(), "metadata file", OutputFile::Access::sequential);
        put(audio, "new audio");
        put(meta, "new metadata");
        fs::remove(dir / "meta.json");
        fs::create_directory(dir / "meta.json");
        writeText(dir / "meta.json" / "inside", "kept");
        CHECK_THROWS_AS(commitOutputs({&audio, &meta}), CliError);
    }
    CHECK(fileText(dir / "out.wav") == "old audio");
    CHECK(fileText(dir / "meta.json" / "inside") == "kept");
    checkNoLeftovers(dir);
}
