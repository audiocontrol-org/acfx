import { afterEach, beforeEach, expect, test } from "bun:test";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { CARD_VALUES_PATH } from "@/card-values";
import { GAIN_LAW_FIT_PATH } from "@/gain-law-file";
import { fingerprintOf, MODEL_DATA_PATHS } from "@/run-cache";

let dir = "";
let a = "";
let b = "";
let src = "";
let srcFile = "";

beforeEach(() => {
  dir = mkdtempSync(join(tmpdir(), "run-cache-test-"));
  a = join(dir, "a.json");
  b = join(dir, "b.json");
  src = join(dir, "src");
  srcFile = join(src, "model.ts");
  writeFileSync(a, '{"a":1}');
  writeFileSync(b, '{"b":2}');
  mkdirSync(src);
  writeFileSync(srcFile, "export const x = 1;\n");
});

afterEach(() => {
  rmSync(dir, { recursive: true, force: true });
});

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
  const middle = fingerprintOf([a, b], src);
  writeFileSync(a, `${readFileSync(a, "utf8")} `);
  expect(fingerprintOf([a, b], src)).not.toBe(middle);
});

test("a change in a src file changes the fingerprint", () => {
  const before = fingerprintOf([a, b], src);
  writeFileSync(srcFile, `${readFileSync(srcFile, "utf8")} `);
  expect(fingerprintOf([a, b], src)).not.toBe(before);
});

test("a missing data file throws and names it", () => {
  expect(() => fingerprintOf([a, join(dir, "absent.json")], src)).toThrow("absent.json");
});
