// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-reference-runs.h: the C++ lab driven with the reference fixture's inputs, trace by
// trace, each channel's lab and fixture series side by side with its approved tolerance (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 14 and its amendment).
//
// Models: the four kinds of fixture trace, run at the given solver settings:
//   - rests: each band's detector rest (splitter drive): the six node voltages, d0, iE0, iB0, Vbe0;
//   - replays (64 kHz): the detector driven with the trace's 1280-sample drive repeated for the
//     fixture's sample count, trial then accept per sample, recorded at the window and at the
//     strided samples (tp67, tp66, tp65, line);
//   - bursts (48 kHz): BandCompressor<DetectorCircuit<splitter>> driven with the trace's x, every
//     sample (y, the control voltage, tp67, tp66, tp65, line);
//   - the step (48 kHz, the stock encoder): pin 10 in; tp33, pin 8, pin 4 and the four control
//     voltages, every sample.
//   Each run REQUIREs the fixture's shape first (trace counts, lengths, each burst's band and level
//   once), so that a short or empty fixture cannot pass vacuously, and records whether the lab's
//   status stayed clear. The tolerances are support/a-type-encoder-reference.h's approved ones.
// Omits: the comparison itself (the tests: within tolerance, or bit for bit with WARM off).

#include "labs/a-type-encoder/band-compressor.h"
#include "labs/a-type-encoder/detector-circuit.h"
#include "primitives/a-type-encoder/detector-rest.h"
#include "labs/a-type-encoder/encoder.h"
#include "primitives/a-type-encoder/limiter-tables.h"
#include "support/a-type-encoder-reference.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace acfx::test_support::a_type_encoder_reference {

namespace lab = acfx::labs::a_type_encoder;

struct Channel {
    const char* name;
    std::vector<double> lab, fixture;
    std::vector<long> samples;
    double tolerance;
};

struct Trace {
    std::string name;
    std::vector<Channel> channels;
    bool statusOk;
};

// The lab's settings with WARM off: the reference's start for every trial.
inline lab::SolverTolerances warmOff(lab::SolverTolerances t) {
    t.warmStartLaterTrials = false;
    return t;
}

inline std::vector<Trace> restTraces(const js::Document& doc, const lab::SolverTolerances& tolerances) {
    const js::Document& rests = js::asArray(js::member(doc, "rests", "fixture"), "rests");
    REQUIRE(rests.size() == 4);
    std::vector<Trace> out;
    for (std::size_t i = 0; i < rests.size(); ++i) {
        const std::string ctx = "rests[" + std::to_string(i) + "]";
        const int band = static_cast<int>(js::integerMember(rests[i], "band", ctx));
        REQUIRE(band == static_cast<int>(i) + 1);
        const js::Document& volts = js::member(rests[i], "volts", ctx);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const lab::DetectorRest<lab::DriveNode::splitter> r = lab::solveDetectorRest<lab::DriveNode::splitter>(e, tolerances);
        const auto q = e.qn09.evaluate(r.vbe0);
        const double node = bandMinimum(band);  // every rest floor is 0 (Task 13)
        const auto one = [&](const char* name, double labValue, double fixtureValue, double tolerance) {
            return Channel{name, {labValue}, {fixtureValue}, {0}, tolerance};
        };
        out.push_back(Trace{"rest band " + std::to_string(band),
                            {one("anode1", r.anode1, js::doubleMember(volts, "anode1", ctx), node),
                             one("anode2", r.anode2, js::doubleMember(volts, "anode2", ctx), node),
                             one("tp67", r.tp67, js::doubleMember(volts, "tp67", ctx), node),
                             one("tp66", r.tp66, js::doubleMember(volts, "tp66", ctx), node),
                             one("tp65", r.tp65, js::doubleMember(volts, "tp65", ctx), node),
                             one("line", r.line, js::doubleMember(volts, "line", ctx), node),
                             one("d0", r.d0, js::doubleMember(rests[i], "d0", ctx), 2.0 * node),
                             one("iE0", r.iE0, js::doubleMember(rests[i], "iE0", ctx), node * q.gE),
                             one("iB0", r.iB0, js::doubleMember(rests[i], "iB0", ctx), node * q.gB),
                             one("vbe0", r.vbe0, js::doubleMember(rests[i], "vbe0", ctx), 2.0 * node)},
                            r.check.kclWithin});
    }
    return out;
}

inline std::vector<Trace> replayTraces(const js::Document& doc, const lab::SolverTolerances& tolerances) {
    const js::Document& replays = js::member(doc, "replays", "fixture");
    REQUIRE(js::doubleMember(replays, "sampleRateHz", "replays") == 64000.0);
    const long samples = static_cast<long>(js::integerMember(replays, "samples", "replays"));
    const long stride = static_cast<long>(js::integerMember(replays, "strideSamples", "replays"));
    const long firstStrided = static_cast<long>(js::integerMember(replays, "stridedFirstSample", "replays"));
    REQUIRE(samples == 128000);
    REQUIRE(stride == 128);
    REQUIRE(firstStrided == 127);
    const std::size_t stridedCount = static_cast<std::size_t>((samples - firstStrided + stride - 1) / stride);
    REQUIRE(stridedCount == 1000);
    const js::Document& traces = js::asArray(js::member(replays, "traces", "replays"), "replays.traces");
    REQUIRE(traces.size() == 16);
    const std::array<const char*, 4> names{"tp67", "tp66", "tp65", "line"};
    std::vector<Trace> out;
    for (std::size_t t = 0; t < traces.size(); ++t) {
        const std::string ctx = "replays.traces[" + std::to_string(t) + "]";
        const int band = static_cast<int>(js::integerMember(traces[t], "band", ctx));
        const long windowStart = static_cast<long>(js::integerMember(traces[t], "windowStart", ctx));
        REQUIRE(samples - windowStart == 2560);
        const js::Document& level = js::member(traces[t], "inputDbv", ctx);
        const ReplayFloor& floor = replayFloor(band, level);
        const std::vector<double> drive = js::asDoubleArray(js::member(traces[t], "drive", ctx), ctx + ".drive");
        REQUIRE(drive.size() == 1280);
        const js::Document& window = js::member(traces[t], "window", ctx);
        const js::Document& strided = js::member(traces[t], "strided", ctx);

        // Per channel: the window's samples, then the strided samples (some fall in both).
        std::array<Channel, 4> ch{};
        for (std::size_t c = 0; c < 4; ++c) {
            ch[c].name = names[c];
            ch[c].fixture = js::asDoubleArray(js::member(window, names[c], ctx), ctx + ".window");
            const std::vector<double> fs = js::asDoubleArray(js::member(strided, names[c], ctx), ctx + ".strided");
            REQUIRE(ch[c].fixture.size() == 2560);
            REQUIRE(fs.size() == stridedCount);
            ch[c].fixture.insert(ch[c].fixture.end(), fs.begin(), fs.end());
            ch[c].lab.assign(ch[c].fixture.size(), 0.0);
            ch[c].samples.assign(ch[c].fixture.size(), -1);
            ch[c].tolerance = approved(floor.channels[c], band);
        }
        lab::DetectorCircuit<lab::DriveNode::splitter> det;
        det.prepare(band, 64000.0, tolerances);
        std::size_t stridedSeen = 0;
        for (long n = 0; n < samples; ++n) {
            det.trial(drive[static_cast<std::size_t>(n) % drive.size()]);
            det.accept();
            const lab::DetectorSample& s = det.sample();
            const std::array<double, 4> v{s.tp67, s.tp66, s.tp65, s.line};
            std::vector<std::size_t> slots;
            if (n >= windowStart) slots.push_back(static_cast<std::size_t>(n - windowStart));
            if (n >= firstStrided && (n - firstStrided) % stride == 0) slots.push_back(2560 + stridedSeen++);
            for (std::size_t slot : slots) {
                for (std::size_t c = 0; c < 4; ++c) {
                    ch[c].lab[slot] = v[c];
                    ch[c].samples[slot] = n;
                }
            }
        }
        REQUIRE(stridedSeen == stridedCount);
        const std::string name =
            "replay band " + std::to_string(band) + " " +
            (level.is_null() ? std::string("zero signal") : std::to_string(static_cast<int>(js::asDouble(level, ctx))) + " dBV");
        out.push_back(Trace{name, {ch.begin(), ch.end()}, det.status().ok()});
    }
    return out;
}

inline std::vector<Trace> burstTraces(const js::Document& doc, const lab::LimiterTables& tables,
                                      const lab::SolverTolerances& tolerances) {
    const js::Document& bursts = js::member(doc, "bursts", "fixture");
    REQUIRE(js::doubleMember(bursts, "sampleRateHz", "bursts") == 48000.0);
    const std::size_t length = static_cast<std::size_t>(js::integerMember(bursts, "onSamples", "bursts") +
                                                        js::integerMember(bursts, "offSamples", "bursts"));
    REQUIRE(length == 2880);
    const js::Document& traces = js::asArray(js::member(bursts, "traces", "bursts"), "bursts.traces");
    REQUIRE(traces.size() == 24);
    const std::array<const char*, 6> names{"y", "controlVolts", "tp67", "tp66", "tp65", "line"};
    std::set<std::pair<int, double>> seen;
    std::vector<Trace> out;
    for (std::size_t t = 0; t < traces.size(); ++t) {
        const std::string ctx = "bursts.traces[" + std::to_string(t) + "]";
        const int band = static_cast<int>(js::integerMember(traces[t], "band", ctx));
        const double level = js::doubleMember(traces[t], "levelDbv", ctx);
        REQUIRE(seen.insert({band, level}).second);  // each band and level once
        const BurstFloor& floor = burstFloor(band, level);
        const std::vector<double> x = js::asDoubleArray(js::member(traces[t], "x", ctx), ctx + ".x");
        REQUIRE(x.size() == length);

        lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
        comp.prepare(band, 48000.0, tables, tolerances);
        std::array<Channel, 6> ch{};
        for (std::size_t c = 0; c < 6; ++c) {
            ch[c].name = names[c];
            ch[c].fixture = js::asDoubleArray(js::member(traces[t], names[c], ctx), ctx + "." + names[c]);
            REQUIRE(ch[c].fixture.size() == length);
            ch[c].tolerance = approved(floor.channels[c], band);
            ch[c].lab.reserve(length);
        }
        for (std::size_t n = 0; n < length; ++n) {
            const double y = comp.step(x[n]);
            const lab::DetectorSample& s = comp.lastSample();
            const std::array<double, 6> v{y, comp.controlVolts(), s.tp67, s.tp66, s.tp65, s.line};
            for (std::size_t c = 0; c < 6; ++c) {
                ch[c].lab.push_back(v[c]);
                ch[c].samples.push_back(static_cast<long>(n));
            }
        }
        char name[64];
        std::snprintf(name, sizeof name, "burst band %d %+.1f dBV", band, level);
        out.push_back(Trace{name, {ch.begin(), ch.end()}, comp.status().ok()});
    }
    REQUIRE(seen.size() == 24);
    return out;
}

inline Trace stepTrace(const js::Document& doc, const lab::LimiterTables& tables, const lab::SolverTolerances& tolerances) {
    const js::Document& step = js::member(doc, "step", "fixture");
    REQUIRE(js::doubleMember(step, "sampleRateHz", "step") == 48000.0);
    const js::Document& bandsOn = js::asArray(js::member(step, "bandsOn", "step"), "step.bandsOn");
    REQUIRE(bandsOn.size() == 4);
    std::array<bool, 4> on{};
    for (std::size_t b = 0; b < 4; ++b) {
        REQUIRE(bandsOn[b].is_boolean());
        on[b] = bandsOn[b].get<bool>();
        REQUIRE(on[b]);  // the stock encoder; a zero floor would need a band's minimum otherwise
    }
    const std::vector<double> pin10 = js::asDoubleArray(js::member(step, "pin10", "step"), "step.pin10");
    REQUIRE(pin10.size() == static_cast<std::size_t>(js::integerMember(step, "samples", "step")));
    REQUIRE(pin10.size() == 36000);
    const js::Document& control = js::asArray(js::member(step, "controlVolts", "step"), "step.controlVolts");
    REQUIRE(control.size() == 4);

    const std::array<const char*, 7> names{"tp33", "pin8", "pin4", "ctl1", "ctl2", "ctl3", "ctl4"};
    std::array<Channel, 7> ch{};
    for (std::size_t c = 0; c < 7; ++c) {
        ch[c].name = names[c];
        ch[c].fixture = c < 3 ? js::asDoubleArray(js::member(step, names[c], "step"), std::string("step.") + names[c])
                              : js::asDoubleArray(control[c - 3], "step.controlVolts[" + std::to_string(c - 3) + "]");
        REQUIRE(ch[c].fixture.size() == pin10.size());
        REQUIRE(kStepFloors[c] > 0.0);  // none of the step's floors is 0
        ch[c].tolerance = 10.0 * kStepFloors[c];
        ch[c].lab.reserve(pin10.size());
    }
    lab::Encoder enc;
    enc.prepare(48000.0, on, tables, tolerances);
    for (std::size_t n = 0; n < pin10.size(); ++n) {
        const lab::EncoderTaps taps = enc.processSample(pin10[n]);
        const std::array<double, 7> v{taps.tp33,           taps.pin8,           taps.pin4,          enc.controlVolts(1),
                                      enc.controlVolts(2), enc.controlVolts(3), enc.controlVolts(4)};
        for (std::size_t c = 0; c < 7; ++c) {
            ch[c].lab.push_back(v[c]);
            ch[c].samples.push_back(static_cast<long>(n));
        }
    }
    return Trace{"step", {ch.begin(), ch.end()}, enc.status().ok()};
}

// Every channel's worst difference printed against its approved tolerance, and checked.
inline void reportWithinTolerance(const Trace& t) {
    CAPTURE(t.name);
    CHECK(t.statusOk);
    for (const Channel& c : t.channels) report(t.name, c.name, worstOf(c.lab, c.fixture, c.samples), c.tolerance);
}

// Every sample bit for bit (the same 64 bits; −0 and +0 differ, two NaNs of one payload do not).
inline void checkBitIdentical(const Trace& t) {
    CAPTURE(t.name);
    CHECK(t.statusOk);
    for (const Channel& c : t.channels) {
        REQUIRE(!c.fixture.empty());
        REQUIRE(c.lab.size() == c.fixture.size());
        std::size_t differing = 0;
        long first = -1;
        for (std::size_t i = 0; i < c.lab.size(); ++i) {
            if (!bitEqual(c.lab[i], c.fixture[i])) {
                if (first < 0) first = c.samples[i];
                ++differing;
            }
        }
        if (differing != 0) {
            std::printf("  %-26s %-12s %zu of %zu samples differ, the first at sample %ld\n", t.name.c_str(), c.name,
                        differing, c.lab.size(), first);
        }
        CAPTURE(c.name);
        CAPTURE(first);
        CHECK(differing == 0);
    }
}

}  // namespace acfx::test_support::a_type_encoder_reference
