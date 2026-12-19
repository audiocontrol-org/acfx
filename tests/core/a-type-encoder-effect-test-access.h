// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-effect-test-access.h: the A-type encoder effect's test-only seam (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7): the build whose pinned
// ceilings the effect reads, and the lookup it reads them with, so a test can name a build or
// inject a fixed table. A friend of the effect only where ACFX_A_TYPE_ENCODER_EFFECT_TEST_ACCESS is
// defined (the lab's test target, tests/a-type-encoder-tests.cmake); a production caller cannot
// pick a build.

#include "effects/a-type-encoder/a-type-encoder-effect.h"

#ifndef ACFX_A_TYPE_ENCODER_EFFECT_TEST_ACCESS
#error "a-type-encoder-effect-test-access.h needs ACFX_A_TYPE_ENCODER_EFFECT_TEST_ACCESS (test targets only)"
#endif

namespace acfx {

struct ATypeEncoderEffectTestAccess {
    static void setCeilingBuild(ATypeEncoderEffect& e, const char* build) noexcept { e.ceilingBuild_ = build; }
    static void setCeilingLookup(ATypeEncoderEffect& e, ATypeEncoderEffect::CeilingLookup lookup) noexcept { e.ceilingLookup_ = lookup; }
    // Level match (plan 2026-12-19-a-type-encoder-level-match, Task 3): the wet amount and the
    // applied dry factor f at the last processed sample, and the tracker itself (mutable, so a
    // test can seed a gap the forced-failure engine cannot measure).
    static double wet(const ATypeEncoderEffect& e) noexcept { return e.wet_.value(); }
    static double matchFactor(const ATypeEncoderEffect& e) noexcept { return e.matchFactor_; }
    static const a_type_encoder_effect::LevelMatch& levelMatch(const ATypeEncoderEffect& e) noexcept { return e.levelMatch_; }
    static a_type_encoder_effect::LevelMatch& levelMatch(ATypeEncoderEffect& e) noexcept { return e.levelMatch_; }
};

}  // namespace acfx
