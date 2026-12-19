// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// summing-networks.h: the A-type encoder lab's two linear summing networks, stepped by their
// generated trapezoidal operators.
//
// Models (tools/a-type-encoder-research/src/mna.ts transientStepper; summing-network.ts
//   lineNetlist, additionNetlist): per sample, with inputs u in the network's input order,
//   rhs[r] = −Σ_j inputMatrix[r][j]·u[j]; each capacitor's history J = geq·vPrev + iPrev added at
//   its a terminal and subtracted at its b terminal (unknown terminals only); v = inverse·rhs;
//   then each capacitor's vc = v(a) − v(b) (a terminal's voltage from the unknowns, else the
//   inputs, else ground) and iPrev = geq·vc − J, vPrev = vc; all in the reference's order. Every
//   capacitor starts at rest (vPrev = iPrev = 0).
// Omits: building the operators (generated, a-type-encoder-summing-tables.h); the small-signal
//   analysis (acSolve).
// Real-time: prepare() copies a generated table and clears the history; step() and voltage()
//   allocate, lock and throw nothing.

#include "primitives/a-type-encoder/a-type-encoder-summing-tables.h"

#include "primitives/a-type-encoder/subnormal-flush.h"

#include <array>

namespace acfx::a_type_encoder {

class SummingStepper {
public:
    void prepare(const generated::SummingTable& table) noexcept {
        table_ = &table;
        voltages_.fill(0.0);
        vPrev_.fill(0.0);
        iPrev_.fill(0.0);
    }

    // inputs: the network's input voltages, table.inputs of them, in its input order.
    void step(const double* inputs) noexcept {
        const generated::SummingTable& t = *table_;
        std::array<double, generated::kMaxSummingNodes> rhs{};
        for (int r = 0; r < t.nodes; ++r) {
            double s = 0.0;
            for (int j = 0; j < t.inputs; ++j) {
                s -= t.inputMatrix[r][j] * inputs[j];
            }
            rhs[static_cast<std::size_t>(r)] = s;
        }
        for (int c = 0; c < t.capacitorCount; ++c) {
            const generated::SummingCapacitor& cap = t.capacitors[c];
            const double j = cap.geq * vPrev_[static_cast<std::size_t>(c)] + iPrev_[static_cast<std::size_t>(c)];
            if (cap.aUnknown >= 0) {
                rhs[static_cast<std::size_t>(cap.aUnknown)] = rhs[static_cast<std::size_t>(cap.aUnknown)] + j;
            }
            if (cap.bUnknown >= 0) {
                rhs[static_cast<std::size_t>(cap.bUnknown)] = rhs[static_cast<std::size_t>(cap.bUnknown)] - j;
            }
        }
        for (int r = 0; r < t.nodes; ++r) {
            double s = 0.0;
            for (int j = 0; j < t.nodes; ++j) {
                s += t.inverse[r][j] * rhs[static_cast<std::size_t>(j)];
            }
            voltages_[static_cast<std::size_t>(r)] = s;
        }
        for (int c = 0; c < t.capacitorCount; ++c) {
            const generated::SummingCapacitor& cap = t.capacitors[c];
            const double v = terminal(cap.aUnknown, cap.aInput, inputs) - terminal(cap.bUnknown, cap.bInput, inputs);
            const std::size_t k = static_cast<std::size_t>(c);
            const double j = cap.geq * vPrev_[k] + iPrev_[k];
            iPrev_[k] = cap.geq * v - j;
            vPrev_[k] = v;
        }
    }

    // The generated table prepared (for its node indices); prepare first.
    const generated::SummingTable& table() const noexcept { return *table_; }

    // The state's subnormal values to zero (subnormal-flush.h); the real-time engine's, per sample.
    // Only the entries in use (the table's nodes and capacitors; the rest stay 0).
    void flushSubnormalState() noexcept {
        if (table_ == nullptr) return;
        for (int i = 0; i < table_->nodes; ++i) flushSubnormal(voltages_[static_cast<std::size_t>(i)]);
        for (int i = 0; i < table_->capacitorCount; ++i) {
            flushSubnormal(vPrev_[static_cast<std::size_t>(i)]);
            flushSubnormal(iPrev_[static_cast<std::size_t>(i)]);
        }
    }
    // Every state value, read-only (the tests' check of the flush).
    template <class F>
    void visitState(F&& f) const {
        for (double v : voltages_) f(v);
        for (double v : vPrev_) f(v);
        for (double v : iPrev_) f(v);
    }

    // An unknown node's voltage after the last step (0 at rest).
    double voltage(int node) const noexcept {
        return voltages_[static_cast<std::size_t>(node)];
    }

private:
    double terminal(int unknown, int input, const double* inputs) const noexcept {
        return unknown >= 0 ? voltages_[static_cast<std::size_t>(unknown)] : input >= 0 ? inputs[input] : 0.0;
    }

    const generated::SummingTable* table_ = nullptr;
    std::array<double, generated::kMaxSummingNodes> voltages_{};
    std::array<double, generated::kMaxSummingCapacitors> vPrev_{};
    std::array<double, generated::kMaxSummingCapacitors> iPrev_{};
};

}  // namespace acfx::a_type_encoder
