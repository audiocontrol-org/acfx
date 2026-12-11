import { spawnSync } from "node:child_process";
import { AUDITED_PATHS } from "@/audit-source";

function git(checkout: string, args: readonly string[]): string {
  const r = spawnSync("git", ["-C", checkout, ...args], { encoding: "utf8" });
  if (r.status !== 0) throw new Error(`git ${args.join(" ")} failed in ${checkout}: ${r.stderr}`);
  return r.stdout;
}

export function checkoutHead(checkout: string): string {
  return git(checkout, ["rev-parse", "HEAD"]).trim();
}

export function checkoutDirty(checkout: string): string {
  return git(checkout, ["status", "--porcelain", "--", ...AUDITED_PATHS]);
}
