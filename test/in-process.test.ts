import { spawnSync } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, realpathSync, rmSync } from "node:fs";
import { homedir } from "node:os";
import { join } from "node:path";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { REPOSITORY } from "../scripts/library-build.ts";
import { homeWithEntry, installedKoffi, type Home } from "./home.js";
import { changedFiles, realOpencodeFiles } from "./real-home.js";

const RUN_TIMEOUT_MILLISECONDS = 120000;
const SETUP_TIMEOUT_MILLISECONDS = 300000;
const DRIVER = "opencode-driver.mts";
const BUN_SYSTEMS: Readonly<Record<string, string>> = { win32: "windows", darwin: "darwin", linux: "linux" };
const BUN_ARCHITECTURES: Readonly<Record<string, string>> = { x64: "x64", arm64: "aarch64" };

/** What the driver printed: the hooks the entry answered and the providers their config added, and its stderr. */
interface DriverReport {
  hooks: string[];
  providers: string[];
  stderr: string;
}

const REAL_HOME = realpathSync(homedir());
let realBefore: Map<string, string>;

/**
 * The pinned Bun's binary: its platform package's, or the wrapper's where its postinstall moved it there.
 *
 * @implNote Some npm versions run the wrapper's postinstall, which moves the binary out of the platform package to the
 * wrapper's `bin/bun.exe` on every system, and others refuse it, which leaves a placeholder there, so the platform
 * package is looked in first.
 */
function bunBinary(): string {
  const platformPackage = `bun-${BUN_SYSTEMS[process.platform]}-${BUN_ARCHITECTURES[process.arch]}`;
  const platformBinary = join(REPOSITORY, "node_modules", "@oven", platformPackage, "bin", process.platform === "win32" ? "bun.exe" : "bun");
  const candidates = [platformBinary, join(REPOSITORY, "node_modules", "bun", "bin", "bun.exe")];
  const found = candidates.find((candidate) => existsSync(candidate));
  if (found === undefined) throw new Error(`npm ci installed no Bun binary at ${candidates.join(" or ")}`);
  return found;
}
let home: Home;

/** The variables that keep the run, OpenCode's own reads, Bun and npm inside the home, and out of the real home. */
function isolatedEnvironment(): Record<string, string> {
  const user = home.places.HOME!;
  const temporary = join(home.base, "temp");
  const systemRoot = process.env.SystemRoot;
  return {
    PATH: "",
    ...(systemRoot === undefined ? {} : { SystemRoot: systemRoot }),
    ...home.places,
    OPENCODE_DISABLE_PROJECT_CONFIG: "1",
    OPENCODE_TEST_HOME: user,
    OPENCODE_CONFIG_DIR: home.opencodeConfig,
    XDG_CONFIG_HOME: join(home.base, "xdg", "config"),
    XDG_DATA_HOME: join(home.base, "xdg", "data"),
    XDG_CACHE_HOME: join(home.base, "xdg", "cache"),
    XDG_STATE_HOME: join(home.base, "xdg", "state"),
    APPDATA: join(user, "AppData", "Roaming"),
    LOCALAPPDATA: join(user, "AppData", "Local"),
    TEMP: temporary,
    TMP: temporary,
    TMPDIR: temporary,
    BUN_INSTALL: join(home.base, "bun"),
    BUN_INSTALL_CACHE_DIR: join(home.base, "bun", "cache"),
    npm_config_cache: join(home.base, "npm-cache"),
  };
}

/** Loads the written entry under `program` from a project folder in the home, and reads the line the driver printed. */
function loaded(program: string, programArguments: string[]): DriverReport {
  const project = join(home.base, "project");
  const environment = isolatedEnvironment();
  for (const folder of [project, environment.TEMP!, environment.APPDATA!, environment.LOCALAPPDATA!]) mkdirSync(folder, { recursive: true });
  const run = spawnSync(program, [...programArguments, join(home.base, DRIVER), home.entry], { cwd: project, env: environment, encoding: "utf8", timeout: RUN_TIMEOUT_MILLISECONDS });
  const output = `${run.stdout}\n${run.stderr}${run.error === undefined ? "" : `\n${run.error.message}`}`;
  if (run.status !== 0) throw new Error(`${program} answered ${run.status}: ${output}`);
  const line = run.stdout.split(/\r?\n/).find((candidate) => candidate.startsWith("{\"hooks\""));
  if (line === undefined) throw new Error(`the driver printed no report: ${output}`);
  return { ...(JSON.parse(line) as Omit<DriverReport, "stderr">), stderr: run.stderr };
}

beforeAll(async () => {
  realBefore = await realOpencodeFiles(REAL_HOME);
  home = await homeWithEntry();
  copyFileSync(join(REPOSITORY, "test", DRIVER), join(home.base, DRIVER));
}, SETUP_TIMEOUT_MILLISECONDS);

afterAll(async () => {
  try {
    expect(changedFiles(realBefore, await realOpencodeFiles(REAL_HOME))).toEqual([]);
  } finally {
    home?.remove();
  }
}, SETUP_TIMEOUT_MILLISECONDS);

describe.sequential("the entry the loader writes into OpenCode's plugins folder", () => {
  it("starts the in-process host under Node and answers opencode-proxy's hooks, whose config adds its provider", () => {
    const report = loaded(process.execPath, []);
    expect(report.hooks).toContain("config");
    expect(report.providers).toEqual(["forebay"]);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("does the same under Bun with auto-install off, loading koffi from the installed bundle", () => {
    const report = loaded(bunBinary(), ["--no-install"]);
    expect(report.hooks).toContain("config");
    expect(report.providers).toEqual(["forebay"]);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("answers OpenCode no hooks and names the refusal on stderr once the bundle's koffi is gone, which Bun never fetches", () => {
    rmSync(installedKoffi(home), { recursive: true });
    const report = loaded(bunBinary(), ["--no-install"]);
    expect(report.hooks).toEqual([]);
    expect(report.stderr).toContain("spisor did not start opencode-loader");
    expect(report.stderr).toContain("koffi");
  }, RUN_TIMEOUT_MILLISECONDS);
});
