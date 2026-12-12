// Usage: bun scripts/check-designators.ts <file> [<file> ...]
// Lists every concrete designator ([RCQD] and three digits) named in the files that is not
// in docs/a-type-encoder/research/data/card-values.json (entries or semiconductors). Exits 1
// if any is missing, 0 if every one is present.
import { readFileSync } from "node:fs";
import { loadCardValuesFile } from "@/card-values";
import { findDesignators, missingDesignators } from "@/designators";

const files = process.argv.slice(2);
if (files.length === 0) {
  console.error("usage: check-designators.ts <file> [<file> ...]");
  process.exit(2);
}
const card = loadCardValuesFile();
let missingCount = 0;
for (const file of files) {
  const text = readFileSync(file, "utf8");
  const named = findDesignators(text);
  const missing = missingDesignators(text, card);
  missingCount += missing.length;
  if (missing.length === 0) {
    console.log(`${file}: ${named.length} designators, all in card-values.json`);
  } else {
    console.log(`${file}: ${missing.length} of ${named.length} designators missing from card-values.json:`);
    for (const d of missing) console.log(`  ${d}`);
  }
}
process.exit(missingCount === 0 ? 0 : 1);
