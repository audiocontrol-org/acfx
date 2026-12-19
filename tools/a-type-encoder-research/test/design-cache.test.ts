import { expect, test } from "bun:test";
import { basename } from "node:path";
import { designProducerFiles, designProducerHash } from "@/design-cache";

test("the design producer files are sos-design.ts and its @/ import closure", () => {
  const names = designProducerFiles().map((p) => basename(p));
  expect(names).toContain("sos-design.ts");
  // Direct imports of sos-design.ts.
  for (const n of ["analog.ts", "bilinear.ts", "digital.ts", "iir-optimise.ts", "poly-roots.ts"]) {
    expect(names).toContain(n);
  }
  // Transitive: iir-optimise.ts imports least-squares.ts.
  expect(names).toContain("least-squares.ts");
  expect(names).not.toContain("design-cache.ts");
  expect(names).not.toContain("run-cache.ts");
  expect([...names].sort()).toEqual(names);
});

test("designProducerHash is 16 hex characters and stable", () => {
  expect(designProducerHash()).toMatch(/^[0-9a-f]{16}$/);
  expect(designProducerHash()).toBe(designProducerHash());
});
