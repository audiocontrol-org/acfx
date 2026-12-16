#pragma once
// Scratch: inputs (the fixture's burst set, the stress set), timing, and the comparison with the lab.
#include "labs/a-type-encoder/band-compressor.h"
#include "labs/a-type-encoder/detector-circuit.h"
#include "support/a-type-encoder-json.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace proto {
namespace js = acfx::test_support::json;

struct Input { std::string name; int band; double rate; std::vector<double> x; };

inline double peakOf(double dbv) { return std::sqrt(2.0) * std::pow(10.0, dbv / 20.0); }

inline std::vector<Input> burstSet(const std::string& fixture) {
    const js::Document doc = js::loadFile(fixture);
    const js::Document& traces = js::asArray(js::member(js::member(doc, "bursts", "f"), "traces", "b"), "t");
    std::vector<Input> out;
    for (std::size_t t = 0; t < traces.size(); ++t) {
        char name[64];
        std::snprintf(name, sizeof name, "burst b%d %+.1f", int(js::integerMember(traces[t], "band", "t")),
                      js::doubleMember(traces[t], "levelDbv", "t"));
        out.push_back({name, int(js::integerMember(traces[t], "band", "t")), 48000.0,
                       js::asDoubleArray(js::member(traces[t], "x", "t"), "x")});
    }
    return out;
}

// rate-scaled: the same durations (30 ms on/off; 0.25 s halves for the step)
inline std::vector<Input> stressSet(double rate) {
    std::vector<Input> out;
    const double pi = 3.14159265358979323846;
    for (int band = 1; band <= 4; ++band) {
        for (double f : {5000.0, 15000.0}) {
            const std::size_t on = std::size_t(0.03 * rate);
            std::vector<double> x(2 * on, 0.0);
            for (std::size_t n = 0; n < on; ++n) x[n] = peakOf(9.5) * std::sin(2 * pi * f * n / rate);
            out.push_back({"stress b" + std::to_string(band) + " +9.5 " + std::to_string(int(f)) + "Hz", band, rate, x});
        }
        const std::size_t half = std::size_t(0.25 * rate);
        std::vector<double> x(2 * half);
        for (std::size_t n = 0; n < 2 * half; ++n) x[n] = peakOf(n < half ? -50.0 : 9.5) * std::sin(2 * pi * 1000.0 * n / rate);
        out.push_back({"stress b" + std::to_string(band) + " -50->+9.5 step", band, rate, x});
    }
    return out;
}

struct Run {
    std::vector<double> y, vc;
    double seconds = 0, worst = 0;
    bool ok = true;
};

template <class Comp, class Prep>
Run runOne(const Input& in, Prep prep) {
    Comp c;
    prep(c, in);
    Run r;
    r.y.resize(in.x.size());
    r.vc.resize(in.x.size());
    for (std::size_t n = 0; n < in.x.size(); ++n) {
        const auto t0 = std::chrono::steady_clock::now();
        r.y[n] = c.step(in.x[n]);
        const auto t1 = std::chrono::steady_clock::now();
        const double s = std::chrono::duration<double>(t1 - t0).count();
        r.seconds += s;
        r.worst = std::max(r.worst, s);
        r.vc[n] = c.controlVolts();
        if (!std::isfinite(r.y[n])) { r.ok = false; break; }
    }
    return r;
}

struct Diff { double eps = 0, dvc = 0; };
inline Diff compare(const Run& ref, const Run& got) {
    Diff d;
    double peak = 0;
    for (double v : ref.y) peak = std::max(peak, std::fabs(v));
    for (std::size_t n = 0; n < ref.y.size() && n < got.y.size(); ++n) {
        const double e = std::fabs(got.y[n] - ref.y[n]);
        d.eps = std::max(d.eps, std::isnan(e) ? INFINITY : e / peak);
        const double v = std::fabs(got.vc[n] - ref.vc[n]);
        d.dvc = std::max(d.dvc, std::isnan(v) ? INFINITY : v);
    }
    return d;
}
inline double epsDb(double e) { return 20.0 * std::log10(1.0 + e); }
inline double epsDeg(double e) { return std::asin(std::min(1.0, e)) * 180.0 / 3.14159265358979323846; }
}  // namespace proto
