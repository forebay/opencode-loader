import { execFileSync } from "node:child_process";
import { mkdtempSync, readdirSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { LOADER_BUNDLE, REPOSITORY, SPISOR_HOST } from "../scripts/library-build.ts";

const PACKAGE = JSON.parse(readFileSync(join(REPOSITORY, "package.json"), "utf8")) as { name: string; version: string };
const STANDARD = JSON.parse(readFileSync(join(REPOSITORY, "standard.json"), "utf8")) as { application: { entry: { runsInProcess: boolean } } };

let base: string;

beforeEach(() => {
  base = mkdtempSync(join(tmpdir(), "loader-standard-"));
});

afterEach(() => {
  rmSync(base, { recursive: true, force: true });
});

describe("the loader's standard", () => {
  it("runs its entry inside OpenCode's own process", () => {
    expect(STANDARD.application.entry.runsInProcess).toBe(true);
  });
});

describe("the loader's host bundle", () => {
  it("holds only a host.json carrying standard.json under the package's name and version on the native runtime", () => {
    expect(readdirSync(LOADER_BUNDLE)).toEqual(["host.json"]);
    const manifest = JSON.parse(readFileSync(join(LOADER_BUNDLE, "host.json"), "utf8")) as Record<string, unknown>;
    expect(manifest).toEqual({ kind: "host", id: PACKAGE.name, version: PACKAGE.version, runtime: "native", ...STANDARD });
  });

  it("is listed by spisor-host's catalog build as a host with its application", () => {
    execFileSync(SPISOR_HOST, ["catalog", "build", "--host", LOADER_BUNDLE, "--out", base], { encoding: "utf8" });
    const catalog = JSON.parse(readFileSync(join(base, "catalog.json"), "utf8")) as { items: Record<string, unknown> };
    expect(catalog.items[PACKAGE.name]).toMatchObject({ kind: "host", runtime: "native", application: STANDARD.application });
  });
});
