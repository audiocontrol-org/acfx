#pragma once

// generated-filter.h: a generated filter table (a-type-encoder-filter-table-types.h) run in direct
// form II transposed, shared by the exact lab (core/labs/a-type-encoder/encoder.h) and the
// real-time engine (realtime-encoder.h); moved here unchanged from the lab's encoder.h when the
// engine was promoted (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 1).
//
// Models: tools/a-type-encoder-research/src/block-sim.ts iir: order states, the last always 0 as
//   the reference's z[n − 1].
// Omits: the filter design (the generated tables).
// Real-time: prepare() and step() allocate, lock and throw nothing.

#include "primitives/a-type-encoder/a-type-encoder-filter-table-types.h"

#include <array>
#include <cstddef>

namespace acfx::labs::a_type_encoder {

// A generated filter in direct form II transposed (block-sim.ts iir): order states, the last
// always 0 as the reference's z[n − 1].
class GeneratedFilter {
public:
    void prepare(const generated::DigitalFilterTable& table) noexcept {
        table_ = &table;
        z_.fill(0.0);
    }

    double step(double x) noexcept {
        const generated::DigitalFilterTable& f = *table_;
        const int n = f.order + 1;
        const double y = f.b[0] * x + z_[0];
        for (int i = 1; i < n; ++i) {
            z_[static_cast<std::size_t>(i - 1)] = f.b[i] * x - f.a[i] * y + z_[static_cast<std::size_t>(i)];
        }
        return y;
    }

private:
    const generated::DigitalFilterTable* table_ = nullptr;
    std::array<double, generated::kMaxFilterOrder + 1> z_{};
};

}  // namespace acfx::labs::a_type_encoder
