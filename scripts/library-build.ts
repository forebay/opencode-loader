import { join, resolve } from "node:path";

const IS_WINDOWS = process.platform === "win32";
const EXECUTABLE_ENDING = IS_WINDOWS ? ".exe" : "";

export const REPOSITORY = resolve(import.meta.dirname, "..");
export const SIBLINGS = join(REPOSITORY, "siblings");
export const LIBRARY = join(SIBLINGS, "library");
export const FOREBAY_LIBRARY = join(SIBLINGS, "forebay-library");
export const CONNECTOR_STUB = join(SIBLINGS, "provider-stub");

/** This repository's own build, which holds the program and the library it is built with. */
export const BUILD = join(REPOSITORY, "build");

/** @implNote The library sets its runtime output folder without a configuration's, so MSVC adds `Release` below it. */
export const LIBRARY_BINARIES = IS_WINDOWS ? join(BUILD, "bin", "Release") : join(BUILD, "bin");
export const FOREBAY_LIBRARY_BINARIES = join(FOREBAY_LIBRARY, "build", "bin");
export const SPISOR_HOST = join(LIBRARY_BINARIES, `spisor-host${EXECUTABLE_ENDING}`);
export const STAGE_BUNDLE = join(LIBRARY_BINARIES, `stage-bundle${EXECUTABLE_ENDING}`);

/** The bundles the library's build stages: `spisor-host`, `runtime` and `typescript-host`. */
export const LIBRARY_BUNDLES = join(LIBRARY_BINARIES, "bundles");

/** runtime-testing, the library's test-only home writer, with its declaration beside it. */
export const RUNTIME_TESTING = join(REPOSITORY, "native", "runtime_testing");

/** The test's program that writes the entry as an install of the loader does. */
export const ENTRY_FILE = IS_WINDOWS ? join(BUILD, "test", "Release", "entry-file.exe") : join(BUILD, "test", "entry-file");

/** The loader's own bundle, which the build stages from standard.json. */
export const LOADER_BUNDLE = join(REPOSITORY, "dist", "host");

/** The loader as the program it is. */
export const LOADER_PROGRAM_BUNDLE = join(BUILD, "bundles", "opencode-loader");

/** A stand-in for the library that draws the pages, without which a catalog offers no loader that has some. */
export const DRAWING_BUNDLE = join(BUILD, "bundles", "terminal-pages");

export function sharedLibraryName(target: string): string {
  if (IS_WINDOWS) return `${target}.dll`;
  return process.platform === "darwin" ? `lib${target}.dylib` : `lib${target}.so`;
}
