// Concrete CAT22 designators named in a text, and those the card values do not hold.
//
// A concrete designator is a capital R, C, Q or D followed by exactly three digits (R109,
// Q530). Generic notation (Rn09, Dn00) and other tokens (tp33, C2, SPF321) are not
// designators. A designator is known if it is in the card values' entries or in its
// separate semiconductors array.
import type { CardValuesFile } from "@/card-values";

const DESIGNATOR = /\b[RCQD]\d{3}\b/g;

/** Every concrete designator in text, once each, sorted. */
export function findDesignators(text: string): string[] {
  const found = new Set<string>();
  for (const match of text.matchAll(DESIGNATOR)) found.add(match[0]);
  return [...found].sort();
}

/** The concrete designators in text that the card values file does not hold, sorted. */
export function missingDesignators(text: string, file: CardValuesFile): string[] {
  const known = new Set<string>([
    ...file.entries.map((e) => e.designator),
    ...file.semiconductors.map((s) => s.designator),
  ]);
  return findDesignators(text).filter((d) => !known.has(d));
}
