// SPDX-License-Identifier: GPL-3.0-or-later
// atype-command-line.cpp: the atype CLI's command line, mapped through the effect's parameter table
// (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.1, §9, §10). See
// atype-command-line.h.

#include "atype-command-line.h"

#include "atype-errors.h"

#include "effects/a-type-encoder/a-type-encoder-parameters.h"
#include "effects/a-type-encoder/a-type-encoder-presets.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <sstream>

namespace acfx::atype_cli {
namespace {

namespace effect = a_type_encoder_effect;

// A flag that sets one continuous row of the parameter table.
struct ParameterFlag {
    const char* flag;
    std::size_t param;
};
constexpr std::array<ParameterFlag, 5> kParameterFlags{{
    {"--input-gain", kATypeInput},
    {"--output-gain", kATypeOutput},
    {"--reference", kATypeReference},
    {"--amount", kATypeAmount},
    {"--timing", kATypeTiming},
}};

[[noreturn]] void usageError(const std::string& message) {
    throw CliError(kExitUsage, message);
}

std::string plain(float v) {
    std::ostringstream s;
    s << v;
    return s.str();
}

const char* unitSuffix(ParamUnit u) {
    switch (u) {
        case ParamUnit::decibels: return " dB";
        case ParamUnit::percent: return " %";
        case ParamUnit::ratio: return " x";
        case ParamUnit::hz: return " Hz";
        case ParamUnit::seconds: return " s";
        case ParamUnit::none: return "";
    }
    return "";
}

// A plain decimal number, the whole string: an optional sign, digits with an optional fraction
// (or a fraction alone), an optional exponent. No whitespace, hexadecimal, infinity or NaN (review
// M4). A magnitude beyond the largest double is ±infinity (out of every range); one below the
// smallest double is 0.
double number(const std::string& flag, const std::string& text) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    std::size_t i = 0;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) ++i;
    std::size_t digits = 0;
    while (i < text.size() && digit(text[i])) ++i, ++digits;
    if (i < text.size() && text[i] == '.') {
        ++i;
        while (i < text.size() && digit(text[i])) ++i, ++digits;
    }
    bool ok = digits > 0;
    if (ok && i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
        ++i;
        if (i < text.size() && (text[i] == '+' || text[i] == '-')) ++i;
        std::size_t exponent = 0;
        while (i < text.size() && digit(text[i])) ++i, ++exponent;
        ok = exponent > 0;
    }
    if (!ok || i != text.size()) usageError(flag + ": '" + text + "' is not a number");
    const double v = std::strtod(text.c_str(), nullptr);
    return v == 0.0 ? 0.0 : v;  // no negative zero
}

// A value for one row: inside the table's range, or an error naming the row and its range.
float rowValue(const std::string& flag, std::size_t param, const std::string& text) {
    const ParameterDescriptor& d = kATypeEncoderParams[param];
    const double v = number(flag, text);
    if (v < static_cast<double>(d.min) || v > static_cast<double>(d.max)) {
        usageError(flag + ": " + text + " is outside the parameter table's range for " + std::string(d.name) + ", " +
                   plain(d.min) + " to " + plain(d.max) + unitSuffix(d.unit));
    }
    return static_cast<float>(v);
}

// A discrete row's plain value for one of its labels (the table's own).
float labelValue(std::size_t param, std::string_view label) {
    const ParameterDescriptor& d = kATypeEncoderParams[param];
    for (std::size_t i = 0; i < d.choices.size(); ++i)
        if (d.choices[i] == label) return static_cast<float>(i);
    throw CliError(kExitInternal, "the parameter table's " + std::string(d.name) + " has no label '" + std::string(label) + "'");
}

// A band number 1 to 4.
int bandNumber(const std::string& flag, const std::string& text) {
    if (text.empty()) usageError(flag + ": an empty band number");
    for (char c : text)
        if (c < '0' || c > '9') usageError(flag + ": '" + text + "' is not a band number (1 to 4)");
    if (text.size() > 1 || text[0] < '1' || text[0] > '4') usageError(flag + ": band " + text + " is outside 1 to 4");
    return text[0] - '0';
}

std::array<bool, 4> bandSet(const std::string& text) {
    std::array<bool, 4> on{};
    if (text == "none") return on;
    std::set<int> seen;
    std::size_t start = 0;
    while (true) {
        const std::size_t comma = text.find(',', start);
        const std::string item = text.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        if (item.empty()) usageError("--bands: an empty band in '" + text + "' (give band numbers 1 to 4, or none)");
        const int b = bandNumber("--bands", item);
        if (!seen.insert(b).second) usageError("--bands: band " + item + " is given more than once");
        on[static_cast<std::size_t>(b - 1)] = true;
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return on;
}

std::size_t presetIndex(const std::string& name) {
    std::string names;
    for (std::size_t i = 0; i < effect::kPresets.size(); ++i) {
        if (effect::kPresets[i].id == name) return i;
        names += (i ? ", " : "") + std::string(effect::kPresets[i].id);
    }
    usageError("--preset: unknown preset '" + name + "' (" + names + ")");
}

// Whether two paths name one file, so one would overwrite the other: the same path once resolved,
// or (both existing) the same file under two names, a hard link (review I3). A device such as
// /dev/null, a pipe or a socket is never "the same file": it may take both outputs (re-review
// minor 5); what may be written to it is decided when it is opened (atype-output-file.h).
bool sameFile(const std::string& a, const std::string& b) {
    std::error_code ea, eb, ee;
    for (const std::string& p : {a, b}) {
        const std::filesystem::file_status st = std::filesystem::status(p, ee);
        if (std::filesystem::exists(st) && !std::filesystem::is_regular_file(st) && !std::filesystem::is_directory(st)) return false;
    }
    const std::filesystem::path pa = std::filesystem::weakly_canonical(a, ea), pb = std::filesystem::weakly_canonical(b, eb);
    if (!ea && !eb && pa == pb) return true;
    return std::filesystem::exists(a, ee) && std::filesystem::exists(b, ee) && std::filesystem::equivalent(a, b, ee) && !ee;
}

EncodeOptions parseEncode(const std::vector<std::string>& args, std::size_t first, bool& help) {
    EncodeOptions o;
    std::vector<std::string> files;
    std::array<std::optional<float>, kATypeParamCount> set{};
    std::set<std::string> seen;
    auto once = [&seen](const std::string& flag) {
        if (!seen.insert(flag).second) usageError(flag + " is given more than once");
    };
    for (std::size_t i = first; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a.rfind("--", 0) != 0) {
            files.push_back(a);
            continue;
        }
        if (a == "--help") {
            help = true;
            return o;
        }
        if (a == "--link") {
            once(a);
            set[kATypeStereoLink] = labelValue(kATypeStereoLink, "linked");
            continue;
        }
        static const std::set<std::string> kValued{"--preset", "--bands", "--band-gain", "--engine-path", "--format", "--metadata",
                                                   "--input-gain", "--output-gain", "--reference", "--amount", "--timing"};
        if (kValued.count(a) == 0) usageError("unknown option '" + a + "'");
        if (i + 1 >= args.size()) usageError(a + " needs a value");
        // A value is never another option (review M3): `--metadata --link` is a missing value.
        if (args[i + 1].rfind("--", 0) == 0) usageError(a + " needs a value, not the option '" + args[i + 1] + "'");
        const std::string& v = args[++i];
        if (a == "--band-gain") {
            const std::size_t eq = v.find('=');
            if (eq == std::string::npos) usageError("--band-gain: '" + v + "' is not of the form n=dB (n a band, 1 to 4)");
            const int b = bandNumber("--band-gain", v.substr(0, eq));
            once("--band-gain for band " + std::to_string(b));
            const std::size_t param = kATypeBand1Gain + static_cast<std::size_t>(b - 1);
            set[param] = rowValue("--band-gain", param, v.substr(eq + 1));
            continue;
        }
        once(a);
        bool handled = false;
        for (const ParameterFlag& f : kParameterFlags) {
            if (a == f.flag) {
                set[f.param] = rowValue(a, f.param, v);
                handled = true;
            }
        }
        if (handled) continue;
        if (a == "--preset") {
            o.preset = presetIndex(v);
        } else if (a == "--bands") {
            const std::array<bool, 4> on = bandSet(v);
            for (std::size_t b = 0; b < 4; ++b) set[kATypeBand1 + b] = labelValue(kATypeBand1 + b, on[b] ? "on" : "off");
        } else if (a == "--engine-path") {
            if (v == "automatic") {
                o.enginePath = ATypeEncoderEffect::EnginePath::automatic;
            } else if (v == "scalar") {
                o.enginePath = ATypeEncoderEffect::EnginePath::scalar;
            } else {
                usageError("--engine-path: unknown path '" + v + "' (automatic, scalar)");
            }
        } else if (a == "--format") {
            o.outputFormat = sampleFormatFromName(v);
            if (!o.outputFormat) usageError("--format: unknown format '" + v + "' (" + sampleFormatNames() + ")");
        } else if (a == "--metadata") {
            o.metadataPath = v;
        }
    }
    if (files.size() < 2) usageError("encode needs an input and an output WAV file");
    if (files.size() > 2) usageError("unexpected argument '" + files[2] + "' (encode takes one input and one output file)");
    o.inputPath = files[0];
    o.outputPath = files[1];
    if (sameFile(o.inputPath, o.outputPath)) usageError("the output file '" + o.outputPath + "' is the input file");
    if (o.metadataPath && (sameFile(*o.metadataPath, o.outputPath) || sameFile(*o.metadataPath, o.inputPath)))
        usageError("--metadata: '" + *o.metadataPath + "' is the input or the output file");
    // --preset sets every parameter but Bypass, which keeps its base value, the default (presets
    // leave Bypass alone, operator 2026-12-18; atype has no --bypass).
    o.values = o.preset ? effect::presetValues(effect::kPresets[*o.preset], effect::defaultValues()) : effect::defaultValues();
    for (std::size_t p = 0; p < set.size(); ++p)
        if (set[p]) o.values[p] = *set[p];
    return o;
}

}  // namespace

CommandLine parseCommandLine(const std::vector<std::string>& args) {
    CommandLine c;
    if (args.empty()) usageError("no command (atype encode in.wav out.wav [options]; atype --help for the options)");
    if (args[0] == "--help" || args[0] == "-h") {
        c.help = true;
        return c;
    }
    if (args[0] != "encode") usageError("unknown command '" + args[0] + "' (the command is encode)");
    c.encode = parseEncode(args, 1, c.help);
    return c;
}

const char* enginePathName(ATypeEncoderEffect::EnginePath path) noexcept {
    switch (path) {
        case ATypeEncoderEffect::EnginePath::automatic: return "automatic";
        case ATypeEncoderEffect::EnginePath::scalar: return "scalar";
        case ATypeEncoderEffect::EnginePath::vector: return "vector";
    }
    return "?";
}

std::string usageText() {
    std::ostringstream s;
    s << "atype: the acfx A-type encoder, offline\n\n"
      << "usage: atype encode in.wav out.wav [options]\n"
      << "       atype --help\n\n"
      << "options (ranges and defaults are the effect's parameter table):\n";
    std::string presets;
    for (std::size_t i = 0; i < effect::kPresets.size(); ++i)
        presets += (i ? "|" : "") + std::string(effect::kPresets[i].id);
    s << "  --preset " << presets << "\n"
      << "                     every parameter from the preset (default: the table's defaults, which are\n"
      << "                     " << effect::kPresets[effect::kDefaultPreset].label << "); other options apply after it\n"
      << "  --bands 3,4|none   the bands switched on (1 to 4); the rest off\n";
    for (const ParameterFlag& f : kParameterFlags) {
        const ParameterDescriptor& d = kATypeEncoderParams[f.param];
        const std::string label = std::string(f.flag) + " v";
        s << "  " << label << std::string(label.size() < 19 ? 19 - label.size() : 1, ' ') << d.name << ", " << plain(d.min) << " to "
          << plain(d.max) << unitSuffix(d.unit) << " (default " << plain(d.defaultValue) << ")\n";
    }
    const ParameterDescriptor& g = kATypeEncoderParams[kATypeBand1Gain];
    s << "  --band-gain n=dB   band n's correction gain, " << plain(g.min) << " to " << plain(g.max) << unitSuffix(g.unit)
      << " (default " << plain(g.defaultValue) << "); repeat per band\n"
      << "  --link             Stereo link: linked (default independent)\n"
      << "  --engine-path automatic|scalar\n"
      << "                     the engine path (automatic: AVX2 where the CPU has it)\n"
      << "  --format pcm16|pcm24|pcm32|float32\n"
      << "                     the output's sample format (default: the input's)\n"
      << "  --metadata out.json\n"
      << "                     the configuration, reference status, real-time status, counters and\n"
      << "                     build stamps, as JSON\n\n"
      << "input: RIFF WAV, mono or stereo, 16-, 24- or 32-bit integer PCM or 32-bit float, at";
    const char* sep = " ";
    for (double r : ATypeEncoderEffect::kSupportedRatesHz) {
        s << sep << static_cast<long>(r);
        sep = ", ";
    }
    s << " Hz.\n"
      << "exit codes: 0 success; 1 internal error; 2 command line; 3 unreadable input; 4 unsupported\n"
      << "input; 5 unwritable output; 6 the engine failed (output kept, see the metadata); 7 output too\n"
      << "large for a RIFF WAV (4 GiB).\n";
    return s.str();
}

}  // namespace acfx::atype_cli
