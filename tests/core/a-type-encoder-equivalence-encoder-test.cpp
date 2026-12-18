// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-equivalence-encoder-test.cpp: the C++ lab's whole encoder against the TypeScript
// reference fixture's level step (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md,
// Task 14).
//
// Models: the stock encoder (all four bands on, 48 kHz, WARM on) driven with the fixture's pin 10
//   (a 1 kHz tone stepping from −50 to −30 dBV at sample 12000, 36000 samples), compared at every
//   sample on tp33, pin 8, pin 4 and the four control voltages, each within its approved tolerance
//   (support/a-type-encoder-reference.h). Every channel's worst difference is printed, pass or fail.
// Omits: other band selections and rates (the fixture records the stock encoder only);
//   bit-identity (the WARM-off test).

#include <doctest/doctest.h>

#include "support/a-type-encoder-reference-runs.h"

#include <cstdio>

namespace {

namespace lab = acfx::a_type_encoder;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

}  // namespace

TEST_SUITE("a-type-encoder equivalence") {

TEST_CASE("equivalence: the encoder's level step against the fixture") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    lab::LimiterTables tables;
    tables.build();
    std::printf("Step (stock, 48 kHz, every sample):\n");
    ref::reportWithinTolerance(ref::stepTrace(doc, tables, lab::kReferenceSolverTolerances));
}

}  // TEST_SUITE
