// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-json.h: JSON input for host-side test and tool code (not core code).
//
// Models: reading a JSON file into an nlohmann::json document, and typed access to its members
//   that throws, naming the file context and the member, when a member is missing or has the
//   wrong type (repo standard: no fallbacks, no default values).
// Omits: writing JSON; streaming or partial parsing (the whole document is held in memory);
//   any use from acfx_core, which never links nlohmann/json (plan
//   docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, operator decisions).
// Reference: the generated data's JSON as tools/a-type-encoder-research/scripts/cpp-reference*.ts
//   writes it (tests/fixtures/a-type-encoder/adopted-model-reference/README.md): counts, indices,
//   bands, rates and frequencies are JSON integers; every other number a 17-digit double.

#include <nlohmann/json.hpp>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::test_support::json {

using Document = nlohmann::json;

// The whole file's bytes; throws naming the path when it cannot be opened or read.
inline std::string readFileBytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("JSON input: cannot open " + path);
    }
    std::ostringstream bytes;
    bytes << in.rdbuf();
    if (in.bad()) {
        throw std::runtime_error("JSON input: read failed for " + path);
    }
    return bytes.str();
}

// Parse a JSON file; throws naming the path and nlohmann's message on a parse error.
inline Document loadFile(const std::string& path) {
    const std::string bytes = readFileBytes(path);
    try {
        return Document::parse(bytes);
    } catch (const nlohmann::json::parse_error& e) {
        throw std::runtime_error("JSON input: " + path + " does not parse: " + e.what());
    }
}

// The member `key` of object `parent`; `context` names the parent in the error (for example
// "card-values.json entries[12]").
inline const Document& member(const Document& parent, const std::string& key, const std::string& context) {
    if (!parent.is_object()) {
        throw std::runtime_error("JSON input: " + context + " is not an object (looking for \"" + key + "\")");
    }
    const auto it = parent.find(key);
    if (it == parent.end()) {
        throw std::runtime_error("JSON input: " + context + " has no member \"" + key + "\"");
    }
    return *it;
}

// A JSON number (integer or double) as a double: exact for every double the generator writes.
inline double asDouble(const Document& value, const std::string& context) {
    if (!value.is_number()) {
        throw std::runtime_error("JSON input: " + context + " is not a number");
    }
    return value.get<double>();
}

// A JSON integer as int64; a double (even an integral one) is refused, since the generated
// data writes counts and indices as JSON integers.
inline std::int64_t asInteger(const Document& value, const std::string& context) {
    if (!value.is_number_integer()) {
        throw std::runtime_error("JSON input: " + context + " is not a JSON integer");
    }
    return value.get<std::int64_t>();
}

inline std::string asString(const Document& value, const std::string& context) {
    if (!value.is_string()) {
        throw std::runtime_error("JSON input: " + context + " is not a string");
    }
    return value.get<std::string>();
}

inline const Document& asArray(const Document& value, const std::string& context) {
    if (!value.is_array()) {
        throw std::runtime_error("JSON input: " + context + " is not an array");
    }
    return value;
}

// An array of numbers as doubles (a trace); throws naming the first non-number element.
inline std::vector<double> asDoubleArray(const Document& value, const std::string& context) {
    const Document& array = asArray(value, context);
    std::vector<double> out;
    out.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        out.push_back(asDouble(array[i], context + "[" + std::to_string(i) + "]"));
    }
    return out;
}

inline double doubleMember(const Document& parent, const std::string& key, const std::string& context) {
    return asDouble(member(parent, key, context), context + "." + key);
}

inline std::int64_t integerMember(const Document& parent, const std::string& key, const std::string& context) {
    return asInteger(member(parent, key, context), context + "." + key);
}

inline std::string stringMember(const Document& parent, const std::string& key, const std::string& context) {
    return asString(member(parent, key, context), context + "." + key);
}

}  // namespace acfx::test_support::json
