// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-bit-identity-test.cpp: with WARM off, the C++ lab equals the TypeScript reference
// fixture bit for bit (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 14
// amendment, operator 2026-12-16).
//
// Models: the rests, the replays, the bursts and the step, run as
//   support/a-type-encoder-reference-runs.h describes with SolverTolerances::warmStartLaterTrials
//   = false (every trial starts from the committed solution, as the reference's), and every
//   recorded sample of every channel compared as 64 bits. WARM only moves where a later trial's
//   Newton stops (detector-circuit.h); everything else is the reference's arithmetic in its order
//   (-ffp-contract=off, decision 3), so any differing bit is a change in the lab's arithmetic or
//   its order, which the tolerance tests could miss when it is small. A differing channel prints
//   its count and first sample.
// Platform: the fixture was written on Linux. A platform whose libm differs from it in the last
//   ulp (macOS's exp, log, pow; see the repo's platform-ulp note) would fail here though the lab is
//   unchanged; such a platform may need this test marked Linux-only. It is not marked now.
// Omits: the default path (WARM on), which the equivalence tests check within the approved
//   tolerances.

#include <doctest/doctest.h>

#include "support/a-type-encoder-reference-runs.h"

namespace {

namespace lab = acfx::a_type_encoder;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

}  // namespace

TEST_SUITE("a-type-encoder bit identity") {

TEST_CASE("WARM off: the rests and the replays equal the fixture bit for bit") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    const lab::SolverTolerances off = ref::warmOff(lab::kReferenceSolverTolerances);
    for (const ref::Trace& t : ref::restTraces(doc, off)) ref::checkBitIdentical(t);
    for (const ref::Trace& t : ref::replayTraces(doc, off)) ref::checkBitIdentical(t);
}

TEST_CASE("WARM off: the bursts and the step equal the fixture bit for bit") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    lab::LimiterTables tables;
    tables.build();
    const lab::SolverTolerances off = ref::warmOff(lab::kReferenceSolverTolerances);
    for (const ref::Trace& t : ref::burstTraces(doc, tables, off)) ref::checkBitIdentical(t);
    ref::checkBitIdentical(ref::stepTrace(doc, tables, off));
}

}  // TEST_SUITE
