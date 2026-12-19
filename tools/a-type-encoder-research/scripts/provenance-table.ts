// Usage: bun scripts/provenance-table.ts
// Writes docs/a-type-encoder/research/provenance.md: one row per DSP parameter of the block
// model, from card-values.json, the Task 3 and 4 code and outputs (data/filters-report.txt) and
// data/gain-law-fit.json. Throws on any missing input or empty field.
import { writeFileSync } from "node:fs";
import { loadCardValuesFile } from "@/card-values";
import { PROVENANCE_DOC_PATH, renderProvenanceDoc } from "@/provenance";
import { provenanceRows } from "@/provenance-rows";

const card = loadCardValuesFile();
const rows = provenanceRows(card);
writeFileSync(PROVENANCE_DOC_PATH, renderProvenanceDoc(rows, card.auditCommit));
console.log(`wrote ${rows.length} rows to ${PROVENANCE_DOC_PATH}`);
