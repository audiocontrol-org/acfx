#pragma once

#include "primitives/circuit/components.h"
#include "primitives/circuit/mna/mna-assembler.h"
#include "primitives/circuit/mna/mna-system.h"
#include "primitives/circuit/models/companion.h"
#include "primitives/circuit/models/diode.h"
#include "primitives/circuit/netlist.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>
#include <string>
#include <variant>

// NewtonSolver — the nonlinear outer loop that drives the linear MnaSystem to a
// self-consistent operating point (contracts/newton-solver.md; data-model.md
// "NewtonSolver"). Each iteration linearizes every diode into a Norton
// companion, composes those companions over the caller's base supply, refreshes
// and solves the MNA system once (coupled multi-diode), damps the new junction
// biases through pnjlim, and gates convergence on max|Δv| < voltageTol.
//
// Two-phase surface, mirroring MnaAssembler (D4):
//   - plan(nl, assembler, sys) : the THROWING, once-per-topology pass. Delegates
//     branch allocation + topology validation to MnaAssembler::plan, then scans
//     the netlist once to record the diode component indices and the
//     per-component is-diode mask. Off the hot path.
//   - solve(...) : the throw-free, allocation-free hot path. Runs the Newton
//     iteration. A precondition violation (solve() before plan()) is surfaced
//     deterministically BY VALUE, never as UB (S10).
//
// RT-safety (Principle VI): every buffer is a fixed-capacity std::array sized by
// the template parameters — zero heap on solve(); no locks. No fallbacks
// (Principle V): plan() throws on an unrepresentable netlist; solve() never
// fabricates an output, returning converged == false on singular/non-converged.
//
// This header lands the TYPE SURFACE + construction validation + two-phase
// plan() + read accessors + the pre-plan solve() guard. The Newton iteration
// loop itself is the next increment (T006/US1); solve() is a marked placeholder.
//
// C++17, standard library only; no platform or component-graphics headers.
// double throughout.

namespace acfx::newton {

// The per-solve result value returned by solve() (data-model.md "NewtonStatus";
// contract Types). `converged == false` is a legitimate, surfaced outcome, NOT
// an error: when false, the node voltages left in the MnaSystem are the last
// (non-converged) iterate and must not be trusted as a physical answer.
struct NewtonStatus {
    bool   converged      = false;  // max|Δv| < voltageTol within the bound?
    int    iterations     = 0;      // iterations consumed (≤ maxIterations)
    double voltageResidual = 0.0;   // final max|Δv| across diode biases (V)
    double currentResidual = 0.0;   // final |ΔI_total| of diode current (A)
};

template <int MaxNodes, int MaxComponents, int MaxBranches>
class NewtonSolver {
public:
    static_assert(MaxNodes >= 1, "NewtonSolver requires MaxNodes >= 1 (ground)");
    static_assert(MaxComponents >= 1,
                  "NewtonSolver requires MaxComponents >= 1");
    static_assert(MaxBranches >= 0, "NewtonSolver requires MaxBranches >= 0");
    // topoSig() folds an OpAmp's 3 terminals + kind into an unsigned long long in
    // base (MaxNodes+1); the collision-free guarantee the plan-drift guard relies
    // on holds only while that positional encoding cannot wrap 64 bits. 1e6 nodes
    // gives ~8·(1e6)³ ≈ 8e18 < 2^64, with headroom; a real circuit's MaxNodes is
    // orders smaller (MnaSystem's O(MaxNodes²) matrix bounds it far below this).
    static_assert(MaxNodes <= 1000000,
                  "NewtonSolver requires MaxNodes <= 1e6 so topoSig cannot overflow");

    // Solver-internal companion adapter handed to MnaAssembler::refresh
    // (data-model.md "ComposedCompanionSupply"). Satisfies MNA's CompanionSupply
    // contract — `Companion at(int) const noexcept` — by returning Newton's
    // per-iteration diode companion at diode component indices and delegating to
    // the caller's base supply everywhere else. O(1), noexcept, allocation-free.
    // Nested so it names the enclosing MaxComponents for the array sizes.
    template <class Base>
    struct ComposedCompanionSupply {
        const Base& base;
        const std::array<Companion, MaxComponents>& diodeCompanion;
        const std::array<bool, MaxComponents>& isDiode;

        Companion at(int i) const noexcept {
            return isDiode[static_cast<std::size_t>(i)]
                       ? diodeCompanion[static_cast<std::size_t>(i)]
                       : base.at(i);
        }
    };

    // Construction (contract C1/C2). Defaults are the lab-validated values;
    // callers may tighten. Off the hot path, so an out-of-domain configuration
    // throws std::invalid_argument rather than degrading silently (Principle V):
    // the solver MUST NEVER retune these to mask a non-converging case.
    explicit NewtonSolver(int maxIterations = 50, double voltageTol = 1e-9,
                          double currentTol = 1e-12)
        : maxIterations_(maxIterations),
          voltageTol_(voltageTol),
          currentTol_(currentTol) {
        if (maxIterations < 1) {
            throw std::invalid_argument(
                "NewtonSolver: maxIterations must be >= 1 (got " +
                std::to_string(maxIterations) + ")");
        }
        if (!(voltageTol > 0.0)) {
            throw std::invalid_argument(
                "NewtonSolver: voltageTol must be > 0 (got " +
                std::to_string(voltageTol) + ")");
        }
        if (!(currentTol > 0.0)) {
            throw std::invalid_argument(
                "NewtonSolver: currentTol must be > 0 (got " +
                std::to_string(currentTol) + ")");
        }
    }

    // Plan phase (contract P1/P2/P3): delegate branch allocation + topology
    // validation to MnaAssembler::plan (throw-permitted, off the hot path), then
    // scan the netlist ONCE to record the diode component indices and the
    // per-component is-diode mask. Performs no diode physics and no solve.
    // Re-plannable: the mask/count are reset at the top of the scan.
    void plan(const Netlist<MaxNodes, MaxComponents>& nl,
              mna::MnaAssembler<MaxNodes, MaxComponents, MaxBranches>& assembler,
              mna::MnaSystem<MaxNodes, MaxBranches>& sys) {
        // Invalidate this solver's plan state BEFORE the throwing delegation
        // (AUDIT-20260708-01): MnaAssembler::plan clears its own branch map first
        // and may then throw (over-capacity / out-of-range / degenerate netlist).
        // If it throws mid-re-plan, leaving planned_ == true here would let a
        // caller that catches the error enter solve() with stale Newton topology
        // and a half-cleared assembler — an inconsistent two-object state. So we
        // mark this solver unplanned first and only re-arm planned_ after the full
        // scan below succeeds; a failed plan() deterministically leaves the solver
        // unplanned (solve() then surfaces the S10 pre-plan guard by value).
        planned_ = false;
        diodeCount_ = 0;
        isDiode_.fill(false);

        // P1: branch allocation + MNA-specific topology validation (may throw).
        assembler.plan(nl, sys);

        // P2: single scan — record the diode topology AND a per-component kind
        // fingerprint (the variant discriminant) so solve() can reject a netlist
        // whose topology drifted from this plan (AUDIT-20260708-04/05).
        const auto components = nl.components();
        plannedComponentCount_ = static_cast<int>(components.size());
        for (std::size_t i = 0; i < components.size(); ++i) {
            componentTopoSig_[i] = topoSig(components[i]);
            const bool diode = acfx::isNonlinear(components[i]);
            isDiode_[i] = diode;
            if (diode) {
                // Validate the diode physics Newton will consume (off the hot
                // path, throw-permitted) — Is, n, Vt must be finite and > 0, else
                // Diode::evaluate divides by a zero/garbage vte() and stamps an
                // inf/NaN companion with no error (Principle V — no silent garbage;
                // mirrors MnaAssembler's degenerate-resistor rejection).
                validateDiode(std::get<acfx::Diode>(components[i]), i);
                diodeComponentIndex_[static_cast<std::size_t>(diodeCount_)] =
                    static_cast<int>(i);
                ++diodeCount_;
            }
        }

        planned_ = true;
    }

    // True once plan() has run (two-phase guard; contract P2/S10).
    bool planned() const noexcept { return planned_; }

    // Number of diodes recorded by the last plan() scan (contract P2).
    int diodeCount() const noexcept { return diodeCount_; }

    // Per-component is-diode mask read accessor (contract P2). Out-of-range
    // indices are not diodes.
    bool isDiodeComponent(int i) const noexcept {
        return i >= 0 && i < MaxComponents &&
               isDiode_[static_cast<std::size_t>(i)];
    }

    // Solve phase (contract S1–S10): the throw-free, allocation-free hot path.
    //
    // Runs the Newton–Raphson outer loop. Each iteration linearizes every diode
    // into a Norton companion (S1), composes those over the caller's fixed base
    // supply (S2), refreshes and solves the coupled MNA system once (S3), damps
    // the new junction biases through pnjlim (S4), and gates convergence on
    // max|Δv| < voltageTol only (S5); currentResidual is reported, never gated.
    // A singular solve (S7) or exhausted bound returns converged == false with
    // the last iterate left in `sys`. Zero diodes → exactly one linear solve
    // (S6). All scratch is fixed-capacity member arrays — zero heap (S10).
    template <class BaseCompanionSupply>
    NewtonStatus solve(
        const Netlist<MaxNodes, MaxComponents>& nl,
        const BaseCompanionSupply& base,
        const std::array<double, MaxNodes>& initialNodeVoltages,
        mna::MnaAssembler<MaxNodes, MaxComponents, MaxBranches>& assembler,
        mna::MnaSystem<MaxNodes, MaxBranches>& sys) noexcept {
        // The throw-free contract (S10) is compile-encoded here: the base supply's
        // at() is required noexcept (static_assert below), every callee on this
        // path is noexcept, and the topology guard makes the std::get<Diode> calls
        // provably safe — so any escaping exception is a broken invariant caught by
        // std::terminate (fail-fast), never silent propagation into the audio path.
        static_assert(
            noexcept(std::declval<const BaseCompanionSupply&>().at(0)),
            "BaseCompanionSupply::at(int) must be noexcept — it is called on the "
            "RT-safe hot path through a noexcept ComposedCompanionSupply::at");

        // S10 pre-plan guard: solve() before plan() is a precondition violation.
        // Surface it deterministically BY VALUE — throw-free, allocation-free,
        // and distinguishable from a real non-converged solve (which always runs
        // iterations >= 1, cf. S6) — never as UB.
        if (!planned_) {
            return NewtonStatus{};
        }

        // The `assembler` (and its `sys`) MUST be the pair this solver planned
        // against. An unplanned/mismatched MnaAssembler carries a zero-initialized
        // branch map (branchOf_ == 0, NOT the kNoBranch = -1 sentinel plan() sets),
        // so refresh() would stamp a branch-bearing element (VoltageSource/OpAmp)
        // into a bogus row and MnaSystem would return a SILENTLY WRONG "converged"
        // solve — refresh()'s own `assert(planned_)` is compiled out under -DNDEBUG
        // (the release/RT build). Surface that precondition violation by value, not
        // a fabricated output (Principle V — no silent fallback).
        if (!assembler.planned()) {
            return NewtonStatus{};
        }

        // Cheap immutable span; cache once (no allocation) — reused every pass.
        const auto components = nl.components();

        // Inconsistent-plan guard (AUDIT-20260708-02/04/05/06; contract S10): the
        // netlist handed to solve() must have the SAME topology plan() validated,
        // because MnaAssembler::refresh() stamps it through the FIXED plan (its
        // branch map + Newton's diode indices) on its noexcept hot path, which by
        // RT-safety design does NOT re-validate node ids. So any topology drift
        // from the plan is unsafe: a changed component count or kind leaves a stale
        // branch entry (and Newton's own std::get<Diode> could throw), and even a
        // SAME-kind change to a component's terminal node ids (AUDIT-06) would make
        // MnaSystem::stampConductance index its matrix with an unvalidated node id
        // — memory corruption, not a surfaced result. Reject ALL of it by value.
        //
        // The check is a per-component TOPOLOGY signature — kind (variant
        // discriminant) + every terminal node id, collision-free (see topoSig) —
        // plus the component count. Element VALUES (R, V, Is, companion, …) are
        // deliberately excluded: they may legitimately vary across refreshes; only
        // the topology is fixed at plan(). O(componentCount) once per solve, before
        // the loop, noexcept, no heap. Subsumes the earlier count/kind/diode-slot
        // checks: any drift fails the signature compare below and is surfaced as
        // NewtonStatus{converged=false, iterations=0}.
        if (static_cast<int>(components.size()) != plannedComponentCount_) {
            return NewtonStatus{};
        }
        for (std::size_t i = 0; i < components.size(); ++i) {
            if (topoSig(components[i]) != componentTopoSig_[i]) {
                return NewtonStatus{};
            }
        }

        // Reset per-solve scratch at the top (S8 statelessness): no state from a
        // prior solve leaks into this one.
        diodeCompanion_.fill(Companion{0.0, 0.0});
        prevBiasAK_.fill(0.0);

        // Seed each diode's junction bias from the initial node-voltage guess
        // (S9): vAK = V(anode) - V(cathode) at the guess. Ground (node 0) is the
        // dropped reference and is ALWAYS 0 — the guess entry at index 0 is
        // documented "ignored" (S9), and MnaSystem::nodeVoltage() special-cases
        // ground to 0 too, so we mirror that here rather than trust a caller's
        // (possibly garbage/NaN) initialNodeVoltages[0].
        const auto nodeGuess = [&initialNodeVoltages](NodeId n) noexcept {
            return n == acfx::kGround
                       ? 0.0
                       : initialNodeVoltages[static_cast<std::size_t>(n)];
        };
        for (int d = 0; d < diodeCount_; ++d) {
            const std::size_t c =
                static_cast<std::size_t>(diodeComponentIndex_[
                    static_cast<std::size_t>(d)]);
            const auto& diode = std::get<acfx::Diode>(components[c]);
            const double rawSeed =
                nodeGuess(diode.anode) - nodeGuess(diode.cathode);
            // A non-finite (NaN/inf) warm start is malformed input, not a physical
            // operating point — surface it by value (Principle V), never let it
            // reach Diode::evaluate (which would stamp an inf/NaN companion).
            if (!std::isfinite(rawSeed)) {
                return NewtonStatus{};
            }
            // Apply pnjlim to the FIRST iterate too: Diode::evaluate does not clamp
            // the exponential (it relies on the limiter), so an extreme forward
            // warm start must be damped BEFORE the first evaluate(), exactly as it
            // is between iterations. Limiting from vOld = 0 bounds a large forward
            // seed onto the diode's log scale without moving the fixed point (the
            // limiter is inactive for a normal below-Vcrit warm start).
            prevBiasAK_[c] = diode.limitJunctionVoltage(rawSeed, 0.0);
        }

        NewtonStatus status{};
        for (int iter = 0; iter < maxIterations_; ++iter) {
            status.iterations = iter + 1;

            // (a) Linearize every diode at its current bias (S1, S3): one global
            // Norton step. The assembler consumes Companion{Geq,Ieq} as
            //   i(anode,cathode) = Geq·(V(a)-V(c)) - Ieq,
            // so matching the linearization I(v) ≈ I(vAK) + g·(v - vAK) gives
            // Geq = g and Ieq = g·vAK - I(vAK).
            for (int d = 0; d < diodeCount_; ++d) {
                const std::size_t c =
                    static_cast<std::size_t>(diodeComponentIndex_[
                        static_cast<std::size_t>(d)]);
                const auto& diode = std::get<acfx::Diode>(components[c]);
                const double vAK = prevBiasAK_[c];
                const DiodeSample s = diode.evaluate(vAK);
                diodeCompanion_[c] =
                    Companion{s.conductance, s.conductance * vAK - s.current};
            }

            // (b) Compose + refresh + solve once (S2, S3).
            ComposedCompanionSupply<BaseCompanionSupply> supply{
                base, diodeCompanion_, isDiode_};
            assembler.refresh(nl, supply, sys);
            if (!sys.solve()) {
                // S7 singular: surface by value — no throw, no gmin/substitution.
                status.converged = false;
                return status;
            }

            // (c) Read new biases, damp (pnjlim, S4), compute residuals.
            double maxDeltaV = 0.0;
            double currentResidual = 0.0;
            for (int d = 0; d < diodeCount_; ++d) {
                const std::size_t c =
                    static_cast<std::size_t>(diodeComponentIndex_[
                        static_cast<std::size_t>(d)]);
                const auto& diode = std::get<acfx::Diode>(components[c]);
                const double vOld = prevBiasAK_[c];
                const double vNewRaw = sys.nodeVoltage(diode.anode) -
                                       sys.nodeVoltage(diode.cathode);
                const double vNew = diode.limitJunctionVoltage(vNewRaw, vOld);
                maxDeltaV = std::max(maxDeltaV, std::fabs(vNew - vOld));
                // Report-only current residual (S5/FR-011) — never a gate.
                currentResidual = std::max(
                    currentResidual,
                    std::fabs(diode.evaluate(vNew).current -
                              diode.evaluate(vOld).current));
                prevBiasAK_[c] = vNew;
            }
            status.voltageResidual = maxDeltaV;
            status.currentResidual = currentResidual;

            // (d) Convergence gate on the VOLTAGE residual ONLY (S5, FR-011).
            // Zero diodes → maxDeltaV == 0 here, so a single linear solve
            // converges immediately (S6). The residual MUST be finite to count as
            // converged: without the std::isfinite guard a NaN residual would slip
            // through, because std::max(0.0, NaN) == 0.0 (NaN loses the compare),
            // so a NaN-poisoned solve would spuriously report converged == true
            // with NaN node voltages — a fabricated "success" (Principle V). A
            // non-finite residual instead falls through to the next iteration and,
            // failing to settle, is surfaced as converged == false at the bound.
            if (std::isfinite(maxDeltaV) && maxDeltaV < voltageTol_) {
                status.converged = true;
                break;
            }
        }

        return status;
    }

private:
    // Reject a degenerate diode at plan time (throw-permitted, off the hot path):
    // Is, n, Vt must be finite and strictly positive, else Diode::vte() = n·Vt is
    // 0/garbage and evaluate() feeds inf/NaN into the companion. Descriptive throw,
    // never a silent bad stamp (Principle V) — the diode analogue of
    // MnaAssembler::validateResistor.
    static void validateDiode(const Diode& d, std::size_t componentIndex) {
        const bool ok = std::isfinite(d.Is) && d.Is > 0.0 &&
                        std::isfinite(d.n) && d.n > 0.0 &&
                        std::isfinite(d.Vt) && d.Vt > 0.0;
        if (!ok) {
            throw std::invalid_argument(
                "NewtonSolver::plan: component " +
                std::to_string(componentIndex) +
                " is a degenerate diode (Is, n, Vt must be finite and > 0)");
        }
        // The solver models the Shockley law only (Diode::evaluate): a recombination
        // term or series resistance would be silently dropped, so it is refused.
        if (!d.isShockleyOnly()) {
            throw std::invalid_argument(
                "NewtonSolver::plan: component " +
                std::to_string(componentIndex) +
                " is a diode with a non-default Isr, nr or Rs; this solver models "
                "the Shockley law only");
        }
    }

    // Collision-free per-component TOPOLOGY signature: the variant discriminant
    // (kind) folded with every terminal node id in a positional base-(MaxNodes+1)
    // encoding. Two components with the same kind AND the same terminal node ids
    // (in the same order) produce the same value; ANY differing kind or node id
    // produces a different one — no hashing, no collisions for in-range ids
    // (node ids live in [0, MaxNodes)). Element VALUES are intentionally NOT
    // folded in: they may vary across refreshes; only topology is fingerprinted.
    // noexcept, allocation-free — used once per solve() to detect plan drift.
    static unsigned long long topoSig(const Component& c) noexcept {
        constexpr unsigned long long kBase =
            static_cast<unsigned long long>(MaxNodes) + 1ULL;
        unsigned long long sig = static_cast<unsigned long long>(c.index()) + 1ULL;
        const auto fold = [&sig](NodeId n) {
            sig = sig * kBase + static_cast<unsigned long long>(n + 1);
        };
        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, Resistor>) {
                    fold(e.a); fold(e.b);
                } else if constexpr (std::is_same_v<T, Capacitor>) {
                    fold(e.a); fold(e.b);
                } else if constexpr (std::is_same_v<T, Inductor>) {
                    fold(e.a); fold(e.b);
                } else if constexpr (std::is_same_v<T, VoltageSource>) {
                    fold(e.p); fold(e.n);
                } else if constexpr (std::is_same_v<T, CurrentSource>) {
                    fold(e.p); fold(e.n);
                } else if constexpr (std::is_same_v<T, Diode>) {
                    fold(e.anode); fold(e.cathode);
                } else if constexpr (std::is_same_v<T, OpAmp>) {
                    fold(e.inPlus); fold(e.inMinus); fold(e.out);
                }
            },
            c);
        return sig;
    }

    // ---- configuration (immutable after ctor; data-model.md) -----------------
    int    maxIterations_;
    double voltageTol_;
    double currentTol_;

    // ---- plan-time state (built once by plan(), off the hot path) ------------
    bool                             planned_    = false;
    int                              diodeCount_ = 0;
    std::array<int, MaxComponents>   diodeComponentIndex_{};
    std::array<bool, MaxComponents>  isDiode_{};
    // Per-component topology signature (kind + terminal node ids) + count so
    // solve() can reject a netlist whose topology drifted from the plan
    // (AUDIT-20260708-04/05/06) — full topology, values excluded.
    int                                          plannedComponentCount_ = 0;
    std::array<unsigned long long, MaxComponents> componentTopoSig_{};

    // ---- per-solve scratch (declared now; populated by T006) -----------------
    std::array<Companion, MaxComponents> diodeCompanion_{};
    std::array<double, MaxComponents>    prevBiasAK_{};
};

}  // namespace acfx::newton
