#pragma once

// fixtures.h: the vendored C1-C6 reference fixtures, read for scoring (host-side tool code, not
// core code).
//
// Models: the fixture format of tests/fixtures/a-type-encoder/reference (its README.md:
//   audio-circuits' circuits/cat22/reference/format.ts, format "cat22-reference-curve"): curve,
//   quantity, tolerances (quantity, plusMinus or null, unit dB/deg/percent, appliesTo, status
//   approved/provisional, note), series (variant, label, numeric coordinates, columns, rows of
//   cells that are each a number, string, boolean or null, internalCorrectnessOnly) and notes.
//   Every member is checked; a missing member, a wrong type, a row of the wrong width, an
//   unknown format, a curve other than C1-C6 or an unknown column throws, naming the file and
//   the field.
// Omits: provenance, which the scoring does not read beyond its presence; the gain-stage,
//   control-voltage and detector-stages fixtures (not acceptance curves).
// Reference: tools/a-type-encoder-research/src/fixtures.ts (loadFixture, column) and
//   plausibility-check.ts (numbers, plusMinus). The format check is this header's addition (plan
//   docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, Task 1: "refusing an
//   unknown format"). JSON through tests/support/a-type-encoder-json.h (plan A, Task 4).

#include "support/a-type-encoder-json.h"

#include <cstddef>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

inline constexpr const char* kReferenceFixtureFormat = "cat22-reference-curve";

// A fixture cell: null, a number, a string or a boolean.
using Cell = std::variant<std::monostate, double, std::string, bool>;

struct Tolerance {
    std::string quantity;
    std::optional<double> plusMinus;
    std::string unit;
    std::string appliesTo;
    std::string status;
    std::string note;
};

struct FixtureSeries {
    std::string variant;
    std::string label;
    std::map<std::string, double> coordinates;
    std::vector<std::string> columns;
    std::vector<std::vector<Cell>> rows;
    bool internalCorrectnessOnly = false;
};

struct Fixture {
    std::string path;
    std::string curve;
    std::string quantity;
    std::vector<Tolerance> tolerances;
    std::vector<FixtureSeries> series;
    std::vector<std::string> notes;
};

namespace detail {

namespace js = acfx::test_support::json;

[[noreturn]] inline void invalid(const std::string& file, const std::string& field, const std::string& expected) {
    throw std::runtime_error("Invalid fixture " + file + ": field \"" + field + "\" " + expected);
}

inline const js::Document& field(const std::string& file, const js::Document& obj, const std::string& name,
                                 const std::string& path) {
    if (!obj.is_object()) {
        invalid(file, path.empty() ? "(root)" : path, "must be an object");
    }
    const auto it = obj.find(name);
    if (it == obj.end()) {
        invalid(file, path + name, "is missing");
    }
    return *it;
}

inline std::string text(const std::string& file, const js::Document& obj, const std::string& name,
                        const std::string& path) {
    const js::Document& v = field(file, obj, name, path);
    if (!v.is_string()) {
        invalid(file, path + name, "must be a string");
    }
    return v.get<std::string>();
}

inline Cell cellOf(const std::string& file, const js::Document& v, const std::string& path) {
    if (v.is_null()) {
        return std::monostate{};
    }
    if (v.is_boolean()) {
        return v.get<bool>();
    }
    if (v.is_number()) {
        return v.get<double>();
    }
    if (v.is_string()) {
        return v.get<std::string>();
    }
    invalid(file, path, "must be a number, string, boolean or null");
}

inline Tolerance toleranceOf(const std::string& file, const js::Document& v, const std::string& path) {
    const std::string p = path + ".";
    Tolerance t;
    const js::Document& pm = field(file, v, "plusMinus", p);
    if (!pm.is_null() && !pm.is_number()) {
        invalid(file, p + "plusMinus", "must be a number or null");
    }
    if (pm.is_number()) {
        t.plusMinus = pm.get<double>();
    }
    t.unit = text(file, v, "unit", p);
    if (t.unit != "dB" && t.unit != "deg" && t.unit != "percent") {
        invalid(file, p + "unit", "must be \"dB\", \"deg\" or \"percent\"");
    }
    t.status = text(file, v, "status", p);
    if (t.status != "approved" && t.status != "provisional") {
        invalid(file, p + "status", "must be \"approved\" or \"provisional\"");
    }
    t.quantity = text(file, v, "quantity", p);
    t.appliesTo = text(file, v, "appliesTo", p);
    t.note = text(file, v, "note", p);
    return t;
}

inline FixtureSeries seriesOf(const std::string& file, const js::Document& v, const std::string& path) {
    const std::string p = path + ".";
    FixtureSeries s;
    const js::Document& coords = field(file, v, "coordinates", p);
    if (!coords.is_object()) {
        invalid(file, p + "coordinates", "must be an object");
    }
    for (const auto& [k, c] : coords.items()) {
        if (!c.is_number()) {
            invalid(file, p + "coordinates." + k, "must be a number");
        }
        s.coordinates[k] = c.get<double>();
    }
    const js::Document& columns = field(file, v, "columns", p);
    if (!columns.is_array()) {
        invalid(file, p + "columns", "must be an array of strings");
    }
    for (const auto& c : columns) {
        if (!c.is_string()) {
            invalid(file, p + "columns", "must be an array of strings");
        }
        s.columns.push_back(c.get<std::string>());
    }
    const js::Document& rows = field(file, v, "rows", p);
    if (!rows.is_array()) {
        invalid(file, p + "rows", "must be an array");
    }
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const std::string rp = p + "rows[" + std::to_string(i) + "]";
        if (!rows[i].is_array()) {
            invalid(file, rp, "must be an array");
        }
        std::vector<Cell> cells;
        for (std::size_t j = 0; j < rows[i].size(); ++j) {
            cells.push_back(cellOf(file, rows[i][j], rp + "[" + std::to_string(j) + "]"));
        }
        if (cells.size() != s.columns.size()) {
            invalid(file, rp, "has " + std::to_string(cells.size()) + " cells, expected " +
                                  std::to_string(s.columns.size()));
        }
        s.rows.push_back(std::move(cells));
    }
    const js::Document& ico = field(file, v, "internalCorrectnessOnly", p);
    if (!ico.is_boolean()) {
        invalid(file, p + "internalCorrectnessOnly", "must be a boolean");
    }
    s.internalCorrectnessOnly = ico.get<bool>();
    s.variant = text(file, v, "variant", p);
    s.label = text(file, v, "label", p);
    return s;
}

}  // namespace detail

// Load and check one C1-C6 fixture file.
inline Fixture loadFixture(const std::string& path) {
    const detail::js::Document doc = detail::js::loadFile(path);
    Fixture f;
    f.path = path;
    const std::string format = detail::text(path, doc, "format", "");
    if (format != kReferenceFixtureFormat) {
        detail::invalid(path, "format", "must be \"" + std::string(kReferenceFixtureFormat) + "\", got \"" + format +
                                            "\"");
    }
    f.curve = detail::text(path, doc, "curve", "");
    if (f.curve != "C1" && f.curve != "C2" && f.curve != "C3" && f.curve != "C4" && f.curve != "C5" &&
        f.curve != "C6") {
        detail::invalid(path, "curve", "must be one of C1..C6 for scoring, got \"" + f.curve + "\"");
    }
    f.quantity = detail::text(path, doc, "quantity", "");
    if (!detail::field(path, doc, "provenance", "").is_object()) {
        detail::invalid(path, "provenance", "must be an object");
    }
    const auto& tolerances = detail::field(path, doc, "tolerances", "");
    if (!tolerances.is_array()) {
        detail::invalid(path, "tolerances", "must be an array");
    }
    for (std::size_t i = 0; i < tolerances.size(); ++i) {
        f.tolerances.push_back(detail::toleranceOf(path, tolerances[i], "tolerances[" + std::to_string(i) + "]"));
    }
    const auto& series = detail::field(path, doc, "series", "");
    if (!series.is_array()) {
        detail::invalid(path, "series", "must be an array");
    }
    for (std::size_t i = 0; i < series.size(); ++i) {
        f.series.push_back(detail::seriesOf(path, series[i], "series[" + std::to_string(i) + "]"));
    }
    const auto& notes = detail::field(path, doc, "notes", "");
    if (!notes.is_array()) {
        detail::invalid(path, "notes", "must be an array of strings");
    }
    for (const auto& n : notes) {
        if (!n.is_string()) {
            detail::invalid(path, "notes", "must be an array of strings");
        }
        f.notes.push_back(n.get<std::string>());
    }
    return f;
}

// One column of a series, row by row; an unknown column throws, listing the columns there are.
inline std::vector<Cell> column(const FixtureSeries& series, const std::string& name) {
    std::size_t index = series.columns.size();
    for (std::size_t i = 0; i < series.columns.size(); ++i) {
        if (series.columns[i] == name) {
            index = i;
            break;
        }
    }
    if (index == series.columns.size()) {
        std::string have;
        for (const auto& c : series.columns) {
            have += (have.empty() ? "" : ", ") + c;
        }
        throw std::runtime_error("Unknown column \"" + name + "\" in series \"" + series.variant + "\"; have: " + have);
    }
    std::vector<Cell> out;
    out.reserve(series.rows.size());
    for (const auto& row : series.rows) {
        out.push_back(row[index]);
    }
    return out;
}

// A column that must hold a number in every row.
inline std::vector<double> numbers(const FixtureSeries& series, const std::string& name) {
    std::vector<double> out;
    const std::vector<Cell> cells = column(series, name);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const double* v = std::get_if<double>(&cells[i]);
        if (v == nullptr) {
            throw std::runtime_error(series.label + ": " + name + "[" + std::to_string(i) + "] must be a number");
        }
        out.push_back(*v);
    }
    return out;
}

// A column that must hold a boolean in every row.
inline std::vector<bool> booleans(const FixtureSeries& series, const std::string& name) {
    std::vector<bool> out;
    const std::vector<Cell> cells = column(series, name);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const bool* v = std::get_if<bool>(&cells[i]);
        if (v == nullptr) {
            throw std::runtime_error(series.label + ": " + name + "[" + std::to_string(i) + "] must be a boolean");
        }
        out.push_back(*v);
    }
    return out;
}

// A series coordinate that must be present (frequencyHz for C3 and C6, inputDbv for C4).
inline double coordinate(const FixtureSeries& series, const std::string& name) {
    const auto it = series.coordinates.find(name);
    if (it == series.coordinates.end()) {
        throw std::runtime_error("series " + series.label + " has no " + name + " coordinate");
    }
    return it->second;
}

// The approved ± value of a tolerance; none (absent, or plusMinus null) is an error naming `what`.
inline double plusMinus(const Tolerance* t, const std::string& what) {
    if (t == nullptr || !t->plusMinus.has_value()) {
        throw std::runtime_error("no approved ± tolerance for " + what);
    }
    return *t->plusMinus;
}

}  // namespace acfx::tools::a_type_encoder_scoring
