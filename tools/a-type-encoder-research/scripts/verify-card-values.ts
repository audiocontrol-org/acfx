// Usage: bun scripts/verify-card-values.ts <audio-circuits-checkout>
// Exit 2: wrong revision or local changes under circuits/cat22 (reason printed).
// Exit 1: any mismatch or designator the checkout does not have. Exit 0: all match.
import { checkoutDirty, checkoutHead } from "@/audit-git";
import { readAuditEntries } from "@/audit-source";
import { checkRevision, compareSemiconductors, compareValues } from "@/card-compare";
import { loadCardValuesFile } from "@/card-values";

const checkout = process.argv[2];
if (checkout === undefined) {
  console.error("usage: verify-card-values.ts <audio-circuits-checkout>");
  process.exit(2);
}
const ours = loadCardValuesFile();
const head = checkoutHead(checkout);
const refusal = checkRevision(head, checkoutDirty(checkout), ours.auditCommit);
if (refusal !== null) {
  console.error(`refused: ${refusal}`);
  process.exit(2);
}
const theirs = await readAuditEntries(checkout);
const mismatches = [
  ...compareValues(new Map(ours.entries.map((e) => [e.designator, e])), new Map(theirs.entries.map((e) => [e.designator, e]))),
  ...compareSemiconductors(ours.semiconductors, theirs.semiconductors),
];
console.log(`audio-circuits commit ${head}`);
console.log(`checked ${ours.entries.length} entries and ${ours.semiconductors.length} semiconductors`);
for (const line of mismatches) console.log(`MISMATCH ${line}`);
console.log(`${mismatches.length} mismatches`);
process.exit(mismatches.length === 0 ? 0 : 1);
