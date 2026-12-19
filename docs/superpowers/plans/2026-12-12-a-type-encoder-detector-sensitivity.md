# A-Type Encoder Detector Sensitivity (P8 option c) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Find out how much of the block model's 3 dB compression-onset offset (open question A1) the detector's Estimated elements account for. To do that, run the detector-gain correction and exponential diodes together, as sensitivities, against C3 stock gain and C6.

**Architecture:** Two pieces of code come first. The first is an exponential model of the remaining PWL diodes: the pre-integrator pair Dn04-Dn05 and the integrator's Dn06-Dn07 (attack) and Dn08 (release). The second is a compressor option that selects the diode law. A new script, `scripts/detector-sensitivity.ts`, then runs six fixed detector variants, which takes over the sensitivity section of `scripts/plausibility.ts`. Each variant gets C3's stock gain cells and C6 at 48 kHz. The script also records each variant's control voltage at the three cells of the possible audio-circuits request. No variant is scored, adopted or tuned.

**Tech Stack:** Bun, strict TypeScript, `bun test`, in `tools/a-type-encoder-research` (imports use `@/`).

**Spec:**
- The operator's P8 decision: option (c) first; the audio-circuits control-voltage request (b) only if a gap remains; the hybrid (a) not chosen now. It is recorded in `docs/a-type-encoder/research/README.md`, "Operator decisions", 2026-12-12, and argued in `docs/a-type-encoder/research/plausibility.md`, "What this means".
- The open question it serves: `docs/a-type-encoder/research/open-questions.md`, A1.
- The governing design record: `docs/superpowers/specs/2026-12-11-a-type-encoder-research-writeup-design.md`.

## Global Constraints

- **Sensitivities only.** A sensitivity is "not scored, not adopted, and not used to tune". No variant's parameters may be chosen or adjusted to fit C1-C6. The six variants below are fixed before any run.
- The detector-gain correction is exactly `10 ** (-0.97 / 20)` on the ideal amplifier gain (the Estimated −0.97 dB of `detector.md`). No other value is used.
- Diode laws come from the card values through `diodeModel` in `src/diode.ts` (1N914: IS, N, RS; SFD108: IS, N, RS, ISR, NR). Every diode is at SPICE TNOM, `THERMAL_VOLTAGE`.
- SFD108 restriction (audio-circuits `docs/cat22/devices.md`, "SFD108"): no claim about the detector's absolute threshold may rest on SFD108. The report and the docs say that the Dn07 law is a stand-in.
- Strict TypeScript: no `any`, no `as` casts, no `@ts-ignore`. Files stay within 500 lines. Use `@/` imports.
- No fallbacks or mock data outside tests. A solver that fails to converge or bracket throws, with the values it was given.
- No git hooks, and never `--no-verify`. Commit and push after each task. No AI/Claude attribution in commits.
- Never put `#` in Bash heredocs or multi-line quoted arguments: write commit messages with the Write tool and use `git commit -F`. Never use `sed` to write files. Prefer a script file to a complex one-liner.
- Long runs use `nohup … &` from a quick-returning call and must be resumable (the run cache in `src/run-cache.ts`). An agent polls with bounded waits and does not end its turn while a run is going.
- Do not read, list, copy or quote anything from the cat22-sources repository (`/Users/orion/work/audio-circuits-work/cat22-sources`).
- Never call anything "production-ready". No temporal project-management terms. No baseless statistics.

## Review Focus

1. **Reverse bias and zero bias on a diode pair.** Both the release diode and the attack pair spend most of the time reverse biased or near 0 V, and the solve must stay finite and continuous there. The test is in Task 1, `diodePair: current and voltage are inverse across reverse, zero and forward bias`.
2. **Region switching in the exponential integrator.** When Qn09 cuts off on a large release step, tp65 must not fall below tp66, and an active step must not need a negative emitter current. The test is in Task 1, `exponentialIntegratorStep: region conditions hold on attack and release steps`.
3. **The exponential-rectifier path stays bit-identical through the refactor.** Moving from `rectifier` to `diodeLaw` must not change the earlier sensitivity's figures. Two checks cover it: the Task 2 test `diodeLaw "exponential-rectifier" equals the pre-refactor rectifier path sample for sample`, and the Task 3 check that the two single variants reproduce their published figures.
4. **Zero input stays at rest with every diode law.** A drift would pass for compression. The test is in Task 2, `every diode law holds the control voltage at baseline with zero input`.
5. **A cache from another model is never reused.** Adding a src file changes `modelFingerprint()`, so every cache starts afresh. Task 3 verifies that the run starts new cache files, not old ones.

---

### Task 1: Exponential diode pairs, pre-integrator network and integrator

**Files:**
- Create: `tools/a-type-encoder-research/src/detector-exp-network.ts`
- Modify: `tools/a-type-encoder-research/src/detector-exp.ts`. `exponentialPreIntegratorStep` takes the pre-integrator network as a parameter; the existing PWL `preNetwork` stays as the default.
- Test: `tools/a-type-encoder-research/test/detector-exp-network.test.ts`

**Interfaces:**
- Consumes:
  - `diodeModel`, `diodeCurrent`, `THERMAL_VOLTAGE` and `DiodeType` from `src/diode.ts`;
  - `DetectorCircuit` and `DetectorState` from `src/detector-step.ts`;
  - `ExponentialRectifier` from `src/detector-exp.ts`.
- Produces:
  - `export interface DiodePair { voltage(i: number): number; current(v: number): number; conductance(v: number): number }`. Two diodes in series, forward from the first to the second. Each diode includes its RS.
  - `export function diodePair(a: DiodeType, b: DiodeType): DiodePair`.
  - `export type PreNetwork = (c: DetectorCircuit, p: number, base: number, k: number) => { i: number; di: number }`. This is the current into Rn37 and Cn10 for a relative tp67 voltage p, and its derivative in p. It has the same contract as the existing `preNetwork` in `detector-exp.ts`.
  - `export function exponentialPreNetwork(pair: DiodePair): PreNetwork`.
  - `export interface IntegratorDiodes { attack: DiodePair; release: DiodePair }`.
  - `export function integratorDiodes(): IntegratorDiodes`. attack is `diodePair("1N914", "SFD108")`. release is the single 1N914, Dn08, as a pair with a zero second element. Alternatively, `DiodePair` gains `single(type)`, the implementer's choice, as long as the release law is one 1N914 with RS.
  - `export function exponentialIntegratorStep(c: DetectorCircuit, d: IntegratorDiodes, prev: DetectorState, tp66: number, h: number): { line: number; i06: number; tp65: number; qn09Active: boolean }`. It has the same contract as `integratorStep` in `src/detector-step.ts`, and also returns the tp65 it used and the Qn09 region. The compressor uses only line and i06.
  - In `detector-exp.ts`: `exponentialPreIntegratorStep(c, r, prev, s, h, pre: PreNetwork = pwlPreNetwork)`. Export the existing function under the name `pwlPreNetwork`.

The equations, which the signatures do not settle:

- **A pair.** `voltage(i)` is `Vj_a(i) + Vj_b(i) + (RS_a + RS_b)·i`, where `Vj(i)` inverts the junction law `diodeCurrent`. It is defined for i above minus the smaller of the two saturation currents (IS + ISR). `current(v)` solves `voltage(i) = v` for i by Newton safeguarded by a bracket (the `rtsafe` pattern already in `detector-exp.ts`), to 1e-13 V. `conductance(v)` is `1 / voltage'(i)` at that i.
- **The pre-integrator network.** Rn36 is in parallel with the Dn04-Dn05 pair, `diodePair("1N914", "1N914")`, and that pair is in series with Rn37 and Cn10 (the trapezoidal history `base`, `k = h/(2·Cn10)`). The current i satisfies `i = x/Rn36 + pair.current(x)` with `x = p − base − (k + Rn37)·i`. This is monotone in i: solve it to 1e-13 A. Then `di/dp = gx / (1 + gx·(k + Rn37))`, with `gx = 1/Rn36 + pair.conductance(x)`.
- **The integrator.** The Cn06 current is `i(tp65, line) = (tp65 − line)/Rn40 + attack.current(tp65 − line) − release.current(line − tp65)`, and `line = base + k·i`, with `k = h/(2·Cn06)`.
  - **Qn09 active.** tp65 = tp66. Solve the scalar equation for line, which is monotone. The step is consistent if `(tp66 − c.eb)/c.rb + i ≥ −1e-12`: the follower sources current.
  - **Qn09 cut off.** tp65 satisfies `(c.eb − tp65)/c.rb = i(tp65, line)`. Solve tp65 for a given line by a scalar solve, inside the scalar solve for line. The step is consistent if `tp65 ≥ tp66 − 1e-12`.
  - Try active first, then cut off. Throw if neither is consistent; the message carries tp66 and prev.line.

- [ ] **Step 1: Write the failing tests** in `test/detector-exp-network.test.ts`:

```ts
describe("exponential detector network (sensitivity)", () => {
  test("diodePair: current and voltage are inverse across reverse, zero and forward bias", () => {
    for (const pair of [diodePair("1N914", "1N914"), diodePair("1N914", "SFD108")]) {
      for (const v of [-5, -0.5, -1e-6, 0, 1e-6, 0.3, 0.8, 1.2, 1.6]) {
        const i = pair.current(v);
        expect(Number.isFinite(i)).toBe(true);
        expect(Math.abs(pair.voltage(i) - v)).toBeLessThan(1e-12);
      }
      expect(Math.abs(pair.current(0))).toBeLessThan(1e-18);
      expect(pair.conductance(0.8)).toBeGreaterThan(pair.conductance(0.3));
    }
  });

  test("diodePair: a 1N914 pair at 0.1 mA drops twice one junction plus both RS", () => {
    const m = diodeModel("1N914");
    const pair = diodePair("1N914", "1N914");
    const v = pair.voltage(1e-4);
    // vj is found by bisection on diodeCurrent(m, vj) = 1e-4 inside the test.
    expect(Math.abs(v - (2 * vj + 2 * m.rs * 1e-4))).toBeLessThan(1e-9);
  });

  test("exponentialPreNetwork: at small currents it matches Rn36 alone", () => {
    // p = 1e-4 V, base = 0, k = H/(2·Cn10), band 1: i within 1e-6 relative of p/(Rn36 + k + Rn37).
  });

  test("exponentialIntegratorStep: zero tp66 from rest stays at rest", () => {
    // From exponentialRestState(): |line| < 1e-15 and |i06| < 1e-18, bands 1 and 3.
  });

  test("exponentialIntegratorStep: the result satisfies the trapezoidal KCL", () => {
    // For tp66 in [-2, -0.3, 0.001, 0.3, 0.9, 2] V from rest, bands 1-4:
    // |line - (base + k*i06)| < 1e-12, with base = prev.line + k*prev.i06.
  });

  test("exponentialIntegratorStep: region conditions hold on attack and release steps", () => {
    // Attack: tp66 = +2 V from rest, bands 1-4: line > 0, qn09Active, (tp66 - eb)/rb + i06 >= -1e-12.
    // Release: prev = { line: 2, i06: 0, ... }, tp66 = 0, bands 1-4: 0 < line < 2 (one step of
    // 1/48000 s cannot cross the rest), and if !qn09Active then tp65 >= tp66 - 1e-12.
  });

  test("exponentialIntegratorStep: in the diodes-off region it matches the PWL integrator", () => {
    // tp66 = 0.01 V from rest, band 2: |line_exp - line_pwl| < 1e-9 V (the PWL "no bypass diode" region).
  });
});
```

The comments name each test's assertions and values. Write them out as code in the same style as the first two tests.

- [ ] **Step 2: Run the tests and see them fail**

Run: `cd tools/a-type-encoder-research && bun test test/detector-exp-network.test.ts`
Expected: FAIL, because `@/detector-exp-network` does not exist.

- [ ] **Step 3: Implement `src/detector-exp-network.ts`** and the `pre` parameter of `exponentialPreIntegratorStep`, as specified above. Start the file with a header comment in the style of `detector-exp.ts`:
  - it is a sensitivity only, not scored and not adopted;
  - what it models;
  - what it omits: the coupling capacitors and leaks that `detector-step.ts` already omits;
  - Dn07's SFD108 law is a stand-in (the SFD108 restriction).

- [ ] **Step 4: Run the tests and see them pass**

Run: `cd tools/a-type-encoder-research && bun test test/detector-exp-network.test.ts test/detector-exp.test.ts && bun run typecheck`
Expected: all pass, and tsc exits 0.

- [ ] **Step 5: Commit and push**: `src/detector-exp-network.ts`, `src/detector-exp.ts` and `test/detector-exp-network.test.ts`.

### Task 2: The compressor's diode-law option

**Files:**
- Modify:
  - `tools/a-type-encoder-research/src/compressor-sim.ts`, where `CompressorOptions.rectifier` is replaced by `diodeLaw`;
  - `tools/a-type-encoder-research/scripts/plausibility.ts`, at the two `rectifier: "exponential"` call sites (lines 154 and 175).
- Test: `tools/a-type-encoder-research/test/compressor-diode-law.test.ts`

**Interfaces:**
- Consumes (Task 1):
  - `exponentialPreNetwork`, `diodePair`, `integratorDiodes` and `exponentialIntegratorStep`;
  - `exponentialPreIntegratorStep(…, pre)`.
- Produces: `CompressorOptions.diodeLaw?: "pwl" | "exponential-rectifier" | "exponential-all"`, which defaults to `"pwl"`.
  - `"exponential-rectifier"` is the old `rectifier: "exponential"` path.
  - `"exponential-all"` adds the exponential pre-integrator network (a 1N914 pair) and `exponentialIntegratorStep`.
  - The `rectifier` field is removed.

- [ ] **Step 1: Before editing `compressor-sim.ts`, record the old path's output.** Write a scratch script that runs `createCompressor(law, 48000, { rectifier: "exponential" })` for band 3 on a 1 kHz sine at −40 dBV for 4800 samples. It saves the outputs and `controlVolts()` to `test/data/exponential-rectifier-reference.json` (the law loaded as `test/block-sim.test.ts` loads it). Commit that file as the test's reference.

- [ ] **Step 2: Write the failing tests** in `test/compressor-diode-law.test.ts`:
  - `diodeLaw "exponential-rectifier" equals the pre-refactor rectifier path sample for sample`. Rerun Step 1's stimulus with `{ diodeLaw: "exponential-rectifier" }`. Every output and control voltage is `toBe`-equal (bit-identical) to the reference file.
  - `every diode law holds the control voltage at baseline with zero input`. For each of the three laws, bands 1 and 4, run 4800 zero samples: `|controlVolts() − law.context.baselineControlV| < 1e-12` after every sample.
  - `exponential-all compresses: the control voltage rises at −40 dBV`. Run band 1 at 1 kHz, −40 dBV, for 0.5 s at 48 kHz: `controlVolts()` is above baseline by more than 1 mV.

- [ ] **Step 3: Run the tests and see them fail.**
  Run: `cd tools/a-type-encoder-research && bun test test/compressor-diode-law.test.ts`
  Expected: FAIL on the `diodeLaw` option (type error or no effect).

- [ ] **Step 4: Implement `diodeLaw` in `createCompressor`.** The `"exponential-all"` path uses the exponential rectifier's rest (rest 0, `exponentialRestState()`), `exponentialPreIntegratorStep(…, exponentialPreNetwork(diodePair("1N914", "1N914")))`, and `exponentialIntegratorStep(circuit, integratorDiodes(), …)` in place of `integratorStep`. Update both call sites in `scripts/plausibility.ts` to `{ diodeLaw: "exponential-rectifier" }`, and keep their cache labels.

- [ ] **Step 5: Run the tests and see them pass.** Run: `cd tools/a-type-encoder-research && bun test && bun run typecheck`. Expected: every test passes, the new ones included, and tsc exits 0. The full suite may take several minutes on a cold cache (Task 10 recorded 406 s), so run it with a timeout long enough or under nohup.

- [ ] **Step 6: Commit and push.**

### Task 3: The detector sensitivity script and its run

**Files:**
- Create:
  - `tools/a-type-encoder-research/src/detector-variants.ts`: the variant table, and the control-voltage probe;
  - `tools/a-type-encoder-research/scripts/detector-sensitivity.ts`: this writes `docs/a-type-encoder/research/data/detector-sensitivity-report.txt`.
- Modify: `tools/a-type-encoder-research/scripts/plausibility.ts`. Remove its "sensitivity" and "sensitivity C6" sections, and the rest-point printout, which move to the new script. In their place, add one line pointing to `detector-sensitivity-report.txt`. The rest of the report is unchanged.
- Test: `tools/a-type-encoder-research/test/detector-variants.test.ts`
- Output (committed): regenerate `docs/a-type-encoder/research/data/plausibility-report.txt` and add `docs/a-type-encoder/research/data/detector-sensitivity-report.txt`.

**Interfaces:**
- Consumes:
  - `CompressorOptions.diodeLaw` and `detectorGainScale` (Task 2);
  - `settledRunner`, `checkC3` (`src/plausibility-settled.ts`) and `checkC6` (`src/plausibility-c6.ts`);
  - `summarise` (`src/plausibility-check.ts`);
  - `createBlockModel` (`src/block-sim.ts`) and `testSineVolts` (`src/settled-run.ts`).
- Produces:
  - `export interface DetectorVariant { id: string; label: string; options: CompressorOptions; settledCacheLabel: string; c6CacheLabel: string }`.
  - `export const DETECTOR_VARIANTS: readonly DetectorVariant[]`: exactly these six, in this order:

    | id | options | settledCacheLabel | c6CacheLabel |
    |---|---|---|---|
    | `block-model` | `{}` | `settled` | `c6` |
    | `gain-corrected` | `{ detectorGainScale: 10 ** (-0.97 / 20) }` | `settled-detector-corrected` | `c6-detector-corrected` |
    | `exponential-rectifier` | `{ diodeLaw: "exponential-rectifier" }` | `settled-exponential-rectifier` | `c6-exponential-rectifier` |
    | `gain-corrected-exponential-rectifier` | both of the above | `settled-gain-exp-rectifier` | `c6-gain-exp-rectifier` |
    | `exponential-all` | `{ diodeLaw: "exponential-all" }` | `settled-exponential-all` | `c6-exponential-all` |
    | `gain-corrected-exponential-all` | `{ detectorGainScale: 10 ** (-0.97 / 20), diodeLaw: "exponential-all" }` | `settled-gain-exp-all` | `c6-gain-exp-all` |

  - `export interface BandControl { band: Band; meanVolts: number; lastWindowChangeVolts: number }`.
  - `export function controlVoltsAt(options: CompressorOptions, frequencyHz: number, levelDbv: number, sampleRateHz: number): BandControl[]`. It runs the stock configuration for 2 s. It returns each band's mean `controlVolts()` over the last 100 ms, and the change between the means of the last two 100 ms windows.

- [ ] **Step 1: Write the failing tests** in `test/detector-variants.test.ts`:
  - `the six variants are fixed`: the ids equal the table's, in order. The `block-model`, `gain-corrected` and `exponential-rectifier` settled labels equal `settled`, `settled-detector-corrected` and `settled-exponential-rectifier`. The detector scale is `toBe(10 ** (-0.97 / 20))`.
  - `controlVoltsAt rises with level`: block model, 1 kHz, 48 kHz. For band 1, meanVolts at −40 dBV is greater than at −60 dBV. Four bands are returned.

- [ ] **Step 2: Run the tests and see them fail.** Run: `cd tools/a-type-encoder-research && bun test test/detector-variants.test.ts`. Expected: FAIL, because the module does not exist.

- [ ] **Step 3: Implement `src/detector-variants.ts` and `scripts/detector-sensitivity.ts`.** For each variant, the script writes:
  - C3 stock gain over the 568 judged cells, as the old section did: studio-trick runs reuse the block model's runs (the old `stockOnly` runner), and a variant's `all-off` runs use that variant's runner. The line gives failed of judged; failed within the band limit of judged; the mean error at −45/−40/−35/−30 dBV; and the worst cell, followed by the per-level table (the old `c3ByLevel`, moved into the script or a shared `src` helper).
  - C6 at 48 kHz: the cells within ±10% of judged, and per cell the variant's error beside the block model's.
  - `controlVoltsAt` at stock, 1 kHz, −45, −40 and −30 dBV: each band's mean and window change.

  The report opens with the same "Sensitivities: not scored, not adopted, and not used to tune" line, a list of the six variants, and the SFD108 caveat. After that comes the exponential-rectifier rest-point printout. It ends with the run time and `DETECTOR SENSITIVITY DONE` on stderr.

- [ ] **Step 4: Run the tests and typecheck.** Run: `cd tools/a-type-encoder-research && bun test test/detector-variants.test.ts && bun run typecheck`. Expected: they pass, and tsc exits 0.

- [ ] **Step 5: Commit and push the code** before the long run.

- [ ] **Step 6: Launch both scripts detached.** Write a launch script in the scratchpad that runs `bun scripts/plausibility.ts` and then `bun scripts/detector-sensitivity.ts`, each logging to its own file. Start it with `nohup … > … 2>&1 &` from a quick-returning call. Confirm that the `.plausibility-cache/` files created carry the new `modelFingerprint()`. Poll the logs in bounded waits until both scripts print their DONE line. If a script dies, relaunch the same launch script: the caches resume.

- [ ] **Step 7: Verify the reproduction.** In the new report, two variants must match the figures already published in `plausibility.md` exactly.
  - `gain-corrected` must give 209 of 568 failed, 138 within the band limit, and means −1.00 / −1.75 / −1.39 / −0.99 dB.
  - `exponential-rectifier` must give 190 of 568, 119, and −0.72 / −1.37 / −1.14 / −0.87 dB, with C6 at 1 of 18.

  In the regenerated `plausibility-report.txt`, every section other than the moved one must be unchanged: diff it against the previous commit's copy. Any difference in either check is a finding to report, not to adjust.

- [ ] **Step 8: Commit and push** both reports.

### Task 4: Write the results into the research documents

**Files:**
- Modify:
  - `docs/a-type-encoder/research/plausibility.md`: the "Sensitivities" table and its bullets, and the C6 paragraph;
  - `docs/a-type-encoder/research/open-questions.md`: A1, plus A2 and A3 where their status changes;
  - `docs/a-type-encoder/research/README.md`: the P8 row's evidence, and the exit-criteria row for the architecture;
  - `docs/a-type-encoder/research/detector.md`: a pointer from "Rectifier" and the integrator section to the new report.

- [ ] **Step 1: Update the sensitivities table in `plausibility.md`** to all six variants, using the same columns as now, with every figure quoted from `detector-sensitivity-report.txt`. Add a column for the model's 1 kHz stock control voltage at −40 dBV, per band. Point "the report's 'Sensitivities'" at the new report file.

- [ ] **Step 2: State the outcome against the rule set in this plan.** A gap remains if, with the `gain-corrected-exponential-all` variant, C3 stock gain still fails any judged cell within the band limit, or C6 at 48 kHz fails any judged cell.
  - If a gap remains, the documents say so and name the next step the operator approved under P8: the audio-circuits control-voltage request (b) at stock, 1 kHz, −45, −40 and −30 dBV, compared with the control voltages now in the report.
  - If no gap remains, the documents say that the detector's Estimated elements account for the offset, that no variant is adopted, and that adoption is an operator decision.
  - Either way, no figure is presented as a pass of C3 or C6.

- [ ] **Step 3: Update A1 in `open-questions.md`, the P8 row in the README, and the `detector.md` pointers**, with the same figures and the same outcome sentence. The README's Milestone 1 status does not change: the variants are not adopted.

- [ ] **Step 4: Check the figures.** Every number added in Steps 1-3 must appear in `detector-sensitivity-report.txt`: `grep` each one. A short script that takes the new numbers and greps for them is acceptable. Check that the README table rows each stay on one line.

- [ ] **Step 5: Commit and push.**
