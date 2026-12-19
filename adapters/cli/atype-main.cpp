// SPDX-License-Identifier: GPL-3.0-or-later
// atype-main.cpp: the atype CLI's entry point (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10). Parses the command
// line, runs the encode, prints a one-line summary on stdout (and, on stderr, any engine failure the
// effect recorded: the failed channel's wet output was silenced for the rest of its block, design
// §8, and the run exits 6 with its output kept), and maps every error to its message ("atype: ...", on stderr) and exit code (atype-errors.h).
//
// How the outputs are written (atype-output-file.h; Task 8 reviews C1 and re-review minors 1, 3, 4,
// 5, 6, 7), which differs from writing a file in place:
//   - each output is written to a temporary file beside it and renamed over it only when the whole
//     run has succeeded; the audio and the metadata are committed together (if either cannot
//     replace its target, both are put back). A failed or interrupted (SIGINT, SIGTERM) run leaves
//     every existing file as it was; SIGKILL can leave a ".<name>.atype-tmp-<pid>-<n>" file;
//   - so the output's directory must be writable: a writable file in a read-only directory is
//     refused (exit 5), as is a file that is not writable, or a directory;
//   - the replaced file is a new file: it keeps the old one's permission bits (copied), but not its
//     owner and group (it belongs to the user running atype), ACLs or extended attributes, and
//     other hard links to the old file keep the old contents;
//   - an output that is a symbolic link is written through it (the file it names is replaced, the
//     link kept); a link to a file that does not exist is refused (exit 5);
//   - a device (/dev/null, which may take both outputs) is written in place; an audio output that
//     cannot be seeked in (a FIFO, a socket, a terminal) is refused before encoding (exit 5).

#include "atype-command-line.h"
#include "atype-encode.h"
#include "atype-errors.h"

#include <cmath>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

namespace {

using namespace acfx::atype_cli;

void printSummary(const EncodeReport& r) {
    const auto& s = r.status;
    std::string realtime = s.realtime == acfx::a_type_encoder_effect::RealtimeWarning::within    ? "within"
                           : s.realtime == acfx::a_type_encoder_effect::RealtimeWarning::warning ? "warning"
                                                                                                  : "unmeasured";
    std::printf("atype: encoded '%s' to '%s': %u Hz, %d channel%s, %llu frames, %s to %s; reference %s; real time %s\n",
                r.options.inputPath.c_str(), r.options.outputPath.c_str(), r.sampleRate, r.channels, r.channels == 1 ? "" : "s",
                static_cast<unsigned long long>(r.frames), sampleFormatName(r.inputFormat), sampleFormatName(r.outputFormat),
                s.reference ? "yes" : "no", realtime.c_str());
    if (r.clippedSamples > 0)
        std::fprintf(stderr, "atype: %lld samples clipped in the %s output\n", static_cast<long long>(r.clippedSamples),
                     sampleFormatName(r.outputFormat));
    if (s.failures > 0)
        std::fprintf(stderr,
                     "atype: the engine failed %lld time%s (first: channel %d, %s); each failed block's rest was silenced on that "
                     "channel and the engine restored; the output and metadata are kept (exit 6)\n",
                     static_cast<long long>(s.failures), s.failures == 1 ? "" : "s", s.failedChannel,
                     acfx::a_type_encoder::solveFailureName(s.failure.failure));
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const CommandLine c = parseCommandLine(std::vector<std::string>(argv + 1, argv + argc));
        if (c.help) {
            std::fputs(usageText().c_str(), stdout);
            return kExitSuccess;
        }
        const EncodeReport report = runEncode(c.encode);
        printSummary(report);
        // The output and metadata are kept; the run is still not a success (operator, 2026-12-18).
        return report.status.failures > 0 ? kExitEngineFailure : kExitSuccess;
    } catch (const CliError& e) {
        std::fprintf(stderr, "atype: %s\n", e.what());
        if (e.code() == kExitUsage) std::fputs("atype: run 'atype --help' for the usage\n", stderr);
        return e.code();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "atype: internal error: %s\n", e.what());
        return kExitInternal;
    }
}
