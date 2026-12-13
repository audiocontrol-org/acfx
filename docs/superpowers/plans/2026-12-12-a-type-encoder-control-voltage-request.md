# A-type Encoder Control-Voltage Request Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Close the run-cache gap the last final review found, then write the request to audio-circuits for the detector control voltage at stock, 1 kHz, −45, −40 and −30 dBV. The request follows operator decision P8 (b), because the (c) sensitivities left a gap.

**Architecture:**
- Task 1 makes the run cache's model fingerprint cover every data file the model reads at run time, not only the gain-law fit. It then reruns both long scripts so the committed reports carry the new fingerprint, and proves the change moved nothing but the fingerprint and the run time.
- Task 2 writes `control-voltage-request.md` on the pattern of `gain-stage-sweep-request.md`. It also adds pointers from the README, open-questions A1 and A3, and plausibility.md.
- audio-circuits plans and runs the request under its own rules. acfx vendors and compares the result in a later plan.

**Tech Stack:** Bun, strict TypeScript, `bun test`, `bun run typecheck`, in `tools/a-type-encoder-research`. Markdown in `docs/a-type-encoder/research`.

**Spec:** this plan has no spec of its own. It argues from these sources:
- the operator decision P8 (README "Operator decisions" and "Operator proposals", P8 row);
- open-questions.md A1 ("Would close it" and the gap paragraph);
- plausibility.md, "Sensitivities";
- the final review of the detector-sensitivity plan, Minor 3 (the fingerprint misses `data/card-values.json`).

## Global Constraints

- Never read, list, copy or quote anything from oletizi/cat22-sources (local `/Users/orion/work/audio-circuits-work/cat22-sources`). The public circuit (`circuits/cat22`, `docs/cat22`) and the vendored C1-C6 fixtures may be cited.
- The control-voltage data is diagnostic: not fitting data and not an acceptance curve. No parameter is fitted to it, and no variant is adopted because of it.
- The request is a request. Its grid, settling rule and format are proposals that the operator approves in audio-circuits, and nothing in it is decided in acfx. An agent never authors acceptance criteria for its own artifact.
- The circuit, the composition and the model inputs are those of C3: measurementCommit `98fa6eba2085f4224e50449ffa2fef5b3e5276f0`, stock refitted card, encoder composition, record mode, a sine at pin 10 from an ideal source (0 ohm, 0 V offset), pin 4 read at 1e12 ohm.
- Cells: stock, 1000 Hz, −45, −40 and −30 dBV RMS at pin 10, plus a zero-signal run.
- The control lines are test points 75, 48, 29 and 11 for bands 1, 2, 3 and 4. All four are read in every run.
- Strict TypeScript: no `any`, no `as` casts, no `@ts-ignore`. Use `@/` imports. Files stay within 500 lines.
- No fallbacks or mock data outside tests. A missing data file throws.
- Commit and push early and often (pre-authorized). Add no AI or Claude attribution to commits. Use no git hooks and never `--no-verify`. Never use a bare `git stash`. Never propose a merge.
- Never put `#` inside Bash heredocs or multi-line quoted args: write a commit message with the Write tool and commit with `git commit -F`. Never use sed for writes.
- Never say "production-ready". Use no temporal project-management terms and no baseless statistics.
- Long runs use nohup, are resumable, and are polled in bounded waits.

## Review Focus

1. **Fingerprint coverage.** A data file the model reads at run time changes, but the fingerprint does not, so a rerun silently reuses old runs. Expected: any byte change in any model data file changes the fingerprint (Task 1, Steps 1 and 3).
2. **Fingerprint inputs.** A data file is missing or renamed. Expected: the fingerprint throws, naming the path, rather than hashing less (Task 1, Step 1).
3. **Unchanged figures.** The rerun after the fingerprint change produces different figures. Expected: the reports change only in the fingerprint and run-time lines, because no model input changed (Task 1, Step 6).
4. **Two control voltages.** A reader takes the model's control voltage (gain-law baseline + line − model rest) for the same quantity as the circuit's V(control) without the baseline caveat. Expected: the request states how the model's value is formed, so the comparison is like for like (Task 2, Step 1).
5. **Figure provenance.** A figure in the request has no source. Expected: every number in the request appears in C3.json, the gain-stage request, card-values.json or detector-sensitivity-report.txt (Task 2, Step 3).

---

### Task 1: The model fingerprint covers every run-time data file

The model reads three data files at run time:
- `data/gain-law-fit.json` (`GAIN_LAW_FIT_PATH`, `src/gain-law-file.ts`);
- `data/card-values.json` (`CARD_VALUES_PATH`, `src/card-values.ts`);
- `data/filters-report.txt` (`FILTERS_REPORT_PATH`, `src/filters-report-file.ts`, read by the band filters).

Today `modelFingerprint()` hashes only the first, plus `src/*.ts`. The `.design-cache.json` is keyed by its full input, so it is not a model input and stays out.

**Files:**
- Modify: `tools/a-type-encoder-research/src/run-cache.ts`
- Test: `tools/a-type-encoder-research/test/run-cache.test.ts` (create)
- Regenerate: `docs/a-type-encoder/research/data/plausibility-report.txt`, `docs/a-type-encoder/research/data/detector-sensitivity-report.txt`

**Interfaces:**
- Produces:
  - `export const MODEL_DATA_PATHS: readonly string[]` — `[GAIN_LAW_FIT_PATH, CARD_VALUES_PATH, FILTERS_REPORT_PATH]`, in that order.
  - `export function fingerprintOf(dataPaths: readonly string[], srcDir: string): string` — 16 hex characters. For each data path in order, it hashes the path's base name and then its bytes. It then hashes every `*.ts` file in `srcDir` in sorted order, as today.
  - `modelFingerprint(): string` — `fingerprintOf(MODEL_DATA_PATHS, SRC_DIR)`.

- [ ] **Step 1: Write the failing tests** in `test/run-cache.test.ts`. Each test builds a temporary directory (`mkdtempSync` under `os.tmpdir()`) holding two data files and a `src` folder with one `.ts` file, and removes it afterwards.

```ts
test("MODEL_DATA_PATHS names the gain-law fit, the card values and the filters report", () => {
  expect(MODEL_DATA_PATHS).toEqual([GAIN_LAW_FIT_PATH, CARD_VALUES_PATH, FILTERS_REPORT_PATH]);
});
test("fingerprintOf is stable for unchanged inputs", () => {
  expect(fingerprintOf([a, b], src)).toBe(fingerprintOf([a, b], src));
  expect(fingerprintOf([a, b], src)).toMatch(/^[0-9a-f]{16}$/);
});
test("a one-byte change in any data file changes the fingerprint", () => {
  const before = fingerprintOf([a, b], src);
  writeFileSync(b, `${readFileSync(b, "utf8")} `);
  expect(fingerprintOf([a, b], src)).not.toBe(before);
});
test("a change in a src file changes the fingerprint", () => { /* same, editing the .ts file */ });
test("a missing data file throws and names it", () => {
  expect(() => fingerprintOf([a, join(dir, "absent.json")], src)).toThrow("absent.json");
});
```

- [ ] **Step 2: Run them and confirm they fail.** Run `cd tools/a-type-encoder-research && bun test test/run-cache.test.ts`. They should fail because `fingerprintOf` and `MODEL_DATA_PATHS` are not exported.

- [ ] **Step 3: Implement `fingerprintOf`, `MODEL_DATA_PATHS` and the new `modelFingerprint`** in `src/run-cache.ts`. A missing file must throw an error that contains its path. Node's `ENOENT` message already does; check that, and wrap the read only if it does not. Update the file's header comment so it names the data files.

- [ ] **Step 4: Run the tests, the full suite and the typecheck.** Run `bun test && bun run typecheck`. Every test should pass and tsc should exit 0. Then commit and push before the run, so the run's fingerprint belongs to a pushed commit.

- [ ] **Step 5: Rerun both long scripts, detached.** In the scratchpad, write a launch script that runs `bun scripts/plausibility.ts` and then `bun scripts/detector-sensitivity.ts` in `tools/a-type-encoder-research`, each logging to its own file. Start it with `nohup bash <script> > <log> 2>&1 &`. The last run took about 4 and 45 minutes. Poll in bounded waits until both DONE lines appear, and do not end the turn while the run is going.

- [ ] **Step 6: Check that only the fingerprint and run time changed.** Write a script that diffs each regenerated report against `git show HEAD:` of it. Its only output should be that the changed lines are each report's model-fingerprint line and run-time line, and nothing else.
  - If any other line differs, stop. Report it as DONE_WITH_CONCERNS with the diff, and do not commit the reports.

- [ ] **Step 7: Commit and push the two regenerated reports.**

---

### Task 2: The control-voltage request

**Files:**
- Create: `docs/a-type-encoder/research/control-voltage-request.md`
- Modify:
  - `docs/a-type-encoder/research/README.md`: a document-table row beside `gain-stage-sweep-request.md`, and a pointer in the P8 row's evidence. The decision text and the Milestone 1 status do not change.
  - `docs/a-type-encoder/research/open-questions.md`: A1 and A3 each point to the request.
  - `docs/a-type-encoder/research/plausibility.md`: the "Sensitivities" gap sentence points to the request.

**Interfaces:**
- Consumes:
  - the model's control voltages in `data/detector-sensitivity-report.txt`, as regenerated by Task 1;
  - C3's provenance in `tests/fixtures/a-type-encoder/reference/C3.json`;
  - the band control-line test points 75/48/29/11 and the gain-stage baseline in `gain-stage-sweep-request.md` and `tests/fixtures/a-type-encoder/gain-stage/`.
- Produces: `control-voltage-request.md`, which the audio-circuits plan and the later acfx comparison plan cite.

- [ ] **Step 1: Write `control-voltage-request.md`.** Use the section order of `gain-stage-sweep-request.md`: From/To, Why, What, Stimulus, Measured, Settling, Grid, Format, How acfx uses it, Who decides. Its content:
  - **From/To.**
    - From: the acfx A-type encoder research write-up.
    - To: audio-circuits (`oletizi/audio-circuits`, `circuits/cat22`). Name C3's measurementCommit `98fa6eba2085f4224e50449ffa2fef5b3e5276f0` as the circuit state to run.
    - Say plainly that this is a request, and that the grid, settling rule and format are proposals for the operator to approve in audio-circuits.
  - **Why.**
    - The C3 stock gain offset (A1) cannot be placed: either the detector delivers the wrong control voltage, or the gain law's onset under a running loop is wrong.
    - The in-acfx sensitivities (P8 option (c)) left a gap. Quote it from plausibility.md, with its figures.
    - Under P8 the next step is this request. The data localises the fault, and it also bears on A2 (the Qn07 detector gain) and A3 (the control-voltage offset).
    - It is diagnostic: not fitting data and not an acceptance curve.
  - **What.** The stock card exactly as for C3 (composition, card state, model inputs, levelReference), with nothing forced. The loop runs closed.
  - **Stimulus.** A sine at pin 10, 1000 Hz, from an ideal source (0 ohm, 0 V offset), at −45, −40 and −30 dBV RMS. Pin 4 is read at 1e12 ohm. A zero-signal run is added for each band's operating point.
  - **Measured**, in every run and for all four bands:
    - the mean of V(control) at test points 75, 48, 29 and 11 over the last 100 cycles at the settled stop (100 ms at 1 kHz, the same window as the acfx probe);
    - the minimum and maximum over that window;
    - the pin-4 gain of the run in dB, by C3's own method, so the run can be matched to its C3 cell.
  - **Settling (proposed).**
    - C3's stop schedule: 0.5, 1, 2 and 4 s, at 64 points per cycle.
    - C3's AC RMS rule.
    - Each band's mean V(control) over the last 100 cycles agrees, within 1 mV, with its mean over the 100 cycles before.
    - A run that does not settle is recorded with settled false and its change, never dropped.
  - **Grid (proposed).** The four runs above, and nothing else.
  - **Format.** The provenance fields of C1-C6, as in the gain-stage request's "Format" section, with `validationClass` "diagnostic (not fitting data, not an acceptance curve)". State the forced node (none), the stimulus node, the measured nodes and the settling rule.
  - **How acfx uses it.**
    - acfx compares each band's mean with the model's control voltage at the same cell, as given in `data/detector-sensitivity-report.txt` for every variant.
    - State how the model's value is formed, citing the report's probe note: the gain law's baseline control voltage, from the gain-stage sweep's zero-signal run, plus the model's line minus its rest. So the zero-signal run checks the baseline directly.
    - The rule for when the two "agree" is not set here. A later acfx plan proposes it to the operator.
  - **Who decides.** audio-circuits plans and runs the request under its own rules, and the operator approves its criteria there. acfx vendors the fixture to `tests/fixtures/a-type-encoder/control-voltage/`.

- [ ] **Step 2: Add the pointers.** Add the README document-table row and P8 evidence pointer, the A1 and A3 pointers in open-questions.md, and the pointer in the plausibility.md gap sentence. Each is one line or less, and each README table row stays on one line.

- [ ] **Step 3: Check the figures.** Write a script that extracts every number added in Steps 1-2 and finds each one in at least one of:
  - `tests/fixtures/a-type-encoder/reference/C3.json`;
  - `docs/a-type-encoder/research/gain-stage-sweep-request.md`;
  - `docs/a-type-encoder/research/data/card-values.json`;
  - `docs/a-type-encoder/research/data/detector-sensitivity-report.txt`;
  - `docs/a-type-encoder/research/plausibility.md`.

  The exceptions are the request's own proposals (100 cycles, 1 mV, the stop schedule and the grid) and the date. List those in the report. The script should print no unmatched number. Also check that every README table row is on one line.

- [ ] **Step 4: Commit and push.**

---

## Follow-on (not in this plan)

- audio-circuits plans the request under its own rules (a plan in that repository), and the operator approves it there.
- When the fixture is vendored, a later acfx plan writes the comparison and proposes its agreement rule to the operator.
