// SPDX-License-Identifier: GPL-3.0-or-later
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

#include "primitives/a-type-encoder/subnormal-flush.h"

#include <array>
#include <cstddef>

namespace acfx::a_type_encoder {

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

    // The state's subnormal values to zero (subnormal-flush.h); the real-time engine's, per sample.
    // Only the entries in use (z_[0..order−1]; the rest stay 0).
    void flushSubnormalState() noexcept {
        const int n = table_ == nullptr ? 0 : table_->order;
        for (int i = 0; i < n; ++i) flushSubnormal(z_[static_cast<std::size_t>(i)]);
    }
    // Every state value, read-only (the tests' check of the flush).
    template <class F>
    void visitState(F&& f) const {
        for (double v : z_) f(v);
    }

private:
    const generated::DigitalFilterTable* table_ = nullptr;
    std::array<double, generated::kMaxFilterOrder + 1> z_{};
};

}  // namespace acfx::a_type_encoder
