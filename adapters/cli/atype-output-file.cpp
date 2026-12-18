// atype-output-file.cpp: one file the atype CLI writes, committed only when the run succeeds (core
// effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; Task 8
// review C1, I1). See atype-output-file.h.

#include "atype-output-file.h"

#include "atype-errors.h"

#include <atomic>
#include <cerrno>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
#include <io.h>
#include <process.h>
#define ACFX_ATYPE_GETPID _getpid
#else
#include <unistd.h>
#define ACFX_ATYPE_GETPID getpid
#endif

namespace acfx::atype_cli {
namespace {

namespace fs = std::filesystem;

bool writable(const std::string& path) {
#ifdef _WIN32
    return _access(path.c_str(), 2) == 0;
#else
    return access(path.c_str(), W_OK) == 0;
#endif
}

// ".<name>.atype-<kind>-<pid>-<n>" beside the target.
std::string temporaryBeside(const std::string& target, const char* kind) {
    static std::atomic<unsigned> counter{0};
    const fs::path t(target);
    const std::string name = "." + t.filename().string() + ".atype-" + kind + "-" + std::to_string(ACFX_ATYPE_GETPID()) + "-" +
                             std::to_string(counter.fetch_add(1));
    return (t.parent_path() / name).string();
}

}  // namespace

OutputFile::OutputFile(const std::string& target, const std::string& what, Access access) : target_(target), what_(what), path_(target) {
    std::error_code ec;
    if (fs::is_symlink(fs::symlink_status(target, ec))) {
        // Written through the link (re-review minor 1): the file it names is replaced, the link kept.
        const fs::path named = fs::read_symlink(target, ec);
        const fs::path resolved = fs::canonical(target, ec);
        if (ec) {
            const std::string why = ec == std::errc::no_such_file_or_directory ? "which does not exist" : "which cannot be followed (" + ec.message() + ")";
            throw CliError(kExitUnwritableOutput,
                           "the " + what + " '" + target + "' is a symbolic link to '" + named.string() + "', " + why + "; it is left as it is");
        }
        path_ = resolved.string();
    }
    const fs::file_status st = fs::status(path_, ec);
    if (fs::is_directory(st)) throw CliError(kExitUnwritableOutput, "the " + what + " '" + target + "' is a directory");
    if (fs::exists(st) && !fs::is_regular_file(st)) {
        // A device or a pipe: written in place. Opening a FIFO would block until it has a reader,
        // so one that must be seeked in is refused unopened.
        const std::string unseekable = "the " + what + " '" + target + "' is a file atype cannot seek in";
        if (access == Access::seekable && (fs::is_fifo(st) || fs::is_socket(st)))
            throw CliError(kExitUnwritableOutput, unseekable + " (a FIFO or a socket); a WAV file's header is finished last");
        file_ = std::fopen(path_.c_str(), "wb");
        if (file_ == nullptr) fail("cannot open");
        if (access == Access::seekable && std::fseek(file_, 0, SEEK_CUR) != 0) {
            const std::string reason = std::strerror(errno);
            std::fclose(file_);
            file_ = nullptr;
            throw CliError(kExitUnwritableOutput, unseekable + " (" + reason + "); a WAV file's header is finished last");
        }
        return;
    }
    if (fs::exists(st) && !writable(path_))
        throw CliError(kExitUnwritableOutput, "the existing " + what + " '" + target + "' is not writable; it is left as it is");
    temporary_ = temporaryBeside(path_, "tmp");
    file_ = std::fopen(temporary_.c_str(), "wbx");
    if (file_ == nullptr) {
        const std::string reason = std::strerror(errno);
        temporary_.clear();
        throw CliError(kExitUnwritableOutput, "cannot create the " + what + " '" + target + "' (" + reason + ")");
    }
    if (fs::exists(st)) fs::permissions(temporary_, st.permissions(), ec);
}

OutputFile::~OutputFile() {
    if (file_ != nullptr) std::fclose(file_);
    if (!committed_ && !temporary_.empty()) {
        std::error_code ec;
        fs::remove(temporary_, ec);
    }
}

void OutputFile::fail(const std::string& doing) const {
    throw CliError(kExitUnwritableOutput, doing + " the " + what_ + " '" + target_ + "' failed (" + std::strerror(errno) + ")");
}

void OutputFile::close() {
    if (file_ == nullptr) return;
    std::FILE* f = file_;
    file_ = nullptr;
    errno = 0;
    const bool flushed = std::fflush(f) == 0;
    const bool clean = std::ferror(f) == 0;
    const int savedErrno = errno;
    const bool closed = std::fclose(f) == 0;
    if (!flushed || !clean || !closed) {
        if (savedErrno != 0) errno = savedErrno;
        fail("writing");
    }
}

void OutputFile::backUp() {
    std::error_code ec;
    const fs::file_status st = fs::symlink_status(path_, ec);
    // A directory now in the target's place is not moved: replacing it fails, and all is undone.
    if (temporary_.empty() || !fs::exists(st) || fs::is_directory(st)) return;
    const std::string backup = temporaryBeside(path_, "backup");
    fs::rename(path_, backup, ec);
    if (ec) throw CliError(kExitUnwritableOutput, "keeping the previous " + what_ + " '" + target_ + "' failed (" + ec.message() + ")");
    backup_ = backup;
}

void OutputFile::replace() {
    if (temporary_.empty()) {
        committed_ = true;
        return;
    }
    std::error_code ec;
    fs::rename(temporary_, path_, ec);
    if (ec) throw CliError(kExitUnwritableOutput, "replacing the " + what_ + " '" + target_ + "' failed (" + ec.message() + ")");
    committed_ = true;
}

void OutputFile::undo() noexcept {
    std::error_code ec;
    if (committed_ && !temporary_.empty()) {
        // The new file is in the target's place: back to the temporary name, removed below.
        fs::rename(path_, temporary_, ec);
        committed_ = false;
    }
    if (!backup_.empty()) {
        fs::rename(backup_, path_, ec);
        backup_.clear();
    }
    if (!temporary_.empty()) fs::remove(temporary_, ec);
}

void OutputFile::dropBackup() noexcept {
    std::error_code ec;
    if (!backup_.empty()) fs::remove(backup_, ec);
    backup_.clear();
}

void commitOutputs(std::initializer_list<OutputFile*> outputs) {
    try {
        for (OutputFile* o : outputs) o->backUp();
        for (OutputFile* o : outputs) o->replace();
    } catch (...) {
        for (OutputFile* o : outputs) o->undo();
        throw;
    }
    for (OutputFile* o : outputs) o->dropBackup();
}

}  // namespace acfx::atype_cli
