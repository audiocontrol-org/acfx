// SPDX-License-Identifier: GPL-3.0-or-later
// atype-metadata.cpp: the atype CLI's metadata JSON (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10). See atype-metadata.h.

#include "atype-metadata.h"

#include "atype-provenance.h"

#include "effects/a-type-encoder/a-type-encoder-parameters.h"
#include "effects/a-type-encoder/a-type-encoder-presets.h"
#include "primitives/a-type-encoder/a-type-encoder-ceilings.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace acfx::atype_cli {
namespace {

namespace effect = a_type_encoder_effect;
namespace gen = a_type_encoder::generated;

// A small JSON writer: objects and arrays, commas and two-space indentation.
class Json {
public:
    std::string text;

    void beginObject(std::string_view key = {}) { open(key, '{'); }
    void endObject() { close('}'); }
    void beginArray(std::string_view key = {}) { open(key, '['); }
    void endArray() { close(']'); }
    void string(std::string_view key, std::string_view v) { item(key, quoted(v)); }
    void number(std::string_view key, double v) { item(key, numberText(v)); }
    // A float as the shortest text that reads back as the same float (review M10).
    void number(std::string_view key, float v) { item(key, floatText(v)); }
    void integer(std::string_view key, long long v) { item(key, std::to_string(v)); }
    void boolean(std::string_view key, bool v) { item(key, v ? "true" : "false"); }
    void null(std::string_view key) { item(key, "null"); }

private:
    int depth_ = 0;
    bool first_ = true;

    // The length of the well-formed UTF-8 sequence at s[i] (RFC 3629: no overlong forms, no
    // surrogates, nothing above U+10FFFF), or 0 when it is not one.
    static std::size_t utf8Sequence(std::string_view s, std::size_t i) {
        const auto byte = [&](std::size_t k) { return static_cast<unsigned char>(s[k]); };
        const unsigned char c = byte(i);
        std::size_t n = 0;
        unsigned char lo = 0x80, hi = 0xBF;  // the second byte's range
        if (c >= 0xC2 && c <= 0xDF) {
            n = 2;
        } else if (c >= 0xE0 && c <= 0xEF) {
            n = 3;
            if (c == 0xE0) lo = 0xA0;
            if (c == 0xED) hi = 0x9F;
        } else if (c >= 0xF0 && c <= 0xF4) {
            n = 4;
            if (c == 0xF0) lo = 0x90;
            if (c == 0xF4) hi = 0x8F;
        } else {
            return 0;
        }
        if (i + n > s.size() || byte(i + 1) < lo || byte(i + 1) > hi) return 0;
        for (std::size_t k = 2; k < n; ++k)
            if (byte(i + k) < 0x80 || byte(i + k) > 0xBF) return 0;
        return n;
    }
    // A JSON string: escapes for quotes, backslashes and control characters; each byte that is not
    // part of well-formed UTF-8 becomes U+FFFD, so the document stays valid (review M1).
    static std::string quoted(std::string_view s) {
        std::string q = "\"";
        for (std::size_t i = 0; i < s.size();) {
            const char c = s[i];
            const auto u = static_cast<unsigned char>(c);
            if (u >= 0x80) {
                const std::size_t n = utf8Sequence(s, i);
                if (n == 0) {
                    q += "\xef\xbf\xbd";
                    ++i;
                } else {
                    q.append(s.substr(i, n));
                    i += n;
                }
                continue;
            }
            ++i;
            switch (c) {
                case '"': q += "\\\""; break;
                case '\\': q += "\\\\"; break;
                case '\n': q += "\\n"; break;
                case '\t': q += "\\t"; break;
                case '\r': q += "\\r"; break;
                default:
                    if (u < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(u));
                        q += buf;
                    } else {
                        q += c;
                    }
            }
        }
        return q + "\"";
    }
    // The shortest text that reads back as the same double; null when not finite.
    static std::string numberText(double v) {
        if (!std::isfinite(v)) return "null";
        char buf[64];
        const auto r = std::to_chars(buf, buf + sizeof buf, v);
        return std::string(buf, r.ptr);
    }
    static std::string floatText(float v) {
        if (!std::isfinite(v)) return "null";
        char buf[64];
        const auto r = std::to_chars(buf, buf + sizeof buf, v);
        return std::string(buf, r.ptr);
    }
    void prefix(std::string_view key) {
        if (!first_) text += ",";
        if (depth_ > 0) text += "\n" + std::string(static_cast<std::size_t>(depth_) * 2, ' ');
        if (!key.empty()) text += quoted(key) + ": ";
        first_ = false;
    }
    void item(std::string_view key, const std::string& v) {
        prefix(key);
        text += v;
    }
    void open(std::string_view key, char c) {
        prefix(key);
        text += c;
        ++depth_;
        first_ = true;
    }
    void close(char c) {
        --depth_;
        if (!first_) text += "\n" + std::string(static_cast<std::size_t>(depth_) * 2, ' ');
        text += c;
        first_ = false;
    }
};

const char* unitName(ParamUnit u) {
    switch (u) {
        case ParamUnit::decibels: return "dB";
        case ParamUnit::percent: return "%";
        case ParamUnit::ratio: return "x";
        case ParamUnit::hz: return "Hz";
        case ParamUnit::seconds: return "s";
        case ParamUnit::none: return "";
    }
    return "";
}

const char* realtimeName(effect::RealtimeWarning w) {
    switch (w) {
        case effect::RealtimeWarning::within: return "within";
        case effect::RealtimeWarning::warning: return "warning";
        case effect::RealtimeWarning::unmeasured: return "unmeasured";
    }
    return "?";
}

// The class of a band combination, from the generated line configurations (record §5a).
const char* bandClassName(const std::array<bool, 4>& on) {
    for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
        bool same = true;
        for (std::size_t b = 0; b < 4; ++b) same = same && gen::kLineConfigurationBandsOn[c][b] == on[b];
        if (same) return gen::kLineConfigurationClasses[c] == gen::LineConfigurationClass::hardwareReference ? "hardware-reference" : "estimated";
    }
    return "unknown";
}

void configuration(Json& j, const EncodeReport& r) {
    j.beginObject("configuration");
    if (r.options.preset) {
        j.string("preset", effect::kPresets[*r.options.preset].id);
        j.string("presetLabel", effect::kPresets[*r.options.preset].label);
    } else {
        j.null("preset");
        j.null("presetLabel");
    }
    j.beginArray("parameters");
    for (std::size_t p = 0; p < kATypeEncoderParams.size(); ++p) {
        const ParameterDescriptor& d = kATypeEncoderParams[p];
        const float v = r.options.values[p];
        j.beginObject();
        j.integer("id", static_cast<long long>(d.id.value));
        j.string("name", d.name);
        j.number("value", v);
        j.string("unit", unitName(d.unit));
        if (d.kind == ParamKind::discrete) j.string("label", d.choices[static_cast<std::size_t>(v)]);
        j.endObject();
    }
    j.endArray();
    j.beginArray("bandsOn");
    for (bool on : r.configuration.bandsOn) j.boolean({}, on);
    j.endArray();
    j.string("bandClass", bandClassName(r.configuration.bandsOn));
    // The configuration the effect latched (its own record, review M7): gains as linear factors.
    const ATypeEncoderEffect::Configuration& c = r.configuration;
    j.beginObject("latched");
    j.beginArray("bandsOn");
    for (bool on : c.bandsOn) j.boolean({}, on);
    j.endArray();
    j.beginArray("bandGains");
    for (double g : c.bandGains) j.number({}, g);
    j.endArray();
    j.number("inputGain", c.inputGain);
    j.number("inputDb", c.inputDb);
    j.number("outputGain", c.outputGain);
    j.number("referenceDbfs", c.referenceDbfs);
    j.number("amount", c.amount);
    j.number("timing", c.timing);
    j.boolean("linked", c.linked);
    j.boolean("bypass", c.bypass);
    j.boolean("referencePositions", c.referencePositions);
    j.endObject();
    j.endObject();
}

void realtime(Json& j, const EncodeReport& r) {
    const ATypeEncoderEffect::Status& s = r.status;
    j.beginObject("realtime");
    j.string("status", realtimeName(s.realtime));
    j.number("fullScaleDbv", s.fullScaleDbv);
    j.string("ceiling", std::isnan(s.ceilingDbv) ? "unmeasured" : std::isinf(s.ceilingDbv) ? "at-or-below-floor" : "pinned");
    j.number("ceilingDbv", s.ceilingDbv);
    j.number("marginDb", effect::kRealtimeWarningMarginDb);
    j.integer("channels", r.channels);
    j.boolean("linked", r.configuration.linked && r.channels == 2);
    j.endObject();
}

void failures(Json& j, const EncodeReport& r) {
    const ATypeEncoderEffect::Status& s = r.status;
    j.beginObject("failures");
    j.boolean("failed", s.failed);
    if (s.failed) {
        j.beginObject("first");
        j.integer("channel", s.failedChannel);
        j.string("kind", a_type_encoder::solveFailureName(s.failure.failure));
        j.integer("band", s.failure.band);
        j.integer("sampleIndex", static_cast<long long>(s.failure.sampleIndex));
        j.endObject();
    } else {
        j.null("first");
    }
    j.integer("count", static_cast<long long>(s.failures));
    j.integer("resets", static_cast<long long>(s.resets));
    j.integer("rescues", static_cast<long long>(s.rescues));
    j.integer("channelMismatches", static_cast<long long>(s.channelMismatches));
    j.endObject();
}

void build(Json& j) {
    j.beginObject("build");
    const char* identity = a_type_encoder::thisBuild();
    if (identity != nullptr) {
        j.string("identity", identity);
    } else {
        j.null("identity");
    }
#ifdef ACFX_A_TYPE_ENCODER_MEASURED_FLAGS
    j.boolean("measuredFlags", true);
#else
    j.boolean("measuredFlags", false);
#endif
    j.string("gitCommit", build_provenance::kGitCommit);
    j.boolean("gitDirty", build_provenance::kGitDirty);
    j.string("compiler", build_provenance::kCompiler);
    j.string("buildType", build_provenance::kBuildType);
    j.string("drWav", drWavVersion());
    j.endObject();
}

}  // namespace

std::string metadataJson(const EncodeReport& r) {
    Json j;
    j.beginObject();
    j.string("tool", "atype");
#ifdef ACFX_ATYPE_TEST_FORCED_FAILURE
    // The test-only build (atype_forced_failure, solves capped so the engine fails) says so, so its
    // metadata is never mistaken for the shipping atype's (re-review minor 9).
    j.string("testBuild", "forced-failure");
#endif
    j.string("command", "encode");
    j.integer("blockSize", kBlockSize);
    j.number("sampleRateHz", static_cast<double>(r.sampleRate));
    j.beginObject("input");
    j.string("path", r.options.inputPath);
    j.string("format", sampleFormatName(r.inputFormat));
    j.integer("channels", r.channels);
    j.number("sampleRateHz", static_cast<double>(r.sampleRate));
    j.integer("frames", static_cast<long long>(r.frames));
    j.endObject();
    j.beginObject("output");
    j.string("path", r.options.outputPath);
    j.string("format", sampleFormatName(r.outputFormat));
    j.integer("clippedSamples", static_cast<long long>(r.clippedSamples));
    j.endObject();
    configuration(j, r);
    j.boolean("reference", r.status.reference);
    j.beginObject("enginePath");
    j.string("requested", enginePathName(r.options.enginePath));
    j.string("used", r.status.vectorPath ? "avx2" : "scalar");
    j.endObject();
    realtime(j, r);
    failures(j, r);
    build(j);
    j.endObject();
    return j.text + "\n";
}

}  // namespace acfx::atype_cli
