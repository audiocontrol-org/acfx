// Every provenance row, in write-up order: band filters (Task 3), detector (Task 4), gain law
// and limiter (Task 9, Task 6), and the sums (Task 6).
import { loadCardValuesFile, type CardValuesFile } from "@/card-values";
import { buildRow, type ProvenanceRow } from "@/provenance";
import { detectorRows } from "@/provenance-detector";
import { filterRows } from "@/provenance-filters";
import { gainRows } from "@/provenance-gain";
import { sumRows } from "@/provenance-sums";

export function provenanceRows(card: CardValuesFile = loadCardValuesFile()): ProvenanceRow[] {
  const specs = [...filterRows(), ...detectorRows(), ...gainRows(), ...sumRows()];
  const rows = specs.map((s) => buildRow(s, card));
  const seen = new Set<string>();
  for (const r of rows) {
    const key = `${r.group} | ${r.name}`;
    if (seen.has(key)) throw new Error(`provenance: duplicate row ${key}`);
    seen.add(key);
  }
  return rows;
}
