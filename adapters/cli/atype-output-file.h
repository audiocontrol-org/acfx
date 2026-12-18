// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// atype-output-file.h: one file the atype CLI writes, committed only when the run succeeds (core
// effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; Task 8
// review C1, I1).
//
// Models:
//   - a target that is a directory is refused (CliError kExitUnwritableOutput), as is an existing
//     regular file that is not writable: neither is touched;
//   - a target that does not exist, or is a writable regular file, is written through a new
//     temporary file beside it (".<name>.atype-tmp-<pid>-<n>", created exclusively, with an
//     existing target's permissions), renamed over the target by commitOutputs() (below); if the
//     run fails, the temporary file is removed and the target is left as it was;
//   - an existing target that is neither a directory nor a regular file (a device such as /dev/null
//     or /dev/full, a pipe) is written in place, since it cannot be replaced by a rename; nothing
//     is removed if the run fails. For Access::seekable (the audio), one that cannot be seeked in
//     (a FIFO or a socket, never opened, or a device whose seek fails, such as a terminal) is
//     refused (kExitUnwritableOutput) before anything is encoded or written (re-review minor 6);
//   - a target that is a symbolic link is written through it: the file it names is the target
//     above (replaced by a temporary file beside it), and the link itself is kept; a link to a
//     file that does not exist is refused (kExitUnwritableOutput) and left alone (re-review minor 1);
//   - SIGINT and SIGTERM remove the temporary files being written (unlink only, async-signal-safe)
//     and then end the process by the same signal (re-review minor 4). SIGKILL cannot be caught:
//     it leaves them (".<name>.atype-tmp-<pid>-<n>" beside the target), as does a signal during
//     commitOutputs, which may leave a backup;
//   - close() flushes and closes the stream and checks every step (fflush, ferror, fclose): a
//     failed write is an error (kExitUnwritableOutput), never a silent short file.
// Consequences of the rename (re-review minor 7): the target's directory must be writable (a
// writable file in a read-only directory is refused: its temporary file cannot be created); the
// new file gets the old one's permission bits, but not its owner and group, ACLs or extended
// attributes, and other hard links to the old file keep the old contents.
// Omits: what is written (atype-wav-file.h, atype-metadata.h).

#include <cstdio>
#include <initializer_list>
#include <string>

namespace acfx::atype_cli {

class OutputFile {
public:
    // Whether the writer must seek back in the file (the WAV writer finishes its header so) or
    // writes it once, in order (the metadata).
    enum class Access { seekable, sequential };
    // `what` names the file in messages ("output", "metadata file").
    OutputFile(const std::string& target, const std::string& what, Access access);
    // Removes the temporary file unless committed.
    ~OutputFile();
    OutputFile(const OutputFile&) = delete;
    OutputFile& operator=(const OutputFile&) = delete;

    std::FILE* file() const noexcept { return file_; }
    const std::string& target() const noexcept { return target_; }
    // The regular (temporary) file the data goes to, whose size can be checked; empty when the
    // target is written in place (a device).
    const std::string& regularFile() const noexcept { return temporary_; }
    // Flushes and closes, checking each step. Throws CliError.
    void close();

private:
    friend void commitOutputs(std::initializer_list<OutputFile*> outputs);
    // commitOutputs' steps: an existing target renamed to a backup beside it; the temporary file
    // renamed over the target; the target put back as it was (the backup restored, or a new
    // target removed); the backup removed once every output is committed.
    void backUp();
    void replace();
    void undo() noexcept;
    void dropBackup() noexcept;

    [[noreturn]] void fail(const std::string& doing) const;

    // target_ as given (for messages); path_ the file written: the target, or the file its
    // symbolic link names.
    std::string target_, what_, path_, temporary_, backup_;
    std::FILE* file_ = nullptr;
    bool committed_ = false;
    int signalSlot_ = -1;  // the temporary file's slot for the SIGINT/SIGTERM handler
};

// Commits the closed outputs together (re-review minor 3): each existing target is kept as a backup
// beside it until every temporary file has replaced its target; then the backups are removed. If
// any step fails, every target is put back as it was and CliError (kExitUnwritableOutput) is
// thrown. Outputs written in place (devices) need nothing. A process killed between the first
// rename and the last can leave a backup (".<name>.atype-backup-<pid>-<n>") holding the previous
// file.
void commitOutputs(std::initializer_list<OutputFile*> outputs);

}  // namespace acfx::atype_cli
