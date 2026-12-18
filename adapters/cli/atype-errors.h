// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// atype-errors.h: the atype CLI's errors and exit codes (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10, "Errors").
//
// Models: one exception type carrying a descriptive message and the exit code of its kind:
//   0  success (and --help);
//   1  an internal error (a broken invariant, never expected);
//   2  the command line (unknown command or option, a missing or bad value, a value outside the
//      parameter table's range, a repeated option, an output naming the input);
//   3  the input cannot be read (missing, not a RIFF WAV, truncated);
//   4  the input is not supported (sample format, channel count, sample rate, a NaN or infinite
//      float sample);
//   5  an output cannot be written (the audio or the metadata);
//   6  the engine failed during the run (design §8: the failed channel's wet output was silenced to
//      the end of its block and the engine restored): the output and the metadata are written and
//      kept, and the failure is reported on stderr and in the metadata (operator, 2026-12-18);
//   7  the output is not supported: its audio would exceed what a RIFF WAV can hold (4 GiB; RF64
//      is not written).
// Omits: printing (atype-main.cpp).

#include <stdexcept>
#include <string>

namespace acfx::atype_cli {

enum ExitCode : int {
    kExitSuccess = 0,
    kExitInternal = 1,
    kExitUsage = 2,
    kExitUnreadableInput = 3,
    kExitUnsupportedInput = 4,
    kExitUnwritableOutput = 5,
    kExitEngineFailure = 6,
    kExitUnsupportedOutput = 7,
};

class CliError : public std::runtime_error {
public:
    CliError(ExitCode code, const std::string& message) : std::runtime_error(message), code_(code) {}
    ExitCode code() const noexcept { return code_; }

private:
    ExitCode code_;
};

}  // namespace acfx::atype_cli
