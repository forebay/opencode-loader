import { execFileSync, spawnSync } from "node:child_process";
import type { SpawnSyncReturns } from "node:child_process";
import { copyFileSync, cpSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { bundlePlugin } from "@weivel/typescript/bundle";
import {
  FOREBAY_LIBRARY,
  FOREBAY_LIBRARY_BINARIES,
  LIBRARY_BUNDLES,
  LOADER_PROGRAM_BUNDLE,
  CONNECTOR_STUB,
  DRAWING_BUNDLE,
  SIBLINGS,
  SPISOR_HOST,
  STAGE_BUNDLE,
  sharedLibraryName,
} from "../scripts/library-build.ts";
import { FRONT_DOOR, NO_UPSTREAM } from "./home.js";
import { bundledProvider, providerManifest } from "./provider.js";

const RUN_TIMEOUT_MILLISECONDS = 180000;

/** A temp machine: its base directory and the environment every process of the test runs with. */
export interface World {
  base: string;
  environment: Record<string, string>;
}

function platformKey(): string {
  return execFileSync(STAGE_BUNDLE, ["platform"], { encoding: "utf8" }).trim();
}

/** forebay-library as a catalog folder: its declaration, its binary and its contract schemas. */
function stagedForebayLibrary(stage: string): string {
  const directory = join(stage, "forebay-library");
  mkdirSync(directory, { recursive: true });
  copyFileSync(join(FOREBAY_LIBRARY, "library.json"), join(directory, "library.json"));
  copyFileSync(join(FOREBAY_LIBRARY_BINARIES, sharedLibraryName("forebay_library")), join(directory, sharedLibraryName("forebay_library")));
  cpSync(join(FOREBAY_LIBRARY, "contracts"), join(directory, "contracts"), { recursive: true });
  return directory;
}

/** A plugin as a catalog folder: its plugin.json, and `bundle` at the entry it names. */
function stagedPlugin(stage: string, id: string, manifest: { entry: string }, bundle: string): string {
  const directory = join(stage, id);
  mkdirSync(dirname(join(directory, manifest.entry)), { recursive: true });
  copyFileSync(bundle, join(directory, manifest.entry));
  writeFileSync(join(directory, "plugin.json"), JSON.stringify(manifest));
  return directory;
}

async function stagedFrontDoor(stage: string): Promise<string> {
  const source = join(SIBLINGS, FRONT_DOOR);
  const manifest = JSON.parse(readFileSync(join(source, "plugin.json"), "utf8")) as { entry: string; bundle: { entry: string }; config: { defaults: Record<string, unknown> } };
  manifest.config.defaults.upstream = NO_UPSTREAM;
  return stagedPlugin(stage, FRONT_DOOR, manifest, await bundlePlugin(join(source, manifest.bundle.entry), join(stage, "bundled", FRONT_DOOR)));
}

/** connector-stub, a connector written in C, as its own build left it. */
function stagedProviderStub(stage: string): string {
  const manifest = JSON.parse(readFileSync(join(CONNECTOR_STUB, "plugin.json"), "utf8")) as { entry: string };
  return stagedPlugin(stage, "connector-stub", manifest, join(CONNECTOR_STUB, "build", "bin", manifest.entry));
}

/** Runs spisor-host with `parameters` in the world's environment, answering the whole run. */
function spisorHost(world: World, parameters: string[]): SpawnSyncReturns<string> {
  return ran(world, SPISOR_HOST, parameters);
}

/** Runs the `oc` an install made, as the user types it. */
export function typedOc(world: World, parameters: string[]): SpawnSyncReturns<string> {
  return ran(world, join(world.environment.SPISOR_STATE!, "bin", process.platform === "win32" ? "oc.exe" : "oc"), parameters);
}

function ran(world: World, program: string, parameters: string[]): SpawnSyncReturns<string> {
  return spawnSync(program, parameters, { cwd: world.base, env: world.environment, encoding: "utf8", timeout: RUN_TIMEOUT_MILLISECONDS });
}

/** Runs spisor-host, refusing anything but a success. */
export function checkedSpisorHost(world: World, parameters: string[]): string {
  const run = spisorHost(world, parameters);
  if (run.status === 0) return run.stdout;
  throw new Error(`spisor-host ${parameters.join(" ")} answered ${run.status}: ${run.stdout}\n${run.stderr}\n${run.error?.message ?? ""}`);
}

/**
 * Builds a local catalog of the library's spisor-host, runtime, c-host and typescript-host bundles, forebay-library,
 * this loader's program, a stand-in for what draws its pages, opencode-proxy, connector-stub and the test provider under `settings`, answering its index.
 */
export async function builtCatalog(world: World, settings: Record<string, unknown>): Promise<string> {
  const stage = join(world.base, "stage");
  mkdirSync(stage, { recursive: true });
  const platform = platformKey();
  const provider = stagedPlugin(stage, "test-provider", providerManifest(settings), await bundledProvider(join(stage, "bundled", "provider")));
  const catalog = join(world.base, "catalog");
  checkedSpisorHost(world, [
    "catalog",
    "build",
    "--plugin",
    await stagedFrontDoor(stage),
    "--plugin",
    provider,
    "--plugin",
    stagedProviderStub(stage),
    ...["spisor-host", "c-host", "typescript-host"].flatMap((host) => ["--host", `${join(LIBRARY_BUNDLES, host)}@${platform}`]),
    "--host",
    `${LOADER_PROGRAM_BUNDLE}@${platform}`,
    "--library",
    `runtime=${join(LIBRARY_BUNDLES, "runtime")}@${platform}`,
    "--library",
    `forebay-library=${stagedForebayLibrary(stage)}@${platform}`,
    "--library",
    `terminal-pages=${DRAWING_BUNDLE}@${platform}`,
    "--out",
    catalog,
  ]);
  return join(catalog, "catalog.json");
}
