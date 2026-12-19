// SPDX-License-Identifier: GPL-3.0-or-later
// build-identifier.cpp: the build identifier (build-label.h), from the header the build generates
// (adapters/plugin/plugin-build-stamp.cmake). The only file that includes it.

#include "build-label.h"

#include "plugin-build-stamp.h"

namespace acfx::plugin {

juce::String buildIdentifier() {
    return juce::String("build ") + build_stamp::kCommit + build_stamp::kDirty + ", " + build_stamp::kBuiltAt;
}

}  // namespace acfx::plugin
