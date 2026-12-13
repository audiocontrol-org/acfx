# A-type Encoder Control-Voltage Request Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Close the run-cache gaps, then write the request to audio-circuits for the detector control voltage at stock, 1 kHz, −45, −40 and −30 dBV. The request follows operator decision P8 (b), because the (c) sensitivities left a gap.

**Architecture:**
- Task 1 makes a run's identity match the model that produced it, in two places:
  - The run cache's fingerprint covers every data file the simulation reads.
  - The band-filter design cache is keyed by the code that produces the designs, as well as by the design's inputs.
- Task 1 then proves the stored filter designs equal a cold redesign. It reruns both long scripts and proves that only the fingerprint and run time moved.
- Task 2 writes `control-voltage-request.md` on the pattern of `gain-stage-sweep-request.md`, with pointers from the README, open-questions A1 and A3, and plausibility.md.
- audio-circuits plans and runs the request under its own rules. acfx vendors and compares the data in a later plan.

**Tech Stack:** Bun, strict TypeScript, `bun test`, `bun run typecheck`, in `tools/a-type-encoder-research`. Markdown in `docs/a-type-encoder/research`.

**Spec:** this plan has no spec of its own. It argues from:
- the operator decision P8 (README "Operator decisions" and "Operator proposals", P8 row);
- open-questions.md A1 ("Would close it" and the gap paragraph);
- plausibility.md, "Sensitivities";
- the final review of the detector-sensitivity plan, Minor 3 (the fingerprint misses `data/card-values.json`);
- the third-party review of this plan at fb34313 (`2026-12-12-a-type-encoder-control-voltage-request-review.md`), whose four findings this revision answers.

## Global Constraints

- Never read, list, copy or quote anything from oletizi/cat22-sources (local `/Users/orion/work/audio-circuits-work/cat22-sources`). The public circuit (`circuits/cat22`, `docs/cat22`) and the vendored C1-C6 and gain-stage fixtures may be cited.
- The control-voltage data is diagnostic: not fitting data and not an acceptance curve. No parameter is fitted to it, and no variant is adopted because of it.
- The request is a request. Its runs, settling rule and format are proposals that the operator approves in audio-circuits. An agent never authors acceptance criteria for its own artifact.
- Circuit, composition and model inputs: those of C3, measurementCommit `98fa6eba2085f4224e50449ffa2fef5b3e5276f0`. That means the stock refitted card, encoder composition and record mode, a sine at pin 10 from an ideal source (0 ohm, 0 V offset), and pin 4 read at 1e12 ohm.
- Driven cells: stock, 1000 Hz, −45, −40 and −30 dBV RMS at pin 10. There is also one zero-signal run.
- Test points for bands 1/2/3/4, as in `gain-stage-sweep-request.md`:

  | Node | Band 1 | Band 2 | Band 3 | Band 4 |
  |---|---|---|---|---|
  | Control line | 75 | 48 | 29 | 11 |
  | Compressor input (band filter output) | 78 | 51 | 32 | 14 |
  | Compressor output | 57 | 56 | 54 | 55 |

- Strict TypeScript: no `any`, no `as` casts, no `@ts-ignore`. Use `@/` imports. Files stay within 500 lines.
- No fallbacks or mock data outside tests. A missing data file throws.
- Commit and push early and often (pre-authorized). Add no AI or Claude attribution to commits. Use no git hooks and never `--no-verify`. Never use a bare `git stash`. Never propose a merge.
- Never put `#` inside Bash heredocs or multi-line quoted args: write a commit message with the Write tool and commit with `git commit -F`. Never use sed for writes.
- Never say "production-ready". Use no temporal project-management terms and no baseless statistics.
- Long runs use nohup, are resumable, and are polled in bounded waits.

## Review Focus

1. **Stale filter designs.** The design code changes, but a cached design made by the old code is reused. The new run fingerprint then names a model that did not produce the run. Expected: a change to any file that produces designs misses the design cache (Task 1, Steps 1, 3 and 5).
2. **Fingerprint coverage.** A data file the simulation reads changes, but the fingerprint does not. Expected: any byte change in such a file changes the fingerprint, and a missing file throws, naming its path (Task 1, Steps 1 and 3).
3. **Unchanged figures.** Expected: a cold redesign gives the stored coefficients bit for bit, and the regenerated reports differ only in the fingerprint and run time. Anything else stops the task (Task 1, Steps 5 and 7).
4. **Quantities undefined at zero drive.** Pin-4 gain and a relative RMS change have no meaning with no signal. Expected: the request defines the zero-signal run by a DC stability check, and marks the gain as not applicable there (Task 2, Step 1).
5. **Claims that only match a number somewhere.** A swapped test point, or a level taken from the wrong row, would still pass a search for the bare number. Expected: each named claim is checked against a named field or row, with its band, frequency, level and unit. A swapped-band example must fail the check (Task 2, Step 3).

---

### Task 1: Run identity matches the model

**What the simulation reads at run time:**
- `data/gain-law-fit.json` (`GAIN_LAW_FIT_PATH`).
- `data/card-values.json` (`CARD_VALUES_PATH`).
- `.design-cache.json`, through `discretise` → `realise` → `cachedDesign` (`src/block-sim.ts`, `src/realisation.ts`, `src/design-cache.ts`).

`data/filters-report.txt` is read only by `src/provenance-filters.ts`, not by the simulation, so it stays out of the fingerprint. (The first version of this plan wrongly included it.)

**The design-cache gap:** its key holds the transfer function, the sample rate and the options, but not the revision of the code that designs. So a run fingerprinted under new `src/*.ts` can still use coefficients made by older code.

**Files:**
- Modify: `tools/a-type-encoder-research/src/run-cache.ts`, `tools/a-type-encoder-research/src/design-cache.ts`
- Test: `tools/a-type-encoder-research/test/run-cache.test.ts` (create), `tools/a-type-encoder-research/test/design-cache.test.ts` (create)
- Regenerate: `.design-cache.json` (git-ignored; the old file is renamed, not deleted), `docs/a-type-encoder/research/data/plausibility-report.txt`, `docs/a-type-encoder/research/data/detector-sensitivity-report.txt`

**Interfaces:**
- Produces, in `run-cache.ts`:
  - `export const MODEL_DATA_PATHS: readonly string[]`: `[GAIN_LAW_FIT_PATH, CARD_VALUES_PATH]`, in that order.
  - `export function fingerprintOf(dataPaths: readonly string[], srcDir: string): string`: 16 hex characters. For each data path in order, it hashes the base name, then the bytes. It then hashes every `*.ts` in `srcDir`, sorted, as today.
  - `modelFingerprint(): string`: `fingerprintOf(MODEL_DATA_PATHS, SRC_DIR)`.
- Produces, in `design-cache.ts`:
  - `export function designProducerFiles(): readonly string[]`: the absolute paths of `src/sos-design.ts` and every `src` module it imports through `@/`, transitively and sorted. It is computed by reading the import lines, so it cannot drift from the code.
  - `export function designProducerHash(): string`: 16 hex characters over those files' names and bytes.
  - The cache key becomes `JSON.stringify({ producer: designProducerHash(), num, den, sampleRateHz, options })`.

- [ ] **Step 1: Write the failing tests.**
  - In `test/run-cache.test.ts`: each test builds a temporary directory (`mkdtempSync` under `os.tmpdir()`) with two data files and a `src` folder holding one `.ts` file, and removes it afterwards.

    ```ts
    test("MODEL_DATA_PATHS names the gain-law fit and the card values", () => {
      expect(MODEL_DATA_PATHS).toEqual([GAIN_LAW_FIT_PATH, CARD_VALUES_PATH]);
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

  - In `test/design-cache.test.ts`:

    ```ts
    test("the design producer files are sos-design.ts and its @/ import closure", () => {
      const names = designProducerFiles().map((p) => basename(p));
      expect(names).toContain("sos-design.ts");
      for (const n of ["analog.ts", "bilinear.ts", "digital.ts", "poly-roots.ts"]) expect(names).toContain(n);
      expect(names).not.toContain("design-cache.ts");
      expect(names).not.toContain("run-cache.ts");
    });
    test("designProducerHash is 16 hex characters and stable", () => {
      expect(designProducerHash()).toMatch(/^[0-9a-f]{16}$/);
      expect(designProducerHash()).toBe(designProducerHash());
    });
    ```

    The closure test lists the four direct imports of `sos-design.ts` at this commit. The implementer adds any transitive ones it finds and names them in the report.

- [ ] **Step 2: Run the tests and confirm they fail.** Run `cd tools/a-type-encoder-research && bun test test/run-cache.test.ts test/design-cache.test.ts`. They should fail on the missing exports.

- [ ] **Step 3: Implement both modules' changes.**
  - A missing file must throw an error that contains its path. Node's ENOENT message already does; check that, and wrap the read only if it does not.
  - Update each file's header comment to say what the key or fingerprint covers.
  - `designProducerFiles` resolves `@/x` to `src/x.ts`. An `@/` import that resolves to no file throws.

- [ ] **Step 4: Run the full suite and the typecheck, then commit and push.** Run `bun test && bun run typecheck`. Every test should pass and tsc should exit 0. Commit and push before any run, so the runs' fingerprint belongs to a pushed commit.

- [ ] **Step 5: Compare the stored designs with a cold redesign.**
  - Rename `.design-cache.json` to `.design-cache.before-producer-key.json`. Do not delete it.
  - Write a scratchpad script that does three things. It runs the realisations that `block-sim` uses (`discretise` of `inputLowPass()` and of `bandFilter(band)` for bands 1-4, at 44100 and 48000 Hz) against the new, empty cache. It then reads the renamed file, strips each new key's `producer` field, and finds the old entry with the same inputs. Finally it checks that every coefficient is bit-identical.
  - The script prints the number of designs compared and the number that differ. Expected: 0 differ.
  - If any differs, stop. Report DONE_WITH_CONCERNS with the inputs and the largest coefficient difference, and do not run Step 6: the committed reports may rest on stale designs, and that is the operator's to decide.
  - If the cold designs take longer than the Bash tool's limit, run the script with nohup, as in Step 6.

- [ ] **Step 6: Rerun both long scripts, detached.** In the scratchpad, write a launch script that runs `bun scripts/plausibility.ts` and then `bun scripts/detector-sensitivity.ts` in `tools/a-type-encoder-research`, each with its own log. Start it with `nohup bash <script> > <log> 2>&1 &`. The last run took about 4 and 45 minutes. Poll in bounded waits until both DONE lines appear, and do not end the turn while the run is going.

- [ ] **Step 7: Check that only the fingerprint and run time changed.** Write a script that diffs each regenerated report against `git show HEAD:` of it. Its only output should be each report's model-fingerprint line and run-time line. If any other line differs, stop. Report it as DONE_WITH_CONCERNS with the diff, and do not commit the reports.

- [ ] **Step 8: Commit and push the two regenerated reports.**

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
  - the test points and the gain-stage baseline in `gain-stage-sweep-request.md` and `tests/fixtures/a-type-encoder/gain-stage/`.
- Produces: `control-voltage-request.md`, which the audio-circuits plan and the later acfx comparison plan cite.

- [ ] **Step 1: Write `control-voltage-request.md`.** Use the section order of `gain-stage-sweep-request.md`: From/To, Why, What, Stimulus, Measured, Settling, Runs, Format, How acfx uses it, Who decides. Its content:
  - **From/To.**
    - From: the acfx A-type encoder research write-up.
    - To: audio-circuits (`oletizi/audio-circuits`, `circuits/cat22`), at C3's measurementCommit `98fa6eba2085f4224e50449ffa2fef5b3e5276f0`.
    - State that this is a request, and that the runs, settling rule and format are proposals for the operator to approve in audio-circuits.
  - **Why.**
    - The C3 stock gain offset (A1) is not placed.
    - The in-acfx sensitivities (P8 option (c)) left a gap. Quote it from plausibility.md, with its figures.
    - Under P8 the next step is this request.
    - It is diagnostic data, not fitting data and not an acceptance curve. It bears on A1, A2 (the Qn07 detector gain) and A3 (the control-voltage offset).
    - **Expectations.** The loop is closed and the detector reads the compressor output, so a wrong gain law also shifts the control voltage. The data can support or weaken the detector and gain-law hypotheses, but it cannot by itself isolate the cause. Isolation is left to the later comparison plan.
  - **What.** The stock card exactly as for C3 (composition, card state, model inputs, levelReference), with nothing forced. The loop runs closed.
  - **Stimulus.** A sine at pin 10, 1000 Hz, from an ideal source (0 ohm, 0 V offset), at −45, −40 and −30 dBV RMS. Pin 4 is read at 1e12 ohm.
    - The zero-signal run uses the same circuit with the source at 0 V.
  - **Measured**, for all four bands in every run, over one window: the last 100 cycles (100 ms at 1 kHz) at the settled stop. That is the window of the acfx probe.
    - V(control) at test points 75/48/29/11, as the mean, the minimum and the maximum.
    - The rise of that mean above the band's zero-signal mean, reported separately from the absolute value.
    - The AC RMS at the compressor input (test points 78/51/32/14) and at the compressor output (57/56/54/55). Their ratio is the band's compressor gain at that control voltage. That lets the gain law be read against the circuit directly.
    - The pin-4 gain in dB, by C3's method, read over the same window.
    - The zero-signal run reports V(control) only. Pin-4 gain and the RMS ratios are marked not applicable there.
  - **Settling (proposed).**
    - **Driven runs.** C3's stop schedule (0.5, 1, 2 and 4 s, at 64 points per cycle). A run is settled at the first stop where C3's AC RMS rule holds, and also each band's mean V(control) over the last 100 cycles agrees, within 1 mV, with its mean over the 100 cycles before.
      - Every measured quantity is read at that one stop, so they share one window.
      - If that stop is later than C3's own stop for the cell, record both stops. Record the pin-4 gain at the later stop beside C3's published value, as data, without judging it.
    - **The zero-signal run.** A transient at zero drive, with the same stop schedule. It is settled when each band's mean V(control) over the last 100 ms agrees, within 1 mV, with the 100 ms before (a DC stability check).
    - A run that does not settle by 4 s is recorded with settled false and its last change, never dropped.
  - **Runs (proposed).** The three driven cells and the zero-signal run, and nothing else.
  - **Format.**
    - The provenance fields of C1-C6, as in the gain-stage request's "Format" section, with `validationClass` "diagnostic (not fitting data, not an acceptance curve)".
    - It states the forced node (none), the stimulus node, the measured nodes, the window and the settling rule.
  - **How acfx uses it.**
    - acfx sets each band's absolute value and rise beside the model's at the same cell, as given in `data/detector-sensitivity-report.txt` for every variant.
    - State how the model's value is formed, citing the report's probe note: the gain law's baseline control voltage, from the gain-stage sweep's zero-signal run, plus the model's line minus its rest. So the zero-signal run checks the baseline, and the rise checks the detector apart from it.
    - The compressor RMS ratio sets the gain law beside the circuit at the circuit's own control voltage.
    - When the two "agree", and what each outcome supports, is not set here. A later acfx plan proposes that to the operator.
  - **Who decides.** audio-circuits plans and runs the request under its own rules, and the operator approves its criteria there. acfx vendors the fixture to `tests/fixtures/a-type-encoder/control-voltage/`.

- [ ] **Step 2: Add the pointers.** Add the README document-table row and P8 evidence pointer, the A1 and A3 pointers in open-questions.md, and the pointer in the plausibility.md gap sentence. Each is one line or less, and each README table row stays on one line.

- [ ] **Step 3: Check the claims against named sources.** Write a scratchpad script with a table of claims. Each claim names its source file, the field or row inside it, and the value with its band, frequency, level and unit, as the request states it. The table covers:
  - the test points per band and per node, from the "Test points" table in Global Constraints and its source lines in `gain-stage-sweep-request.md`;
  - C3's commit, stimulus, termination, stop schedule and points per cycle, from the named fields of `C3.json` `provenance` (`measurementCommit`, `method.stimulus`, `method.settling`, `levelReference`);
  - every model control voltage the request quotes, from the row of `detector-sensitivity-report.txt` with that variant, level and band;
  - the gap figures, from the plausibility.md "Sensitivities" sentence.

  Then:
  - The script checks each claim at its named place and prints one line per claim, with any mismatch.
  - It runs one deliberately swapped claim (band 1 given test point 48), which must fail. The script exits non-zero if that negative check passes.
  - The request's own proposals (100 cycles, 1 mV, the run list) are listed separately, as proposals, not checked against sources.
  - It also checks that every README table row is on one line.

- [ ] **Step 4: Commit and push.**

---

## Follow-on (not in this plan)

- audio-circuits plans the request under its own rules (a plan in that repository), and the operator approves it there.
- When the fixture is vendored, a later acfx plan writes the comparison and proposes its agreement rule to the operator.
