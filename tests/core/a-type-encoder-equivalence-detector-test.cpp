// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-equivalence-detector-test.cpp: the C++ lab's detector against the TypeScript
// reference fixture, the rests and the 64 kHz replays (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 14).
//
// Models: the rest of each band (the six node voltages, d0, iE0, iB0, Vbe0) and each replay (the
//   window and the strided samples of tp67, tp66, tp65 and line), run as
//   support/a-type-encoder-reference-runs.h describes at the reference solver settings (WARM on),
//   each channel within its approved tolerance; the rests' floors are all 0, so they take the
//   band's minimum (× gE, × gB at rest for the currents; 2 × for d0 and Vbe0). Every channel's
//   worst difference is printed, pass or fail.
// Omits: the gain stage and the loop (the compressor test); the fixture's anode drops, branch
//   currents and residuals (decision 1 does not compare them); bit-identity (the WARM-off test).

#include <doctest/doctest.h>

#include "support/a-type-encoder-reference-runs.h"

#include <cstdio>

namespace {

namespace lab = acfx::a_type_encoder;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

}  // namespace

TEST_SUITE("a-type-encoder equivalence") {

TEST_CASE("equivalence: the detector's rest of every band against the fixture") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    std::printf("Rests (volts; amps for iE0 and iB0):\n");
    for (const ref::Trace& t : ref::restTraces(doc, lab::kReferenceSolverTolerances)) ref::reportWithinTolerance(t);
}

TEST_CASE("equivalence: the detector's replays at 64 kHz against the fixture") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    std::printf("Replays (64 kHz; the window and the strided samples):\n");
    for (const ref::Trace& t : ref::replayTraces(doc, lab::kReferenceSolverTolerances)) ref::reportWithinTolerance(t);
}

}  // TEST_SUITE
