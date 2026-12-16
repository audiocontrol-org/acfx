#pragma once

// report-checks-settled.h: the C3, C4 and C6 checks built from the runs' results (host-side tool
// code, not core code). Included at the end of report-checks.h, whose header states the rules.
//
// Models: C3 gain and boost, C4 gain, each cell's note carrying the TypeScript baseline's
//   Catmull-Rom figure for the same 20 cycles (operator, 2026-12-16); an unsettled run is a
//   mismatch (plausibility-settled.ts settledCell: a boost takes its all-off run's settling when
//   that run is unsettled, else the variant's); C6 per rate as plausibility-c6.ts toCheck.
// Omits: the text (report-writer.h).
// Reference: tools/a-type-encoder-research/src/plausibility-settled.ts and plausibility-c6.ts.

#include "a-type-encoder-scoring/report-checks.h"

namespace acfx::tools::a_type_encoder_scoring {

namespace detail {

inline std::string catmullRomNote(double acfx, double fixture) {
    return "Catmull-Rom window (TypeScript baseline): " + fixed3(acfx) + " dB, error " + fixed3(acfx - fixture) + " dB";
}

inline CellCheck settledCell(const std::string& id, const SettledResult& run, double acfx, double catmullRom,
                             double fixture, std::optional<double> tol, bool above, const std::string& note) {
    const std::string cr = catmullRomNote(catmullRom, fixture);
    const std::string prefix = note.empty() ? "" : note + "; ";
    if (!run.level.settled) {
        return {id, acfx, fixture, std::nullopt, tol, above,
                prefix + "acfx run unsettled at " + shortNumber(run.level.stopSeconds) + " s (relative change " +
                    shortNumber(run.level.relativeChange) + "): a mismatch; " + cr};
    }
    return {id, acfx, fixture, acfx - fixture, tol, above, prefix + cr};
}

}  // namespace detail

inline std::vector<CurveCheck> checkC3(const ScoringInputs& in) {
    const detail::ResultIndex idx(in);
    const Fixture& f = in.fixtures.c3;
    if (f.tolerances.empty()) throw std::runtime_error("C3 has no tolerance");
    const double tol = plusMinus(&f.tolerances[0], "C3");
    const double cutoff = bandLimitCutoffHz(MeasuredPath::pin10ToPin4, bandsOnFor("stock"), in.limits48k);
    CurveCheck gain{"C3", "static gain, pin 4 / pin 10", "dB", {}};
    CurveCheck boost{"C3", "boost against the matched all-off run", "dB", {}};
    for (const FixtureSeries& s : f.series) {
        const double hz = coordinate(s, "frequencyHz");
        const bool allOff = s.variant == "direct-path";
        const std::vector<double> levels = numbers(s, "inputDbv"), gains = numbers(s, "gainDb");
        const std::vector<bool> boostValid = allOff ? std::vector<bool>{} : booleans(s, "boostValid");
        const std::vector<Cell> boostCol = column(s, "boostDb");
        const bool above = aboveBandLimit(hz, cutoff);
        for (std::size_t i = 0; i < levels.size(); ++i) {
            const SettledResult* run = idx.settled("C3", s.variant, hz, levels[i]);
            const std::string id = s.variant + " " + shortNumber(hz) + " Hz " + shortNumber(levels[i]) + " dBV";
            if (run != nullptr) {
                gain.cells.push_back(detail::settledCell(id, *run, run->gainDb, run->catmullRomGainDb, gains[i], tol, above,
                                                         s.internalCorrectnessOnly ? "direct path: internal correctness" : ""));
            }
            if (allOff) continue;
            const double* fb = std::get_if<double>(&boostCol[i]);
            if (!boostValid[i] || fb == nullptr) {
                boost.cells.push_back({id, std::nullopt, std::nullopt, std::nullopt, std::nullopt, above,
                                       "fixture boost not valid: excluded"});
                continue;
            }
            const SettledResult* off = idx.settled("C3", "direct-path", hz, levels[i]);
            if (run == nullptr || off == nullptr) continue;
            const SettledResult& cellRun = off->level.settled ? *run : *off;
            boost.cells.push_back(detail::settledCell(id, cellRun, run->gainDb - off->gainDb,
                                                      run->catmullRomGainDb - off->catmullRomGainDb, *fb, tol, above, ""));
        }
    }
    return {gain, boost};
}

inline std::vector<CurveCheck> checkC4(const ScoringInputs& in) {
    const detail::ResultIndex idx(in);
    const Fixture& f = in.fixtures.c4;
    if (f.tolerances.empty()) throw std::runtime_error("C4 has no tolerance");
    const double tol = plusMinus(&f.tolerances[0], "C4");
    const double cutoff = bandLimitCutoffHz(MeasuredPath::pin10ToPin4, bandsOnFor("stock"), in.limits48k);
    CurveCheck c{"C4", "gain at level, pin 4 / pin 10", "dB", {}};
    for (const FixtureSeries& s : f.series) {
        const double level = coordinate(s, "inputDbv");
        const bool judged = s.variant != "direct-path";
        const std::vector<double> hz = numbers(s, "hz"), gains = numbers(s, "gainDb");
        for (std::size_t i = 0; i < hz.size(); ++i) {
            const SettledResult* run = idx.settled("C4", s.variant, hz[i], level);
            if (run == nullptr) continue;
            c.cells.push_back(detail::settledCell(s.variant + " " + shortNumber(level) + " dBV " + fixed1(hz[i]) + " Hz", *run,
                                                  run->gainDb, run->catmullRomGainDb, gains[i],
                                                  judged ? std::optional<double>(tol) : std::nullopt,
                                                  aboveBandLimit(hz[i], cutoff),
                                                  judged ? "" : "direct path: no C4 tolerance, reported"));
        }
    }
    return {c};
}

struct C6Check {
    std::string rateLabel;
    C6Comparison comparison;
    CurveCheck check;
    std::map<std::string, AcfxC6Run> runs;
};

inline C6Check checkC6(const ScoringInputs& in, bool at48k) {
    const detail::ResultIndex idx(in);
    const C6FixtureCells fc = c6FixtureCells(in.fixtures.c6);
    const double tol = plusMinus(&fc.tolerance, "C6");
    C6Check out{at48k ? "48000 Hz" : "64 samples per cycle", {}, {"C6", "afterDrive t10/t90 (percent of the fixture time)", "%", {}},
                idx.c6Runs(at48k)};
    std::vector<C6Cell> cells;
    for (const C6Cell& c : fc.cells) {
        if (!in.sample || out.runs.count(c.record) != 0) cells.push_back(c);
    }
    out.comparison = compareC6(cells, out.runs);
    for (const C6Cell& c : cells) {
        const auto run = out.runs.find(c.record);
        const std::optional<double> acfx = run == out.runs.end() ? std::nullopt : run->second.times.at(c.which).seconds;
        if (!c.seconds.has_value()) {
            out.check.cells.push_back({c.id, acfx, std::nullopt, std::nullopt, std::nullopt, false, "excluded: " + *c.excluded});
            continue;
        }
        bool done = false;
        for (const C6Error& e : out.comparison.errors) {
            if (e.cell != c.id) continue;
            char cycles[64];
            std::snprintf(cycles, sizeof cycles, "%s%.3f cycles", e.cycles >= 0 ? "+" : "", e.cycles);
            out.check.cells.push_back({c.id, acfx, *c.seconds, e.percent, tol, false, cycles});
            done = true;
        }
        for (const std::string& m : out.comparison.mismatches) {
            if (done || m.rfind(c.id + ":", 0) != 0) continue;
            out.check.cells.push_back({c.id, acfx, *c.seconds, std::nullopt, tol, false, "mismatch: " + m.substr(c.id.size() + 2)});
            done = true;
        }
        if (!done) throw std::logic_error("C6: cell " + c.id + " is neither an error nor a mismatch");
    }
    return out;
}

}  // namespace acfx::tools::a_type_encoder_scoring
