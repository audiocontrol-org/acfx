// Usage: bun scripts/cpp-reference.ts --write headers | --check headers | --write fixture | --check fixture
//
// The generator for the C++ A-type encoder lab (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 2; design 2026-12-16 §3.4),
// the one addition to this frozen reference. From the tool's own modules and the vendored data it
// writes core/primitives/a-type-encoder/ (the real-time engine's, promoted from the lab, which
// includes them from there: core effect plan, Task 1):
//   - a-type-encoder-card-parameters.h (cpp-reference-tables.ts);
//   - the filter tables (cpp-reference-tables.ts): a-type-encoder-filter-table-types.h, one
//     a-type-encoder-filter-tables-<rate>.h per generated rate, and the index
//     a-type-encoder-filter-tables.h (kFilterTables, the rate list, the 48 kHz band limits);
//   - the summing tables (cpp-reference-summing.ts), split the same way: a-type-encoder-summing-
//     table-types.h, a-type-encoder-summing-tables-<rate>.h, and the index a-type-encoder-summing-
//     tables.h (kSummingTables). One header per rate keeps each under 500 lines (real-time engine
//     plan, Task 1 amendment, operator 2026-12-16).
// Before writing or checking headers it runs the filters' fit check (checkFilterFits), printing
// every figure, and refuses on a miss.
// and, as a separate target (Task 3), tests/fixtures/a-type-encoder/adopted-model-reference/:
//   - adopted-model-reference.json and its README.md (cpp-reference-fixture.ts), stamped as the
//     headers; it refuses unless the headers on disk equal their regeneration.
//   - line-response.json (cpp-reference-line-response.ts): the line network's response for every
//     band combination at 48 and 176.4 kHz from the block model's AC solve, stamped the same way.
// "--check" regenerates in memory and compares byte for byte with the files on disk; it exits 1 on
// any difference, printing the first differing line. The outputs hold no commit hash, date or
// varying path, so they are byte-reproducible.
//
// Each output carries five stamps: kModelFingerprint (run-cache.ts modelFingerprint(), over src/,
// card-values.json and gain-law-fit.json), kGeneratorSha256 (sha256 over the bytes of the four
// generator scripts, GENERATOR_SCRIPTS, in name order), kCoefficientSha256 (sha256 over every number the
// headers print, as printed, joined by "\n", in output order: the card parameters, the filter
// tables, the summing tables; the fingerprint does not cover the filter coefficients, which come
// from the git-ignored design cache, so this hash is what proves two outputs equal),
// kCardValuesSha256 and kGainLawFitSha256 (sha256 of those files' bytes). Each header holds its
// stamps in its own namespace (generated::card_parameters_stamps, ...), so the three can be
// included together.
//
// It refuses to run if `git status --short` shows any change under src/, card-values.json or
// gain-law-fit.json, or if modelFingerprint() is not the reference's.
import { createHash } from "node:crypto";
import { existsSync, readdirSync, readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { dirname, relative, resolve } from "node:path";
import { CARD_VALUES_PATH } from "@/card-values";
import { GAIN_LAW_FIT_PATH } from "@/gain-law-file";
import { modelFingerprint } from "@/run-cache";
import {
  cardParametersBody,
  checkFilterFits,
  filterIndexBody,
  filterRateBody,
  filterRateFile,
  filterTableTypesBody,
  GENERATED_RATES_HZ,
  NumberLog,
} from "./cpp-reference-tables";
import { summingIndexBody, summingRateBody, summingRateFile, summingTableTypesBody } from "./cpp-reference-summing";
import { fixtureJson, fixtureReadme } from "./cpp-reference-fixture";
import { lineResponseJson } from "./cpp-reference-line-response";

/** The reference's fingerprint (design 2026-12-16; the committed reports print it). */
const REFERENCE_FINGERPRINT = "077f13213db8e0f0";

const TOOL_DIR = resolve(import.meta.dir, "..");
const SCRIPTS_DIR = resolve(import.meta.dir);
export const REPO_ROOT = resolve(TOOL_DIR, "../..");
const LAB_DIR = resolve(REPO_ROOT, "core/primitives/a-type-encoder");
const FIXTURE_OUT_DIR = resolve(REPO_ROOT, "tests/fixtures/a-type-encoder/adopted-model-reference");

export interface Stamps {
  modelFingerprint: string;
  generatorSha256: string;
  coefficientSha256: string;
  cardValuesSha256: string;
  gainLawFitSha256: string;
}

const sha256 = (bytes: string | Uint8Array): string => createHash("sha256").update(bytes).digest("hex");

/** The generator scripts, in name order: the generator hash's input. */
const GENERATOR_SCRIPTS: readonly string[] = ["cpp-reference-fixture.ts", "cpp-reference-line-response.ts", "cpp-reference-summing.ts", "cpp-reference-tables.ts", "cpp-reference.ts"];

/** sha256 over the bytes of the generator scripts, in GENERATOR_SCRIPTS order; refuses an unlisted cpp-reference*.ts. */
function generatorSha256(): string {
  const found = readdirSync(SCRIPTS_DIR).filter((n) => /^cpp-reference.*\.ts$/.test(n)).sort();
  if (found.join(",") !== GENERATOR_SCRIPTS.join(",")) {
    throw new Error(`cpp-reference: scripts/ holds ${found.join(", ")}, not the listed generator scripts ${GENERATOR_SCRIPTS.join(", ")}`);
  }
  const h = createHash("sha256");
  for (const f of GENERATOR_SCRIPTS) h.update(readFileSync(resolve(SCRIPTS_DIR, f)));
  return h.digest("hex");
}

/** Refuses a changed reference: local changes to its inputs, or another fingerprint. */
function checkReference(): void {
  const paths = [relative(TOOL_DIR, resolve(TOOL_DIR, "src")), relative(TOOL_DIR, CARD_VALUES_PATH), relative(TOOL_DIR, GAIN_LAW_FIT_PATH)];
  const git = Bun.spawnSync(["git", "status", "--short", "--", ...paths], { cwd: TOOL_DIR });
  if (git.exitCode !== 0) throw new Error(`cpp-reference: git status failed: ${git.stderr.toString()}`);
  const changes = git.stdout.toString().trim();
  if (changes !== "") throw new Error(`cpp-reference: the reference has local changes; refusing:\n${changes}`);
  const fp = modelFingerprint();
  if (fp !== REFERENCE_FINGERPRINT) throw new Error(`cpp-reference: model fingerprint ${fp} is not the reference's ${REFERENCE_FINGERPRINT}; refusing`);
}

interface HeaderSpec {
  file: string;
  /** Other generated headers this one includes (file names in the lab directory). */
  includes: readonly string[];
  stampsNamespace: string;
  summary: string;
  models: string;
  omits: string;
  reference: string;
  body: string;
}

/** Text as // comment lines of at most about 100 characters. */
function wrapComment(text: string): string[] {
  const lines: string[] = [];
  let line = "//";
  for (const word of text.split(" ")) {
    if (line.length + word.length + 1 > 100 && line !== "//") {
      lines.push(line);
      line = "//  ";
    }
    line += ` ${word}`;
  }
  lines.push(line);
  return lines;
}

function headerText(h: HeaderSpec, s: Stamps): string {
  return [
    `// ${h.file}: ${h.summary}`,
    "//",
    "// GENERATED by tools/a-type-encoder-research/scripts/cpp-reference.ts --write headers, from the",
    "// frozen TypeScript reference (design docs/superpowers/specs/2026-12-16-a-type-encoder-adopt-",
    "// working-model-design.md and its Correction). Regenerate, never edit; --check verifies it.",
    "// Lab data only: no behaviour. The reference module each value comes from is named beside it.",
    "//",
    ...wrapComment(`Models: ${h.models}`),
    ...wrapComment(`Omits: ${h.omits}`),
    ...wrapComment(`Reference modules: ${h.reference}`),
    "#pragma once",
    "",
    ...(h.includes.length === 0 ? [] : [...h.includes.map((f) => `#include "primitives/a-type-encoder/${f}"`), ""]),
    `namespace acfx::labs::a_type_encoder::generated::${h.stampsNamespace} {`,
    `inline constexpr char kModelFingerprint[] = "${s.modelFingerprint}";`,
    `inline constexpr char kGeneratorSha256[] = "${s.generatorSha256}";`,
    `inline constexpr char kCoefficientSha256[] = "${s.coefficientSha256}";`,
    `inline constexpr char kCardValuesSha256[] = "${s.cardValuesSha256}";`,
    `inline constexpr char kGainLawFitSha256[] = "${s.gainLawFitSha256}";`,
    `}  // namespace acfx::labs::a_type_encoder::generated::${h.stampsNamespace}`,
    "",
    "namespace acfx::labs::a_type_encoder::generated {",
    "",
    h.body,
    "",
    "}  // namespace acfx::labs::a_type_encoder::generated",
    "",
  ].join("\n");
}

/** The generated headers, in memory, and the stamps they carry. */
export function generateHeaders(): { files: Map<string, string>; stamps: Stamps } {
  checkFilterFits((line) => console.log(line));
  const log = new NumberLog();
  const ratesText = GENERATED_RATES_HZ.map((r) => `${r / 1000}`).join(", ");
  const FILTER_TYPES = "a-type-encoder-filter-table-types.h";
  const SUMMING_TYPES = "a-type-encoder-summing-table-types.h";
  const filterReference = "realisation.ts (discretise, bandLimitHz), band-filters.ts, block-sim.ts (bandFilter, iir), gain-element.ts (makeupTransfer), bilinear.ts, compressor-sim.ts.";
  const summingReference = "mna.ts (transientStepper), summing-network.ts (lineNetlist, additionNetlist), c3-measure.ts (BANDS_ON).";
  const specs: HeaderSpec[] = [
    {
      file: "a-type-encoder-card-parameters.h",
      includes: [],
      stampsNamespace: "card_parameters_stamps",
      summary: "the card's component values, junction laws and gain laws, per band.",
      models: "the values the lab reads: the detector's components under CARD_ELEMENTS with every diode exponential, the diode and Qn09 law parameters, the fitted gain laws, the attenuator, limiter and mixing resistors, the derived scalars as the reference computes them, and the output sum.",
      omits: "the PWL diode tangents and the classic detector's values (not the adopted model); the splitter's collector gain; Qn09's unmodelled Gummel-Poon parameters (qn09.ts lists them); the limiter table itself, which the lab builds; every behaviour.",
      reference: "card-values.ts, diode.ts, qn09.ts, detector-elements-circuit.ts, detector.ts, detector-variants.ts, gain-law-file.ts, gain-law.ts, gain-element.ts, limiter.ts, summation.ts, summing-network.ts.",
      body: cardParametersBody(log),
    },
    {
      file: FILTER_TYPES,
      includes: [],
      stampsNamespace: "filter_table_types_stamps",
      summary: "the filter table types and the largest filter order over every rate.",
      models: "the layout of a digital filter (B(z)/A(z), direct form II transposed) and of one rate's filters: the input low-pass, the four band filters and the four make-up sections.",
      omits: "the coefficients (one header per rate) and the index (a-type-encoder-filter-tables.h).",
      reference: filterReference,
      body: filterTableTypesBody(log),
    },
    ...GENERATED_RATES_HZ.map((fs) => ({
      file: filterRateFile(fs),
      includes: [FILTER_TYPES],
      stampsNamespace: `filter_tables_${fs}_stamps`,
      summary: `the input low-pass, band filters and make-up sections at ${fs} Hz.`,
      models: `the chosen digital realisation of the input low-pass and the four band filters, and the make-up sections, at ${fs} Hz.`,
      omits: "the analog transfer functions and the realisation search (only the chosen designs, from the git-ignored design cache); every other rate (its own header); the filters' state, which the lab keeps.",
      reference: filterReference,
      body: filterRateBody(log, fs),
    })),
    {
      file: "a-type-encoder-filter-tables.h",
      includes: [FILTER_TYPES, ...GENERATED_RATES_HZ.map(filterRateFile)],
      stampsNamespace: "filter_tables_stamps",
      summary: "the index of the per-rate filter tables, and the 48 kHz band limits.",
      models: `the generated rates (${ratesText} kHz), kFilterTables over the per-rate headers, and the 48 kHz band limits.`,
      omits: "every other rate; the coefficients themselves (the per-rate headers).",
      reference: filterReference,
      body: filterIndexBody(log),
    },
    {
      file: SUMMING_TYPES,
      includes: [],
      stampsNamespace: "summing_table_types_stamps",
      summary: "the summing-network operator types, sizes and line configurations.",
      models: "the layout of a linear network's trapezoidal step operator (transientStepper's discrete operators), the largest sizes over every rate, and the 16 line-network configurations (every band combination, under the band-off rule) with their classes.",
      omits: "the operators (one header per rate) and the index (a-type-encoder-summing-tables.h); the netlists themselves and the small-signal (acSolve) analysis.",
      reference: summingReference,
      body: summingTableTypesBody(log),
    },
    ...GENERATED_RATES_HZ.map((fs) => ({
      file: summingRateFile(fs),
      includes: [SUMMING_TYPES],
      stampsNamespace: `summing_tables_${fs}_stamps`,
      summary: `the summing networks' trapezoidal step operators at ${fs} Hz.`,
      models: `the addition network and the 16 line-network configurations as transientStepper's discrete operators (inverse nodal matrix, input matrix, capacitor companions) at ${fs} Hz.`,
      omits: "every other rate (its own header); the capacitor history, which the lab keeps.",
      reference: summingReference,
      body: summingRateBody(log, fs),
    })),
    {
      file: "a-type-encoder-summing-tables.h",
      includes: [SUMMING_TYPES, ...GENERATED_RATES_HZ.map(summingRateFile)],
      stampsNamespace: "summing_tables_stamps",
      summary: "the index of the per-rate summing tables.",
      models: `kSummingTables over the per-rate headers, at ${ratesText} kHz.`,
      omits: "every other rate; the operators themselves (the per-rate headers).",
      reference: summingReference,
      body: summingIndexBody(log),
    },
  ];
  const stamps: Stamps = {
    modelFingerprint: modelFingerprint(),
    generatorSha256: generatorSha256(),
    coefficientSha256: sha256(log.texts.join("\n")),
    cardValuesSha256: sha256(readFileSync(CARD_VALUES_PATH)),
    gainLawFitSha256: sha256(readFileSync(GAIN_LAW_FIT_PATH)),
  };
  const files = new Map<string, string>();
  for (const h of specs) {
    const text = headerText(h, stamps);
    const lines = text.split("\n").length - 1;
    if (lines > 500) throw new Error(`cpp-reference: ${h.file} has ${lines} lines, over 500: split it`);
    files.set(resolve(LAB_DIR, h.file), text);
  }
  return { files, stamps };
}

function write(files: ReadonlyMap<string, string>): void {
  for (const [path, text] of files) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
    console.log(`wrote ${relative(REPO_ROOT, path)} (${Buffer.byteLength(text)} bytes)`);
  }
}

/** True when every file on disk equals its regenerated text; prints the first differing line otherwise. */
function check(files: ReadonlyMap<string, string>): boolean {
  let same = true;
  for (const [path, text] of files) {
    const name = relative(REPO_ROOT, path);
    if (!existsSync(path)) {
      console.log(`${name}: missing`);
      same = false;
      continue;
    }
    const disk = readFileSync(path, "utf8");
    if (disk === text) {
      console.log(`${name}: identical`);
      continue;
    }
    same = false;
    const want = text.split("\n");
    const got = disk.split("\n");
    const n = Math.max(want.length, got.length);
    for (let i = 0; i < n; i++) {
      if (want[i] !== got[i]) {
        console.log(`${name}: differs at line ${i + 1}\n  regenerated: ${want[i] ?? "(end of file)"}\n  on disk:     ${got[i] ?? "(end of file)"}`);
        break;
      }
    }
  }
  return same;
}

/** True when every file on disk equals its regenerated text, silently. */
function sameOnDisk(files: ReadonlyMap<string, string>): boolean {
  for (const [path, text] of files) if (!existsSync(path) || readFileSync(path, "utf8") !== text) return false;
  return true;
}

/** The fixture and its README, in memory, stamped as the headers (which must be current on disk). */
function generateFixture(): Map<string, string> {
  const headers = generateHeaders();
  if (!sameOnDisk(headers.files)) throw new Error("cpp-reference: the headers on disk differ from their regeneration; run --write headers first");
  const started = performance.now();
  const json = fixtureJson(headers.stamps, (what) => console.log(`fixture: ${what} (${((performance.now() - started) / 1000).toFixed(1)} s)`));
  console.log(`fixture: generated in ${((performance.now() - started) / 1000).toFixed(1)} s`);
  return new Map([
    [resolve(FIXTURE_OUT_DIR, "adopted-model-reference.json"), json],
    [resolve(FIXTURE_OUT_DIR, "README.md"), fixtureReadme(headers.stamps)],
    [resolve(FIXTURE_OUT_DIR, "line-response.json"), lineResponseJson(headers.stamps)],
  ]);
}

const USAGE = "usage: bun scripts/cpp-reference.ts --write headers | --check headers | --write fixture | --check fixture";

function main(argv: readonly string[]): number {
  const [mode, target, ...rest] = argv;
  if ((mode !== "--write" && mode !== "--check") || (target !== "headers" && target !== "fixture") || rest.length > 0) {
    console.error(USAGE);
    return 2;
  }
  checkReference();
  let files: Map<string, string>;
  if (target === "headers") {
    const generated = generateHeaders();
    console.log(`stamps: ${JSON.stringify(generated.stamps)}`);
    files = generated.files;
  } else {
    files = generateFixture();
  }
  if (mode === "--write") {
    write(files);
    return 0;
  }
  return check(files) ? 0 : 1;
}

if (import.meta.main) process.exit(main(process.argv.slice(2)));
