import { copyFileSync, cpSync, mkdirSync, mkdtempSync, readFileSync, realpathSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { bundlePlugin } from "@weivel/typescript/bundle";
import { describedLibrary } from "@weivel/typescript/testing";
import { FOREBAY_LIBRARY, FOREBAY_LIBRARY_BINARIES, LIBRARY_BUNDLES, REPOSITORY, RUNTIME_TESTING, SIBLINGS, sharedLibraryName } from "../scripts/library-build.ts";

export const LOADER = "opencode-loader";
export const LANGUAGE = "typescript";
export const FRONT_DOOR = "opencode-proxy";

const STANDARD = JSON.parse(readFileSync(join(REPOSITORY, "standard.json"), "utf8")) as { application: Record<string, unknown> };

interface PluginManifest {
  id: string;
  version: string;
  entry: string;
  bundle: { entry: string };
}

interface LaidOutHome {
  variables: Array<{ name: string; value: string }>;
  home: string;
}

/** A temp machine holding a runtime home with the loader's entry written into OpenCode's config folder. */
export interface Home {
  base: string;
  /** The places runtime-testing set, as a process started in the home inherits them. */
  places: Record<string, string>;
  /** The loader's application home, OpenCode's config folder, which holds the written entry. */
  opencodeConfig: string;
  entry: string;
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
async function frontDoorInstall(stage: string): Promise<{ manifest: PluginManifest; entry_source: string; settings: Record<string, unknown> }> {
  const source = join(SIBLINGS, FRONT_DOOR);
  const manifest = JSON.parse(readFileSync(join(source, "plugin.json"), "utf8")) as PluginManifest;
  const bundle = await bundlePlugin(join(source, manifest.bundle.entry), join(stage, FRONT_DOOR));
  return { manifest, entry_source: bundle, settings: {} };
}

async function laidOut(base: string, stage: string): Promise<LaidOutHome> {
  const testing = describedLibrary(RUNTIME_TESTING);
  const runtime = join(LIBRARY_BUNDLES, "runtime");
  const forebayLibrary = stagedForebayLibrary(stage);
  try {
    return (await testing.described.get("runtime.testing")!.lay_out_home!({
      argument: {
        base,
        host_id: LOADER,
        installs: [await frontDoorInstall(stage)],
        libraries: [
          { id: "runtime", version: null, directory: runtime, binary: join(runtime, sharedLibraryName("runtime")) },
          { id: "forebay-library", version: null, ...forebayLibrary },
        ],
        holder: 0,
        layers: [],
        items: [join(LIBRARY_BUNDLES, "typescript-host")],
      },
    })) as LaidOutHome;
  } finally {
    await testing.close();
  }
}

/** Writes the entry standard.json declares through runtime's install.entry, the call an install makes. */
async function writtenEntry(places: Record<string, string>, opencodeConfig: string): Promise<void> {
  const runtime = describedLibrary(join(LIBRARY_BUNDLES, "runtime"));
  try {
    const answer = (await runtime.described.get("install")!.entry!({
      argument: { state: places.SPISOR_STATE, cache: places.SPISOR_CACHE, loader: LOADER, home: opencodeConfig, application: STANDARD.application, language: LANGUAGE },
    })) as { written: number };
    if (answer.written !== 1) throw new Error(`install.entry wrote no entry: ${JSON.stringify(answer)}`);
  } finally {
    await runtime.close();
  }
}

/**
 * Lays out a runtime home under the system's temporary folder through runtime-testing: the registered loader, the
 * staged typescript-host installed and hinted with runtime and forebay-library, and opencode-proxy installed and
 * enabled; then writes the loader's entry into the loader's application home as an install would.
 */
export async function homeWithEntry(): Promise<Home> {
  const base = realpathSync(mkdtempSync(join(tmpdir(), "ocl-in-process-")));
  const remove = (): void => rmSync(base, { recursive: true, force: true, maxRetries: 10, retryDelay: 500 });
  try {
    const home = join(base, "home");
    const stage = join(base, "stage");
    mkdirSync(home);
    mkdirSync(stage);
    const laid = await laidOut(home, stage);
    const places = Object.fromEntries(laid.variables.map((variable) => [variable.name, variable.value]));
    await writtenEntry(places, laid.home);
    const entry = join(laid.home, "plugins", `spisor-${LOADER}.js`);
    return { base, places, opencodeConfig: laid.home, entry, remove };
  } catch (error) {
    remove();
    throw error;
  }
}

/** The koffi folder of the typescript-host bundle the home installed, the one the in-process entry's bundle loads. */
export function installedKoffi(home: Home): string {
  const hint = JSON.parse(readFileSync(join(home.places.SPISOR_CACHE!, "hosts", "typescript-host.json"), "utf8")) as { host: string };
  return join(home.places.SPISOR_CACHE!, "bundles", "typescript-host", hint.host, "node_modules", "koffi");
}
