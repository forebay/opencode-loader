import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, realpathSync, rmSync, writeFileSync } from "node:fs";
import { readFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { bundlePlugin } from "@weivel/typescript/bundle";
import type { BoundDefinition } from "@weivel/typescript/host";
import { describedLibrary } from "@weivel/typescript/testing";
import { filesUnder } from "../siblings/opencode-proxy/test/fixtures/real-home.js";
import {
  ENTRY_FILE,
  FOREBAY_LIBRARY,
  FOREBAY_LIBRARY_BINARIES,
  LIBRARY_BUNDLES,
  LOADER_BUNDLE,
  RUNTIME_TESTING,
  SIBLINGS,
  sharedLibraryName,
} from "../scripts/library-build.ts";

export const LOADER = "opencode-loader";
export const FRONT_DOOR = "opencode-proxy";

const APPLICATION_LAYER = 1;

/** Where the front door sends what no provider serves, on this machine and closed, so that no test reaches a vendor. */
export const NO_UPSTREAM = "http://127.0.0.1:9";

interface PluginManifest {
  id: string;
  version: string;
  entry: string;
  bundle: { entry: string };
}

/** A plugin a home is laid out with: its plugin.json, its bundle and its settings. */
export interface Install {
  manifest: Record<string, unknown>;
  entry_source: string;
  settings: Record<string, unknown>;
}

interface LaidOutHome {
  variables: Array<{ name: string; value: string }>;
  home: string;
  installs: Array<{ settings_file: string }>;
}

/** A temp machine holding a runtime home with the loader's entry written into OpenCode's config folder. */
export interface Home {
  base: string;
  /** The places runtime-testing set, as a process started in the home inherits them. */
  places: Record<string, string>;
  /** The loader's application home, OpenCode's config folder, which holds the written entry. */
  opencodeConfig: string;
  entry: string;
  /** The settings file of the front door. */
  frontDoorSettings: string;
  remove(): void;
}

/** forebay-library as a hinted library folder: its declaration, its binary and its contract schemas. */
function stagedForebayLibrary(stage: string): { directory: string; binary: string } {
  const directory = join(stage, "forebay-library");
  const binary = join(directory, sharedLibraryName("forebay_library"));
  mkdirSync(directory, { recursive: true });
  copyFileSync(join(FOREBAY_LIBRARY, "library.json"), join(directory, "library.json"));
  copyFileSync(join(FOREBAY_LIBRARY_BINARIES, sharedLibraryName("forebay_library")), binary);
  cpSync(join(FOREBAY_LIBRARY, "contracts"), join(directory, "contracts"), { recursive: true });
  return { directory, binary };
}

/** The front door checked out at siblings/opencode-proxy, its manifest and its entry bundled into `stage`. */
async function frontDoorInstall(stage: string): Promise<Install> {
  const source = join(SIBLINGS, FRONT_DOOR);
  const manifest = JSON.parse(readFileSync(join(source, "plugin.json"), "utf8")) as PluginManifest;
  const bundle = await bundlePlugin(join(source, manifest.bundle.entry), join(stage, FRONT_DOOR));
  return { manifest: { ...manifest }, entry_source: bundle, settings: { upstream: NO_UPSTREAM } };
}

/** Calls `use` with runtime-testing's service, then unloads it. */
async function withRuntimeTesting<Answer>(use: (testing: BoundDefinition) => Promise<Answer>): Promise<Answer> {
  const testing = describedLibrary(RUNTIME_TESTING);
  try {
    return await use(testing.described.get("runtime.testing")!);
  } finally {
    await testing.close();
  }
}

/** Calls `use` with runtime's services, then unloads runtime. */
async function withRuntime<Answer>(use: (described: ReadonlyMap<string, BoundDefinition>) => Promise<Answer>): Promise<Answer> {
  const runtime = describedLibrary(join(LIBRARY_BUNDLES, "runtime"));
  try {
    return await use(runtime.described);
  } finally {
    await runtime.close();
  }
}

/**
 * Lays the home out with the loader's own bundle as the registered host, so a start reads the standard that requires
 * the front door, the staged typescript-host, and the front door and `plugins` installed and enabled.
 */
async function laidOut(base: string, stage: string, plugins: readonly Install[]): Promise<LaidOutHome> {
  const runtime = join(LIBRARY_BUNDLES, "runtime");
  const forebayLibrary = stagedForebayLibrary(stage);
  const installs = [await frontDoorInstall(stage), ...plugins];
  return withRuntimeTesting(
    async (testing) =>
      (await testing.lay_out_home!({
        argument: {
          base,
          host_id: LOADER,
          installs,
          libraries: [
            { id: "runtime", version: null, directory: runtime, binary: join(runtime, sharedLibraryName("runtime")) },
            { id: "forebay-library", version: null, ...forebayLibrary },
          ],
          holder: 0,
          layers: [],
          items: [join(LIBRARY_BUNDLES, "typescript-host"), LOADER_BUNDLE],
        },
      })) as LaidOutHome,
  );
}

/** Writes the entry as the program registers it, and answers where. */
function writtenEntry(places: Record<string, string>, opencodeConfig: string): string {
  return execFileSync(ENTRY_FILE, [opencodeConfig, places.SPISOR_CACHE!], { encoding: "utf8" });
}

/**
 * Lays out a runtime home under the system's temporary folder through runtime-testing, then writes the loader's entry
 * into the loader's application home as an install would. `plugins` bundles the plugins it holds beside the front door
 * into the folder it is given.
 */
export async function homeWithEntry(plugins: (stage: string) => Promise<Install[]> = async () => []): Promise<Home> {
  const base = realpathSync(mkdtempSync(join(tmpdir(), "ocl-in-process-")));
  const remove = (): void => rmSync(base, { recursive: true, force: true, maxRetries: 10, retryDelay: 500 });
  try {
    const home = join(base, "home");
    const stage = join(base, "stage");
    mkdirSync(home);
    mkdirSync(stage);
    const laid = await laidOut(home, stage, await plugins(stage));
    const places = Object.fromEntries(laid.variables.map((variable) => [variable.name, variable.value]));
    const entry = writtenEntry(places, laid.home);
    return { base, places, opencodeConfig: laid.home, entry, frontDoorSettings: laid.installs[0]!.settings_file, remove };
  } catch (error) {
    remove();
    throw error;
  }
}

/** Writes a setting of the loader's own into its application layer, as a user editing its settings file would. */
export function setLoaderSetting(home: Home, key: string, value: unknown): Promise<void> {
  return withRuntime(async (described) => {
    await described.get("settings")!.set!({ scope: { home: home.opencodeConfig, portable: home.places.SPISOR_HOME }, change: { key, value, layer: APPLICATION_LAYER } });
  });
}

type Bound = "START_BOUND_MILLISECONDS" | "STOP_BOUND_MILLISECONDS" | "SETTLE_MILLISECONDS" | "QUIET_MILLISECONDS" | "HOLD_MILLISECONDS";

/** Gives a bound of the written entry another length until the answer is called, a shorter one where a test waits it out. */
export function changedBound(home: Home, name: Bound, milliseconds: number): () => void {
  const text = readFileSync(home.entry, "utf8");
  const changed = text.replace(new RegExp(`(const ${name} = )\\d+`), `$1${milliseconds}`);
  if (changed === text) throw new Error(`${home.entry} names no other ${name}`);
  writeFileSync(home.entry, changed);
  return () => writeFileSync(home.entry, text);
}

/** Has the written entry run `script` with this Node in the place of the loader's session, until the answer is called. */
export function replacedKeeper(home: Home, script: string): () => void {
  const path = join(home.base, "keeper.mjs");
  const text = readFileSync(home.entry, "utf8");
  writeFileSync(path, script);
  const written = text.replace(/^const BOOT = .*$/m, `const BOOT = ${JSON.stringify(process.execPath)};`).replace("spawn(BOOT, [LOADER_ID,", `spawn(BOOT, [${JSON.stringify(path)},`);
  if (written === text) throw new Error(`${home.entry} names no program that keeps the session`);
  writeFileSync(home.entry, written);
  return () => writeFileSync(home.entry, text);
}

/** Stores a model map in the settings of opencode-proxy, which had none stored, until the answer is called. */
export function storeModelMap(home: Home, modelMap: object): () => void {
  mkdirSync(dirname(home.frontDoorSettings), { recursive: true });
  writeFileSync(home.frontDoorSettings, JSON.stringify({ routing: { modelMap } }), { flag: "wx" });
  return () => rmSync(home.frontDoorSettings);
}

/** The installed typescript-host bundle the in-process entry loads: its folder in the home's cache. */
export function installedLanguageHost(home: Home): string {
  const cache = home.places.SPISOR_CACHE!;
  const inUse = JSON.parse(readFileSync(join(cache, "hosts", "spisor-host.json"), "utf8")) as { hosts: Record<string, { host: string }> };
  return join(cache, "bundles", "typescript-host", inUse.hosts["typescript-host"]!.host);
}

/** The files in `state` that record a run of the loader's host, a killed one's until the next start reads them. */
export function runRecords(state: string): string[] {
  const folder = join(state, "bundles", "runs", LOADER);
  return existsSync(folder) ? readdirSync(folder) : [];
}

/** What the process of `record` says it runs, by id; undefined for a record that is gone meanwhile. */
function recordedRun(state: string, record: string): Record<string, string> | undefined {
  try {
    return (JSON.parse(readFileSync(join(state, "bundles", "runs", LOADER, record), "utf8")) as { run: Record<string, string> }).run;
  } catch {
    return undefined;
  }
}

/** Those of runRecords whose host runs the front door. */
export function frontDoorRecords(state: string): string[] {
  return runRecords(state).filter((record) => recordedRun(state, record)?.[FRONT_DOOR] !== undefined);
}

/** The processes recorded in `state` in which the loader's own program runs, with none of `plugins`. */
export function programProcesses(state: string, plugins: readonly string[]): number[] {
  const runsNoPlugin = (run: Record<string, string>): boolean => plugins.every((plugin) => run[plugin] === undefined);
  return runRecords(state)
    .filter((record) => runsNoPlugin(recordedRun(state, record) ?? { [plugins[0]!]: "" }))
    .map((record) => Number.parseInt(record, 10));
}

/** The process running the layer of this loader in `language` beside the application, or undefined while none does. */
export function layerProcess(state: string, language: string): number | undefined {
  const path = join(state, "processes", `${LOADER}.${language}.json`);
  if (!existsSync(path)) return undefined;
  return (JSON.parse(readFileSync(path, "utf8")) as { pid: number | null }).pid ?? undefined;
}

/** The runs in `state` that runtime takes for living, as every start asks, which deletes the records of the others. */
export function liveRuns(state: string): Promise<unknown[]> {
  return withRuntime(async (described) => ((await described.get("processes.2")!.live_runs!({ argument: { state } })) as { runs: unknown[] }).runs);
}

/** Records a run of the loader's host in this process, which lives. */
export function recordRunHere(state: string): Promise<void> {
  return withRuntime(async (described) => {
    await described.get("processes.2")!.record_run!({ argument: { state, host_id: LOADER, run: [{ id: LOADER, version: "1.0.0" }] } });
  });
}

/** Points the installed typescript-host bundle's in-process entry at a module of `source`, until the answer is called. */
export function replacedInProcessEntry(home: Home, source: (original: string) => string): () => void {
  const bundle = installedLanguageHost(home);
  const path = join(bundle, "host.json");
  const text = readFileSync(path, "utf8");
  const manifest = JSON.parse(text) as { inProcessEntry: string };
  writeFileSync(join(bundle, "replaced.mjs"), source(manifest.inProcessEntry));
  writeFileSync(path, JSON.stringify({ ...manifest, inProcessEntry: "replaced.mjs" }));
  return () => writeFileSync(path, text);
}

async function digestOf(path: string): Promise<string> {
  const bytes = await readFile(path).catch(() => undefined);
  return bytes === undefined ? "unreadable" : createHash("sha256").update(bytes).digest("hex");
}

/** Every file under `folders` with a digest of what it holds, since the user's own programs write some again unchanged. */
export async function contentsUnder(folders: readonly string[]): Promise<Map<string, string>> {
  const files = await filesUnder(folders);
  const digests = new Map<string, string>();
  for (const [path, kind] of files) digests.set(path, kind === "folder" ? kind : await digestOf(path));
  return digests;
}

/** The real places and secrets file a host given `environment` and no home resolves, as runtime's places answer them. */
export function realPlaces(environment: NodeJS.ProcessEnv): Promise<string[]> {
  const variables = Object.entries(environment).flatMap(([name, value]) => (value === undefined ? [] : [{ name, value }]));
  return withRuntimeTesting(async (testing) => ((await testing.real_places!({ argument: { environment: variables } })) as { paths: string[] }).paths);
}
