// SPDX-License-Identifier: GPL-3.0-or-later
// The build identity probe (tests/cmake/a-type-encoder-build-identity): compiled once per case, it
// prints the identity the compiler derives (a-type-encoder-build-identity.h) and fails to compile
// unless it is the case's ACFX_PROBE_EXPECTED ("none" for no identity). No other includes, so it
// compiles under any target flags (-m32 included).
#include "primitives/a-type-encoder/a-type-encoder-build-identity.h"

#define ACFX_PROBE_TEXT(x) #x
#define ACFX_PROBE_STRING(x) ACFX_PROBE_TEXT(x)

#ifdef ACFX_A_TYPE_ENCODER_BUILD
#define ACFX_PROBE_IDENTITY ACFX_A_TYPE_ENCODER_BUILD
#else
#define ACFX_PROBE_IDENTITY "none"
#endif

#pragma message("acfx-build-identity " ACFX_PROBE_STRING(ACFX_PROBE_CASE) " = " ACFX_PROBE_IDENTITY)

constexpr bool sameText(const char* a, const char* b) {
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static_assert(sameText(ACFX_PROBE_IDENTITY, ACFX_PROBE_EXPECTED), "the derived build identity is not the expected one");
