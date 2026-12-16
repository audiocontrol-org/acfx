#pragma once

// report-writer.h: the text of the C1-C6 scores (host-side tool code, not core code).
//
// Models: plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, decision 6:
//   plausibility-report.txt's sections and line formats (each check's summary, worst judged cell,
//   failing cells, C3 by level, the C6 runs, the loop-solve diagnostic, the summary), with a header
//   naming the C++ commit, the generated headers' fingerprint and coefficient hash and the rates;
//   each summary under P9 (decision 2: cells above the band limit reported, not judged, and listed
//   with their values), beside it the counts with every cell judged, labelled as the TypeScript
//   baseline's convention. The job count, the limiter-table build time and the run time share the
//   report's last line, so two runs at different job counts differ in that line only.
// Omits: the checks themselves (report-checks.h).
// Reference: tools/a-type-encoder-research/scripts/plausibility.ts and src/plausibility-text.ts.

#include "a-type-encoder-scoring/report-checks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

struct ReportHeader {
    std::string commit;
    std::string modelFingerprint;
    std::string coefficientSha256;
    double cutoffC1 = 0, cutoffC2Stock = 0, cutoffC2Studio = 0;
    std::size_t sampleStep = 0;  // 0: every run; k: every k-th run (not a score)
};

class ReportWriter {
public:
    void line(const std::string& s = "") { text_ += s + "\n"; }
    const std::string& text() const { return text_; }

    static std::string precision6(std::optional<double> v) {
        if (!v.has_value()) return "none";
        char b[64];
        std::snprintf(b, sizeof b, "%#.6g", *v);
        return b;
    }

    static std::string cellLine(const CellCheck& c, const std::string& unit) {
        return "    " + c.id + ": acfx " + precision6(c.acfx) + ", fixture " +
               (c.fixture.has_value() ? precision6(c.fixture) : std::string("-")) + ", error " +
               (c.error.has_value() ? fixed3(*c.error) : std::string("none")) + " " + unit +
               (c.tolerance.has_value() ? " (tolerance ±" + shortNumber(*c.tolerance) + ")" : " (reported only)") +
               (c.aboveBandLimit ? " [above the 48 kHz band limit]" : "") + (c.note.empty() ? "" : "; " + c.note);
    }

    void header(const ReportHeader& h) {
        line("Adopted model (C++ lab, core/labs/a-type-encoder) against C1-C6 (agreement checks, not fit residuals)");
        line("No parameter was fitted or tuned to C1-C6.");
        line("C++ commit " + h.commit + "; generated headers: model fingerprint " + h.modelFingerprint +
             ", coefficient sha256 " + h.coefficientSha256 + ".");
        line("Rates: C1-C5 at 48000 Hz; C6 at 48000 Hz and at 64 samples per cycle (64000 Hz for 1 kHz, 320000 Hz for 5 kHz).");
        line("P9 cut-offs at 48000 Hz: C1, C3, C4, C5 " + khz(h.cutoffC1) + " (input low-pass); C2 stock " +
             khz(h.cutoffC2Stock) + "; C2 studio trick " + khz(h.cutoffC2Studio) + ".");
        line("C1, C2 and C5: rendered runs (P10, -80 against -90 dBV within 0.01 dB), amplitude and phase by a sine fit");
        line("over the 20 whole cycles ending at the stop; the TypeScript baseline used smallSignal (analog domain).");
        line("C3 and C4: the band-limited level (operator, 2026-12-16); the TypeScript baseline's Catmull-Rom figure");
        line("for the same 20 cycles is given beside each cell. C6: the per-cycle Catmull-Rom envelope, as approved.");
        if (h.sampleStep != 0) {
            line("SAMPLE: every " + std::to_string(h.sampleStep) + "-th run only, for the determinism check; not a score.");
        }
        line();
    }

    struct Verdict {
        std::string name;
        CheckSummary summary;
        bool bandLimitApplies;
    };

    void check(const CurveCheck& c, bool bandLimitApplies) {
        const CheckSummary s = summarise(c);
        line(c.curve + ": " + c.quantity);
        line("  judged " + std::to_string(s.bandLimitRule.judged) + ", passed " + std::to_string(s.bandLimitRule.passed) +
             ", failed " + std::to_string(s.bandLimitRule.failed) + ", reported only " + std::to_string(s.reportedOnly) +
             (bandLimitApplies ? ", above the 48 kHz band limit (reported, not judged; P9) " + std::to_string(s.aboveBandLimit)
                               : ""));
        if (s.bandLimitRule.worst.has_value()) {
            line("  worst judged:" + cellLine(c.cells[*s.bandLimitRule.worst], c.unit).substr(3));
        }
        if (bandLimitApplies && s.aboveBandLimit > 0) {
            line("  with every cell judged (the TypeScript baseline's convention): judged " +
                 std::to_string(s.everyCellJudged.judged) + ", failed " + std::to_string(s.everyCellJudged.failed) +
                 (s.everyCellJudged.worst.has_value()
                      ? ", worst " + c.cells[*s.everyCellJudged.worst].id + " " +
                            (c.cells[*s.everyCellJudged.worst].error.has_value()
                                 ? fixed3(*c.cells[*s.everyCellJudged.worst].error)
                                 : std::string("none")) + " " + c.unit
                      : ""));
        }
        std::vector<const CellCheck*> failing, above;
        for (const CellCheck& cell : c.cells) {
            if (!cell.tolerance.has_value()) continue;
            if (cell.aboveBandLimit) {
                above.push_back(&cell);
            } else if (!passes(cell)) {
                failing.push_back(&cell);
            }
        }
        if (!failing.empty()) line("  failing cells:");
        for (const CellCheck* cell : failing) line(cellLine(*cell, c.unit));
        if (!above.empty()) line("  cells above the 48 kHz band limit (reported, not judged):");
        for (const CellCheck* cell : above) line(cellLine(*cell, c.unit));
        line();
        verdicts_.push_back({c.curve + " " + c.quantity, s, bandLimitApplies});
    }

    // Every cell listed (C6).
    void checkListingAll(const CurveCheck& c, const std::string& summaryName) {
        const CheckSummary s = summarise(c);
        line(c.curve + ": " + c.quantity);
        line("  judged " + std::to_string(s.bandLimitRule.judged) + ", passed " + std::to_string(s.bandLimitRule.passed) +
             ", failed " + std::to_string(s.bandLimitRule.failed) + ", reported only " + std::to_string(s.reportedOnly));
        if (s.bandLimitRule.worst.has_value()) {
            line("  worst judged:" + cellLine(c.cells[*s.bandLimitRule.worst], c.unit).substr(3));
        }
        if (!c.cells.empty()) line("  every cell:");
        for (const CellCheck& cell : c.cells) line(cellLine(cell, c.unit));
        line();
        verdicts_.push_back({summaryName, s, false});
    }

    // Mean and worst gain error per level for one C3 variant (plausibility-text.ts c3ByLevelLines).
    void c3ByLevel(const CurveCheck& gain, const std::string& variant) {
        std::map<double, std::vector<double>> byLevel;
        for (const CellCheck& c : gain.cells) {
            if (c.id.rfind(variant + " ", 0) != 0 || !c.error.has_value()) continue;
            const std::size_t hzEnd = c.id.find(" Hz ");
            const std::size_t dbvAt = c.id.rfind(" dBV");
            byLevel[std::stod(c.id.substr(hzEnd + 4, dbvAt - hzEnd - 4))].push_back(*c.error);
        }
        line("  " + variant + " gain error against level (all frequencies): level mean worst");
        for (const auto& [level, errs] : byLevel) {
            double sum = 0, worst = 0;
            for (double e : errs) {
                sum += e;
                if (std::fabs(e) > std::fabs(worst)) worst = e;
            }
            line("    " + shortNumber(level) + " " + fixed3(sum / static_cast<double>(errs.size())) + " " + fixed3(worst));
        }
        line();
    }

    void c6(const C6Check& r) {
        line("C6 at " + r.rateLabel + ": eligible " + std::to_string(r.comparison.eligibleAway) + " away, " +
             std::to_string(r.comparison.eligibleBack) + " back; " + std::to_string(r.comparison.errors.size()) +
             " compared, " + std::to_string(r.comparison.mismatches.size()) + " mismatches, " +
             std::to_string(r.comparison.excluded.size()) + " excluded");
        checkListingAll(r.check, "C6 at " + std::string(r.rateLabel == "48000 Hz" ? "48 kHz" : "64 samples per cycle"));
        line("  acfx afterDrive times of every run (seconds, status), with its settling:");
        for (const auto& [k, run] : r.runs) {
            line("    " + k + ": t10 " + crossing(run.times.t10) + ", t90 " + crossing(run.times.t90) + ", preSettled " +
                 (run.preSettled ? "true" : "false") + ", settled " + (run.settled ? "true" : "false"));
        }
        line();
    }

    void loopSolve(const std::vector<LoopDiagnostic>& rows) {
        line("Loop solve (bracketed Illinois secant to 1e-12 V): evaluations per sample, stock at 1 kHz, 1 s");
        for (const LoopDiagnostic& d : rows) {
            std::string s = "  " + shortNumber(d.levelDbv) + " dBV:";
            for (int b = 0; b < 4; ++b) {
                char m[32];
                std::snprintf(m, sizeof m, "%.2f", d.meanEvaluations[static_cast<std::size_t>(b)]);
                s += std::string(b == 0 ? " " : "; ") + "band " + std::to_string(b + 1) + " max " +
                     std::to_string(d.maxEvaluations[static_cast<std::size_t>(b)]) + " mean " + m;
            }
            line(s);
        }
        line();
    }

    void summary() {
        line("Summary (approved tolerances; under P9 the cells above the band limit are reported, not judged;");
        line("beside each, every cell with a tolerance judged, the TypeScript baseline's convention)");
        for (const Verdict& v : verdicts_) {
            const JudgedCounts& p = v.summary.bandLimitRule;
            const JudgedCounts& e = v.summary.everyCellJudged;
            std::string s = "  " + v.name + ": " + (p.failed == 0 ? "PASS" : "FAIL") + " (" + std::to_string(p.passed) +
                            "/" + std::to_string(p.judged) + " judged cells within tolerance";
            if (v.bandLimitApplies) {
                s += "; " + std::to_string(v.summary.aboveBandLimit) + " above the band limit reported, not judged)";
                s += " | every cell judged: " + std::string(e.failed == 0 ? "PASS" : "FAIL") + " (" +
                     std::to_string(e.passed) + "/" + std::to_string(e.judged) + ")";
            } else {
                s += ")";
            }
            line(s);
        }
    }

private:
    static std::string khz(double hz) {
        char b[32];
        std::snprintf(b, sizeof b, "%.2f kHz", hz / 1000.0);
        return b;
    }

    static std::string crossing(const Crossing& c) {
        static const char* names[] = {"resolved", "instantaneous", "multiple", "none"};
        char b[48] = "null";
        if (c.seconds.has_value()) std::snprintf(b, sizeof b, "%.4e", *c.seconds);
        return std::string(b) + " " + names[static_cast<int>(c.status)];
    }

    std::string text_;
    std::vector<Verdict> verdicts_;
};

}  // namespace acfx::tools::a_type_encoder_scoring
