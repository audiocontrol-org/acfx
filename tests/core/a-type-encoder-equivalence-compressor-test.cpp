// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-equivalence-compressor-test.cpp: the C++ lab's band compressor against the
// TypeScript reference fixture's tone bursts (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 14).
//
// Models: every burst trace (four bands × six levels, 48 kHz, 1440 samples on then 1440 off)
//   driven with the fixture's x through BandCompressor<DetectorCircuit<splitter>> at the reference
//   solver settings (WARM on), compared at every sample on y, the control voltage, tp67, tp66,
//   tp65 and line, each within the approved tolerance of its trace and channel
//   (support/a-type-encoder-reference.h; a floor of 0 takes the band's minimum). Every channel's
//   worst difference is printed, pass or fail.
// Omits: the summing networks and the encoder's ordering (the encoder test); bit-identity (the
//   WARM-off test).

#include <doctest/doctest.h>

#include "support/a-type-encoder-reference-runs.h"

#include <cstdio>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

}  // namespace

TEST_SUITE("a-type-encoder equivalence") {

TEST_CASE("equivalence: the band compressor's tone bursts against the fixture") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    lab::LimiterTables tables;
    tables.build();
    std::printf("Bursts (48 kHz, every sample):\n");
    for (const ref::Trace& t : ref::burstTraces(doc, tables, eng::kReferenceSolverTolerances)) ref::reportWithinTolerance(t);
}

}  // TEST_SUITE
