import { execFileSync } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync } from "node:fs";
import { join } from "node:path";
import { FOREBAY_LIBRARY, LIBRARY, LIBRARY_BINARIES, CONNECTOR_STUB, REPOSITORY, RUNTIME_TESTING, SIBLINGS, sharedLibraryName } from "./library-build.ts";

/** The library's targets the tests run: the host, the stager, the spisor-host, runtime and typescript-host bundles, and runtime-testing. */
const LIBRARY_TARGETS = ["spisor_host", "stage_bundle", "spisor_host_bundles", "typescript_host_bundle", "runtime_testing"];

function cmake(cmakeArguments: readonly string[]): void {
  execFileSync("cmake", cmakeArguments, { stdio: "inherit" });
}

function requireCheckout(source: string): void {
  if (!existsSync(join(source, "CMakeLists.txt"))) throw new Error(`${source} is missing: check out what repo.json pins there`);
}

/**
 * Builds `targets` of the checkout at `source` in Release under its `build` folder.
 *
 * @implNote typescript-host is bundled from the loader's own weivel/typescript checkout, the commit the library pins.
 */
function built(source: string, targets: readonly string[], configure: readonly string[] = []): void {
  requireCheckout(source);
  const build = join(source, "build");
  cmake(["-S", source, "-B", build, "-DCMAKE_BUILD_TYPE=Release", ...configure]);
  cmake(["--build", build, "--config", "Release", "--target", ...targets]);
}

/** Copies runtime-testing beside its declaration, the folder a test loads it from. */
function placedRuntimeTesting(): void {
  const binary = join(LIBRARY_BINARIES, sharedLibraryName("runtime_testing"));
  if (!existsSync(binary)) throw new Error(`the library's build left no ${binary}`);
  mkdirSync(RUNTIME_TESTING, { recursive: true });
  copyFileSync(binary, join(RUNTIME_TESTING, sharedLibraryName("runtime_testing")));
  copyFileSync(join(LIBRARY, "runtime", "testing", "library.json"), join(RUNTIME_TESTING, "library.json"));
}

/** Fails unless the install carries one commit of every repository: one library, one forebay-library, one weivel. */
function requireOneCommitOfEach(): void {
  requireCheckout(LIBRARY);
  cmake([`-DREPO=${REPOSITORY}`, "-P", join(LIBRARY, "cmake", "check_install_pins.cmake")]);
}

requireOneCommitOfEach();
built(LIBRARY, LIBRARY_TARGETS, [`-DSPISOR_WEIVEL_TYPESCRIPT_DIR=${join(SIBLINGS, "typescript")}`]);
built(FOREBAY_LIBRARY, ["forebay_library"]);
built(CONNECTOR_STUB, ["connector_stub"]);
placedRuntimeTesting();
