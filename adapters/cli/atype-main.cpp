// atype-main.cpp: the atype CLI's entry point (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10). Parses the command
// line, runs the encode, prints a one-line summary on stdout (and, on stderr, any engine failure the
// effect recorded: the failed channel's wet output was silenced for the rest of its block, design
// §8, and the run exits 6 with its output kept), and maps every error to its message ("atype: ...", on stderr) and exit code (atype-errors.h).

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
