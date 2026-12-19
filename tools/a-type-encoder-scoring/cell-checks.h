#pragma once

// cell-checks.h: the common shape of a C1-C6 check (host-side tool code, not core code).
//
// Models: one cell per fixture value compared (acfx's value, the fixture's, the signed error,
//   the approved ± tolerance or none, whether the cell lies above the band limit at this rate),
//   a check as a list of cells, and its summary under the approved rules. The summary carries
//   two sets of counts: under P9 (docs/a-type-encoder/research/README.md, row P9;
//   validation-method.md, "Above the band limit at 44.1 and 48 kHz"): cells above the band
//   limit are reported, not judged; and with every cell that has a tolerance judged, the
//   TypeScript baseline's convention, so the two reports compare (plan
//   docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, decision 2).
//   A missing acfx value is a failure and counts as the worst cell (the missing-result rule).
//   wrapDegrees wraps a phase error into (−180, 180] deg (validation-method.md, C2).
// Omits: how a cell's value is measured, and which cells lie above the band limit
//   (band-limit-rule.h); the report's text.
// Reference: tools/a-type-encoder-research/src/plausibility-check.ts (CellCheck, CurveCheck,
//   CheckSummary, passes, summarise, wrapDegrees). Departure, by the approved rule: the TypeScript
//   summary's headline counts judge the cells above the band limit (its "withinBandLimit" block
//   holds the P9 counts); here the P9 counts are the headline and the every-cell counts are the
//   labelled baseline convention.

#include <cmath>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

struct CellCheck {
    std::string id;
    // acfx's value; none when acfx produced no value (a mismatch under the missing-result rule).
    std::optional<double> acfx;
    // The fixture's value; none where the fixture holds none (an excluded cell).
    std::optional<double> fixture;
    // acfx − fixture (wrapped into (−180, 180] for phases); none when there is no comparable value.
    std::optional<double> error;
    // The approved ± tolerance that applies; none when the cell is reported only.
    std::optional<double> tolerance;
    // Above the filter-share band limit at this rate (band-limit-rule.h).
    bool aboveBandLimit = false;
    std::string note;
};

struct CurveCheck {
    std::string curve;
    std::string quantity;
    std::string unit;
    std::vector<CellCheck> cells;
};

// Counts over one set of judged cells; worst is an index into CurveCheck::cells.
struct JudgedCounts {
    int judged = 0;
    int passed = 0;
    int failed = 0;
    std::optional<std::size_t> worst;
};

struct CheckSummary {
    // P9: the cells with a tolerance and at or below the band limit are judged.
    JudgedCounts bandLimitRule;
    // The TypeScript baseline's convention: every cell with a tolerance judged.
    JudgedCounts everyCellJudged;
    // Cells with a tolerance above the band limit: reported, not judged, under P9.
    int aboveBandLimit = 0;
    // Cells with no tolerance (reported only under either convention).
    int reportedOnly = 0;
};

// Whether a judged cell is within its tolerance; a missing error fails. A cell with no
// tolerance is not judged, and asking is an error.
inline bool passes(const CellCheck& c) {
    if (!c.tolerance.has_value()) {
        throw std::logic_error("passes: cell " + c.id + " has no tolerance");
    }
    return c.error.has_value() && std::fabs(*c.error) <= *c.tolerance;
}

namespace detail {

// The cell with the largest |error|; a missing error is the worst (the first missing one wins).
inline void considerWorst(const std::vector<CellCheck>& cells, std::size_t i, std::optional<std::size_t>& worst) {
    if (!worst.has_value()) {
        worst = i;
        return;
    }
    const CellCheck& w = cells[*worst];
    const CellCheck& c = cells[i];
    if (!c.error.has_value()) {
        if (w.error.has_value()) {
            worst = i;
        }
        return;
    }
    if (w.error.has_value() && std::fabs(*c.error) > std::fabs(*w.error)) {
        worst = i;
    }
}

inline void count(const std::vector<CellCheck>& cells, std::size_t i, JudgedCounts& counts) {
    ++counts.judged;
    if (passes(cells[i])) {
        ++counts.passed;
    } else {
        ++counts.failed;
    }
    considerWorst(cells, i, counts.worst);
}

}  // namespace detail

inline CheckSummary summarise(const CurveCheck& check) {
    CheckSummary s;
    for (std::size_t i = 0; i < check.cells.size(); ++i) {
        const CellCheck& c = check.cells[i];
        if (!c.tolerance.has_value()) {
            ++s.reportedOnly;
            continue;
        }
        detail::count(check.cells, i, s.everyCellJudged);
        if (c.aboveBandLimit) {
            ++s.aboveBandLimit;
        } else {
            detail::count(check.cells, i, s.bandLimitRule);
        }
    }
    return s;
}

// A phase difference wrapped into (−180, 180] deg.
inline double wrapDegrees(double degrees) {
    if (!std::isfinite(degrees)) {
        throw std::invalid_argument("wrapDegrees: the angle is not finite");
    }
    double x = std::fmod(std::fmod(degrees + 180.0, 360.0) + 360.0, 360.0) - 180.0;
    if (x == -180.0) {
        x = 180.0;
    }
    return x;
}

}  // namespace acfx::tools::a_type_encoder_scoring
