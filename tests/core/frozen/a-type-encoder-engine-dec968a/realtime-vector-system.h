// FROZEN COPY of core/labs/a-type-encoder/realtime-vector-system.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// realtime-vector-system.h: the reduced detector system (realtime-detector-system.h) on four
// lanes, one band each, and its elimination (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, "The AVX2 four-band path";
// design §4a).
//
// Models, lane by lane the scalar path's operations:
//   - VectorLaneConstants: each lane's band constants (the rails, the resistors' reciprocals, the
//     junction laws' parameters and limits), built once at prepare from the band's
//     DetectorElements (scalar code; an off lane holds band 1's, never read for a result);
//   - the junction laws: the rectifier's Is·(e^(v/nVt) − 1) + Isr·(e^(v/nrVt) − 1) and its
//     slope, Qn09's forward-active law (zero for vbe ≤ 0), each exponential by exp4 once for the
//     current and slope (the scalar path's expm1 and exp: the difference is under Is·2⁻⁵² ≈ 1e-24
//     A, ten orders under the string tables' absolute floor);
//   - the strings: when every running lane's terminal voltage is inside the fine table, the
//     table's cubic Hermite read with gathers (the same formula); otherwise each running lane's
//     own StringTable::eval (the coarse grids, the exact law, the non-finite case), counted in that
//     lane's stats exactly as the scalar path counts;
//   - the rows f and the Jacobian's structural entries, then solveDetectorJacobian6's elimination
//     with each lane's pivot checks in the same order: a lane's first bad pivot (zero or not
//     finite) is its singular row.
// Products with a reciprocal replace the scalar path's divisions by a resistance or a companion's k
// (a last-place difference, held to decision 2 by the tests, never to bits).
// Omits: rest mode (the engine never solves in it after prepare); the tp66 drive.
// Real-time: no allocation, locks or exceptions. Compiled only inside the vector region
//   (realtime-vector-lanes.h); V4 values never leave it.
// Reference: realtime-detector-system.h, realtime-detector-newton.h (solveDetectorJacobian6).

#include "core/frozen/a-type-encoder-engine-dec968a/realtime-detector-system.h"
#include "core/frozen/a-type-encoder-engine-dec968a/realtime-vector-lanes.h"

#include <array>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// Each lane's band constants (header), lane k at index k.
struct VectorLaneConstants {
    alignas(32) double rail38[4], rail32[4], eb[4];
    alignas(32) double r34i[4], r33i[4], r35i[4], r36i[4], r37[4], rbi[4], r40i[4], leaki[4];
    alignas(32) double rectIs[4], rectNvtI[4], rectG[4], rectIsr[4], rectNrvtI[4], rectGr[4];
    alignas(32) double qIs[4], qNfvtI[4], qGc[4], qBf[4], qIse[4], qNevtI[4], qGe[4];
    std::array<JunctionLimit, 4> rectLimit{}, vbeLimit{};
};

inline VectorLaneConstants vectorLaneConstants(const std::array<const DetectorElements*, 4>& bands) noexcept {
    VectorLaneConstants c{};
    for (std::size_t k = 0; k < 4; ++k) {
        const DetectorElements& e = *bands[k];
        c.rail38[k] = e.rail38;
        c.rail32[k] = e.rail32;
        c.eb[k] = e.theveninEb;
        c.r34i[k] = 1.0 / e.r34;
        c.r33i[k] = 1.0 / e.r33;
        c.r35i[k] = 1.0 / e.r35;
        c.r36i[k] = 1.0 / e.r36;
        c.r37[k] = e.r37;
        c.rbi[k] = 1.0 / e.rb;
        c.r40i[k] = 1.0 / e.r40;
        c.leaki[k] = 1.0 / e.leakOhm;
        const double nvt = e.rectifier.n * e.rectifier.Vt, nrvt = e.rectifier.nr * e.rectifier.Vt;
        c.rectIs[k] = e.rectifier.Is;
        c.rectNvtI[k] = 1.0 / nvt;
        c.rectG[k] = e.rectifier.Is / nvt;
        c.rectIsr[k] = e.rectifier.Isr;
        c.rectNrvtI[k] = 1.0 / nrvt;
        c.rectGr[k] = e.rectifier.Isr / nrvt;
        const double nfvt = e.qn09.nf * e.qn09.Vt, nevt = e.qn09.ne * e.qn09.Vt;
        c.qIs[k] = e.qn09.Is;
        c.qNfvtI[k] = 1.0 / nfvt;
        c.qGc[k] = e.qn09.Is / nfvt;
        c.qBf[k] = e.qn09.bf;
        c.qIse[k] = e.qn09.Ise;
        c.qNevtI[k] = 1.0 / nevt;
        c.qGe[k] = e.qn09.Ise / nevt;
        c.rectLimit[k] = e.rectifierLimit;
        c.vbeLimit[k] = e.vbeLimit;
    }
    return c;
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a

#if ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH

ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_BEGIN

namespace acfx::frozen::a_type_encoder_engine_dec968a::lanes {

// One sample's per-lane companions (each lane's StepMode), loaded per sample.
struct VectorCompanions {
    V4 k09i, base09, k08i, base08, r10i, base10, k06i, base06;
};

struct VectorBranch {
    V4 current, conductance;
};

// The rectifier junction law per lane (header).
inline VectorBranch rectifier4(const VectorLaneConstants& c, V4 v) noexcept {
    const V4 one = splat(1.0);
    const V4 e = exp4(_mm256_mul_pd(v, load(c.rectNvtI)));
    VectorBranch b{_mm256_mul_pd(load(c.rectIs), _mm256_sub_pd(e, one)), _mm256_mul_pd(load(c.rectG), e)};
    const V4 isr = load(c.rectIsr);
    const V4 hasIsr = ne(isr, _mm256_setzero_pd());
    if (bits(hasIsr) != 0) {
        const V4 er = exp4(_mm256_mul_pd(v, load(c.rectNrvtI)));
        b.current = select(hasIsr, fma(isr, _mm256_sub_pd(er, one), b.current), b.current);
        b.conductance = select(hasIsr, fma(load(c.rectGr), er, b.conductance), b.conductance);
    }
    return b;
}

struct VectorBjt {
    V4 iB, iE, gB, gE;
};

// Qn09's forward-active law per lane, zero where vbe ≤ 0 (header).
inline VectorBjt qn09Law4(const VectorLaneConstants& c, V4 vbe) noexcept {
    const V4 one = splat(1.0), zero = _mm256_setzero_pd();
    const V4 on = gt(vbe, zero);
    const V4 eC = exp4(_mm256_mul_pd(vbe, load(c.qNfvtI)));
    const V4 eE = exp4(_mm256_mul_pd(vbe, load(c.qNevtI)));
    const V4 iC = _mm256_mul_pd(load(c.qIs), _mm256_sub_pd(eC, one));
    const V4 gC = _mm256_mul_pd(load(c.qGc), eC);
    const V4 bf = load(c.qBf);
    const V4 iB = fma(load(c.qIse), _mm256_sub_pd(eE, one), _mm256_div_pd(iC, bf));
    const V4 gB = fma(load(c.qGe), eE, _mm256_div_pd(gC, bf));
    return VectorBjt{select(on, iB, zero), select(on, _mm256_add_pd(iC, iB), zero), select(on, gB, zero),
                     select(on, _mm256_add_pd(gC, gB), zero)};
}

// A string's current and slope per lane (header): the fine table's read when every running lane
// is inside it, else each running lane's own eval (counted in its stats); `running` the lanes'
// bits, stats[k] lane k's counters (null for a lane not running).
inline VectorBranch string4(const StringTable& table, V4 v, int running, const std::array<StringTableStats*, 4>& stats) noexcept {
    const UniformStringGrid& g = table.fineGrid();
    const V4 inside = andMask(le(splat(g.low()), v), le(v, splat(g.high())));
    if ((bits(inside) & running) != running) {
        alignas(32) double vs[4], cur[4] = {0.0, 0.0, 0.0, 0.0}, slope[4] = {0.0, 0.0, 0.0, 0.0};
        store(vs, v);
        beforeScalarCall();
        for (int k = 0; k < 4; ++k) {
            if ((running >> k & 1) == 0) continue;
            const StringLawSample s = table.eval(vs[k], *stats[static_cast<std::size_t>(k)]);
            cur[k] = s.current;
            slope[k] = s.conductance;
        }
        return VectorBranch{load(cur), load(slope)};
    }
    const V4 step = splat(g.step());
    const V4 x = _mm256_div_pd(_mm256_sub_pd(v, splat(g.low())), step);
    // The segment: ⌊x⌋, at most the last segment; NaN-safe and in bounds for a lane not running.
    const V4 kd = _mm256_min_pd(_mm256_floor_pd(_mm256_max_pd(x, _mm256_setzero_pd())), splat(static_cast<double>(g.lastNode() - 1)));
    const __m128i k0 = _mm256_cvttpd_epi32(kd);
    const __m128i k1 = _mm_add_epi32(k0, _mm_set1_epi32(1));
    const V4 y0 = _mm256_i32gather_pd(g.currentData(), k0, 8), y1 = _mm256_i32gather_pd(g.currentData(), k1, 8);
    const V4 m0 = _mm256_mul_pd(_mm256_i32gather_pd(g.slopeData(), k0, 8), step);
    const V4 m1 = _mm256_mul_pd(_mm256_i32gather_pd(g.slopeData(), k1, 8), step);
    const V4 t = _mm256_sub_pd(x, kd), t2 = _mm256_mul_pd(t, t), t3 = _mm256_mul_pd(t2, t);
    const V4 two = splat(2.0), three = splat(3.0), one = splat(1.0);
    const V4 h00 = _mm256_add_pd(fnma(three, t2, _mm256_mul_pd(two, t3)), one);
    const V4 h10 = _mm256_add_pd(fnma(two, t2, t3), t);
    const V4 h01 = fnma(two, t3, _mm256_mul_pd(three, t2));
    const V4 h11 = _mm256_sub_pd(t3, t2);
    const V4 current = fma(h11, m1, fma(h01, y1, fma(h10, m0, _mm256_mul_pd(h00, y0))));
    const V4 six = splat(6.0), four = splat(4.0);
    const V4 d00 = _mm256_mul_pd(six, _mm256_sub_pd(t2, t));
    const V4 d10 = _mm256_add_pd(fnma(four, t, _mm256_mul_pd(three, t2)), one);
    const V4 d11 = fnma(two, t, _mm256_mul_pd(three, t2));
    const V4 slope = _mm256_div_pd(fma(d11, m1, fnma(d00, y1, fma(d10, m0, _mm256_mul_pd(d00, y0)))), step);
    return VectorBranch{current, slope};
}

// The six rows and the Jacobian's structural entries (aRC: row R, column C), per lane.
struct VectorRows {
    V4 f[6];
    V4 a00, a02, a05, a11, a12, a15, a20, a21, a22, a23, a32, a33, a34, a43, a44, a45, a54, a55;
    V4 fd1, fd2, fvbe;
};

// The rows at the lanes' iterates (header): nodes n[0..5], junctions j[0..2], the drive and its
// slope per lane.
inline void evaluateRows4(VectorRows& r, const VectorLaneConstants& c, const VectorCompanions& m, const StringTables& tables,
                          const V4 (&n)[6], const V4 (&j)[3], V4 drive, V4 driveSlope, int running,
                          const std::array<StringTableStats*, 4>& stats) noexcept {
    const V4 a1 = n[0], a2 = n[1], p = n[2], q = n[3], t = n[4], l = n[5];
    r.fd1 = _mm256_sub_pd(j[0], _mm256_sub_pd(a1, p));
    r.fd2 = _mm256_sub_pd(j[1], _mm256_sub_pd(a2, p));
    r.fvbe = _mm256_sub_pd(j[2], _mm256_sub_pd(q, t));
    const VectorBranch r1 = rectifier4(c, j[0]), r2 = rectifier4(c, j[1]);
    const VectorBjt qn = qn09Law4(c, j[2]);
    const V4 pq = _mm256_sub_pd(p, q), tl = _mm256_sub_pd(t, l);
    const VectorBranch pre = string4(tables.preTable(), pq, running, stats);
    const VectorBranch att = string4(tables.attackTable(), tl, running, stats);
    const VectorBranch rel = string4(tables.releaseTable(), _mm256_sub_pd(l, t), running, stats);
    const V4 r34i = load(c.r34i), r33i = load(c.r33i), r35i = load(c.r35i), r36i = load(c.r36i);
    const V4 rbi = load(c.rbi), r40i = load(c.r40i), leaki = load(c.leaki), rail38 = load(c.rail38);
    // Anode 1 and anode 2.
    r.f[0] = _mm256_add_pd(fma(r1.conductance, r.fd1, _mm256_sub_pd(_mm256_mul_pd(_mm256_sub_pd(rail38, a1), r34i), r1.current)),
                           _mm256_mul_pd(_mm256_sub_pd(_mm256_sub_pd(drive, a1), m.base09), m.k09i));
    r.a00 = _mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_setzero_pd(), r34i), r1.conductance), m.k09i);
    r.a02 = r1.conductance;
    r.a05 = _mm256_mul_pd(driveSlope, m.k09i);
    const V4 negDrive = _mm256_sub_pd(_mm256_setzero_pd(), drive);
    r.f[1] = _mm256_add_pd(fma(r2.conductance, r.fd2, _mm256_sub_pd(_mm256_mul_pd(_mm256_sub_pd(rail38, a2), r33i), r2.current)),
                           _mm256_mul_pd(_mm256_sub_pd(_mm256_sub_pd(negDrive, a2), m.base08), m.k08i));
    r.a11 = _mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_setzero_pd(), r33i), r2.conductance), m.k08i);
    r.a12 = r2.conductance;
    r.a15 = _mm256_sub_pd(_mm256_setzero_pd(), _mm256_mul_pd(driveSlope, m.k08i));
    // tp67.
    const V4 g36 = _mm256_add_pd(r36i, pre.conductance);
    r.f[2] = _mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_add_pd(r1.current, r2.current),
                                                                                           _mm256_mul_pd(_mm256_sub_pd(p, load(c.rail32)), r35i)),
                                                                             _mm256_mul_pd(pq, r36i)),
                                                               pre.current),
                                                 _mm256_mul_pd(r1.conductance, r.fd1)),
                                   _mm256_mul_pd(r2.conductance, r.fd2));
    r.a20 = r1.conductance;
    r.a21 = r2.conductance;
    r.a22 = _mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_setzero_pd(), r1.conductance), r2.conductance), r35i), g36);
    r.a23 = g36;
    // tp66.
    r.f[3] = _mm256_sub_pd(fma(qn.gB, r.fvbe, _mm256_sub_pd(_mm256_add_pd(_mm256_mul_pd(pq, r36i), pre.current), qn.iB)),
                           _mm256_mul_pd(_mm256_sub_pd(q, m.base10), m.r10i));
    r.a32 = g36;
    r.a33 = _mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_setzero_pd(), g36), qn.gB), m.r10i);
    r.a34 = qn.gB;
    // tp65.
    const V4 gl = _mm256_add_pd(_mm256_add_pd(r40i, att.conductance), rel.conductance);
    r.f[4] = fnma(qn.gE, r.fvbe,
                  _mm256_add_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(qn.iE, _mm256_mul_pd(_mm256_sub_pd(t, load(c.eb)), rbi)),
                                                            _mm256_mul_pd(tl, r40i)),
                                              att.current),
                                rel.current));
    r.a43 = qn.gE;
    r.a44 = _mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_setzero_pd(), qn.gE), rbi), gl);
    r.a45 = gl;
    // The line.
    r.f[5] = _mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_add_pd(_mm256_mul_pd(tl, r40i), att.current), rel.current),
                                         _mm256_mul_pd(l, leaki)),
                           _mm256_mul_pd(_mm256_sub_pd(l, m.base06), m.k06i));
    r.a54 = gl;
    r.a55 = _mm256_sub_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_setzero_pd(), gl), leaki), m.k06i);
}

// A lane's bad pivot: zero or not finite.
inline V4 badPivot(V4 pivot) noexcept {
    return andNotMask(andMask(ne(pivot, _mm256_setzero_pd()), isFinite(pivot)), _mm256_castsi256_pd(_mm256_set1_epi64x(-1)));
}

// Records the lanes in `running` (not yet failed) whose pivot is bad, at this row.
inline void checkPivot(V4 pivot, int row, int running, int& failed, std::array<int, 4>& pivotRow) noexcept {
    const int now = bits(badPivot(pivot)) & running & ~failed;
    for (int k = 0; k < 4; ++k)
        if (now >> k & 1) pivotRow[static_cast<std::size_t>(k)] = row;
    failed |= now;
}

// solveDetectorJacobian6's elimination per lane on r (overwritten), x = J⁻¹·(−f). pivotRow[k] is
// set to lane k's first bad row for a lane in `running` whose pivot fails; returns those lanes' bits.
inline int solveRows4(VectorRows& r, V4 (&x)[6], int running, std::array<int, 4>& pivotRow) noexcept {
    V4 b[6];
    for (std::size_t i = 0; i < 6; ++i) b[i] = _mm256_sub_pd(_mm256_setzero_pd(), r.f[i]);
    int failed = 0;
    const V4 one = splat(1.0);
    checkPivot(r.a00, 0, running, failed, pivotRow);
    V4 m = _mm256_mul_pd(r.a20, _mm256_div_pd(one, r.a00));
    r.a22 = fnma(m, r.a02, r.a22);
    V4 a25 = _mm256_sub_pd(_mm256_setzero_pd(), _mm256_mul_pd(m, r.a05));
    b[2] = fnma(m, b[0], b[2]);
    checkPivot(r.a11, 1, running, failed, pivotRow);
    m = _mm256_mul_pd(r.a21, _mm256_div_pd(one, r.a11));
    r.a22 = fnma(m, r.a12, r.a22);
    a25 = fnma(m, r.a15, a25);
    b[2] = fnma(m, b[1], b[2]);
    checkPivot(r.a22, 2, running, failed, pivotRow);
    m = _mm256_mul_pd(r.a32, _mm256_div_pd(one, r.a22));
    r.a33 = fnma(m, r.a23, r.a33);
    V4 a35 = _mm256_sub_pd(_mm256_setzero_pd(), _mm256_mul_pd(m, a25));
    b[3] = fnma(m, b[2], b[3]);
    checkPivot(r.a33, 3, running, failed, pivotRow);
    m = _mm256_mul_pd(r.a43, _mm256_div_pd(one, r.a33));
    r.a44 = fnma(m, r.a34, r.a44);
    r.a45 = fnma(m, a35, r.a45);
    b[4] = fnma(m, b[3], b[4]);
    checkPivot(r.a44, 4, running, failed, pivotRow);
    m = _mm256_mul_pd(r.a54, _mm256_div_pd(one, r.a44));
    r.a55 = fnma(m, r.a45, r.a55);
    b[5] = fnma(m, b[4], b[5]);
    checkPivot(r.a55, 5, running, failed, pivotRow);
    x[5] = _mm256_div_pd(b[5], r.a55);
    x[4] = _mm256_div_pd(fnma(r.a45, x[5], b[4]), r.a44);
    x[3] = _mm256_div_pd(fnma(a35, x[5], fnma(r.a34, x[4], b[3])), r.a33);
    x[2] = _mm256_div_pd(fnma(a25, x[5], fnma(r.a23, x[3], b[2])), r.a22);
    x[1] = _mm256_div_pd(fnma(r.a15, x[5], fnma(r.a12, x[2], b[1])), r.a11);
    x[0] = _mm256_div_pd(fnma(r.a05, x[5], fnma(r.a02, x[2], b[0])), r.a00);
    return failed;
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a::lanes

ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_END

#endif  // ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH
