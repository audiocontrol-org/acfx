// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-test-reference.cpp: the A-type encoder effect's own output, for the plugin
// tests to compare the plugin's with (a-type-encoder-plugin-test-support.h). Compiled with the
// measured flags, as the plugin's shared code is, so both compile the effect alike.

#include "dsp/audio-block.h"
#include "dsp/process-context.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include <algorithm>
#include <array>
#include <vector>

namespace plugin_test {

using Channels = std::vector<std::vector<float>>;

Channels effectReference(const Channels& input, double rate, int blockSize) {
    acfx::ATypeEncoderEffect fx;
    const int channels = static_cast<int>(input.size());
    fx.prepare(acfx::ProcessContext{rate, blockSize, channels});
    Channels out = input;
    const int n = static_cast<int>(input[0].size());
    for (int start = 0; start < n; start += blockSize) {
        const int len = std::min(blockSize, n - start);
        std::array<float*, 2> ptrs{};
        for (int ch = 0; ch < channels; ++ch) ptrs[static_cast<std::size_t>(ch)] = out[static_cast<std::size_t>(ch)].data() + start;
        acfx::AudioBlock block(ptrs.data(), channels, len);
        fx.process(block);
    }
    return out;
}

}  // namespace plugin_test
