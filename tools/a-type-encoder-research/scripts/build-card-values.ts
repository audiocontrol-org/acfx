// Usage: bun scripts/build-card-values.ts <audio-circuits-checkout> <auditCommit>
// Writes docs/a-type-encoder/research/data/card-values.json from the checkout. Refuses
// unless the checkout HEAD is <auditCommit> and circuits/cat22 is clean.
import { writeFileSync } from "node:fs";
import { checkRevision } from "@/card-compare";
import { checkoutDirty, checkoutHead } from "@/audit-git";
import { readAuditEntries, TOLERANCE_DEFAULTS } from "@/audit-source";
import { CARD_VALUES_PATH } from "@/card-values";

const [checkout, auditCommit] = process.argv.slice(2);
if (checkout === undefined || auditCommit === undefined) {
  console.error("usage: build-card-values.ts <audio-circuits-checkout> <auditCommit>");
  process.exit(2);
}
const refusal = checkRevision(checkoutHead(checkout), checkoutDirty(checkout), auditCommit);
if (refusal !== null) {
  console.error(`refused: ${refusal}`);
  process.exit(2);
}
const { entries, semiconductors } = await readAuditEntries(checkout);
const file = { auditCommit, toleranceDefaults: TOLERANCE_DEFAULTS, entries, semiconductors };
writeFileSync(CARD_VALUES_PATH, `${JSON.stringify(file, null, 2)}\n`);
console.log(`wrote ${entries.length} entries and ${semiconductors.length} semiconductors to ${CARD_VALUES_PATH}`);
