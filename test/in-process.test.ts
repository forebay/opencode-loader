import { spawn } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, readFileSync, realpathSync, rmSync, writeFileSync } from "node:fs";
import { homedir } from "node:os";
import { basename, join } from "node:path";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { REPOSITORY } from "../scripts/library-build.ts";
import { changedFiles, filesUnder, leakedFiles, realOpencodeFiles } from "../siblings/opencode-proxy/test/fixtures/real-home.js";
import { homeWithEntry, installedLanguageHost, realPlaces, setLoaderSetting, type Home } from "./home.js";
import { userPathEntriesUnder } from "./user-path.js";

const RUN_TIMEOUT_MILLISECONDS = 120000;
const START_BOUND_MILLISECONDS = 60000;
const SETUP_TIMEOUT_MILLISECONDS = 300000;
const DRIVER = "opencode-driver.mts";
const BUN_SYSTEMS: Readonly<Record<string, string>> = { win32: "windows", darwin: "darwin", linux: "linux" };
const BUN_ARCHITECTURES: Readonly<Record<string, string>> = { x64: "x64", arm64: "aarch64" };

/** What the driver printed, and its stderr. */
interface DriverReport {
  id: string;
  /** The provider ids each project folder's setup added, in the order the folders were set up. */
  providers: string[][];
  /** What each refused setup threw. */
  refused: string[];
  hosts?: { starts: number; stops: number; mostAtOnce: number };
  stderr: string;
}

const REAL_HOME = realpathSync(homedir());
let realBefore: Map<string, string>;
let realSpisorBefore: Map<string, string>;
let realSpisorPlaces: string[];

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

interface Ran {
  status: number | null;
  stdout: string;
  stderr: string;
}

/**
 * Runs `program` with `programArguments` under `environment` in `directory`, killed after RUN_TIMEOUT_MILLISECONDS.
 *
 * @implNote Asynchronous, since a run waits out the entry's start bound and a synchronous one blocks the test worker
 * long enough for vitest's own calls to it to time out.
 */
function ran(program: string, programArguments: string[], directory: string, environment: Record<string, string>): Promise<Ran> {
  return new Promise((resolve, reject) => {
    const child = spawn(program, programArguments, { cwd: directory, env: environment, stdio: ["ignore", "pipe", "pipe"] });
    const stdout: Buffer[] = [];
    const stderr: Buffer[] = [];
    child.stdout.on("data", (chunk: Buffer) => stdout.push(chunk));
    child.stderr.on("data", (chunk: Buffer) => stderr.push(chunk));
    const timer = setTimeout(() => child.kill(), RUN_TIMEOUT_MILLISECONDS);
    child.on("error", reject);
    child.on("close", (status) => {
      clearTimeout(timer);
      resolve({ status, stdout: Buffer.concat(stdout).toString("utf8"), stderr: Buffer.concat(stderr).toString("utf8") });
    });
  });
}

/** Loads the written entry under `program` from a project folder in the home, and reads the line the driver printed. */
async function loaded(program: string, programArguments: string[], driverArguments: string[] = []): Promise<DriverReport> {
  const project = join(home.base, "project");
  const environment = isolatedEnvironment();
  for (const folder of [project, environment.TEMP!, environment.APPDATA!, environment.LOCALAPPDATA!]) mkdirSync(folder, { recursive: true });
  const run = await ran(program, [...programArguments, join(home.base, DRIVER), home.entry, ...driverArguments], project, environment);
  const output = `${run.stdout}\n${run.stderr}`;
  if (run.status !== 0) throw new Error(`${program} answered ${run.status}: ${output}`);
  const line = run.stdout.split(/\r?\n/).find((candidate) => candidate.startsWith("{\"id\""));
  if (line === undefined) throw new Error(`the driver printed no report: ${output}`);
  return { ...(JSON.parse(line) as Omit<DriverReport, "stderr">), stderr: run.stderr };
}

/** Points the installed typescript-host bundle's in-process entry at a module of `source`, until the answer is called. */
function replacedInProcessEntry(source: (original: string) => string): () => void {
  const bundle = installedLanguageHost(home);
  const path = join(bundle, "host.json");
  const text = readFileSync(path, "utf8");
  const manifest = JSON.parse(text) as { inProcessEntry: string };
  writeFileSync(join(bundle, "replaced.mjs"), source(manifest.inProcessEntry));
  writeFileSync(path, JSON.stringify({ ...manifest, inProcessEntry: "replaced.mjs" }));
  return () => writeFileSync(path, text);
}

/** The bundle's own start, which counts the hosts that started, stopped and lived at once. */
function countingStart(original: string): string {
  return `import { startHost as start } from ${JSON.stringify(`./${original}`)};
const hosts = (globalThis.countedHosts ??= { starts: 0, stops: 0, mostAtOnce: 0 });
export async function startHost(options) {
  hosts.starts += 1;
  hosts.mostAtOnce = Math.max(hosts.mostAtOnce, hosts.starts - hosts.stops);
  const host = await start(options);
  return {
    service: (plugin, id) => host.service(plugin, id),
    stop: async () => {
      const code = await host.stop();
      hosts.stops += 1;
      return code;
    },
  };
}
`;
}

/** Expects a start that reached no front door: `refusal` thrown to OpenCode, which lists it, and written to stderr. */
function expectRefused(report: DriverReport, refusal: string): void {
  expect(report.providers).toEqual([[]]);
  expect(report.refused).toEqual([expect.stringMatching(/^spisor did not start opencode-loader: /)]);
  expect(report.refused[0]).toContain(refusal);
  expect(report.stderr).toContain(refusal);
}

beforeAll(async () => {
  realBefore = await realOpencodeFiles(REAL_HOME);
  realSpisorPlaces = await realPlaces(process.env);
  realSpisorBefore = await filesUnder(realSpisorPlaces);
  home = await homeWithEntry();
  copyFileSync(join(REPOSITORY, "test", DRIVER), join(home.base, DRIVER));
}, SETUP_TIMEOUT_MILLISECONDS);

afterAll(async () => {
  try {
    expect(await leakedFiles(REAL_HOME, realBefore, basename(home.base))).toEqual([]);
    expect(changedFiles(realSpisorBefore, await filesUnder(realSpisorPlaces))).toEqual([]);
    expect(userPathEntriesUnder(home.base)).toEqual([]);
  } finally {
    home?.remove();
  }
}, SETUP_TIMEOUT_MILLISECONDS);

const RUNTIMES: Array<[string, () => string, string[]]> = [
  ["Node", () => process.execPath, []],
  ["Bun with auto-install off", bunBinary, ["--no-install"]],
];

describe.sequential("the entry the loader writes into OpenCode's plugins folder", () => {
  it.each(RUNTIMES)("starts the in-process host under %s and sets opencode-proxy up, which adds its provider", async (_runtime, program, programArguments) => {
    const report = await loaded(program(), programArguments);
    expect(report).toMatchObject({ id: "opencode-loader", providers: [["forebay"]], refused: [] });
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each(RUNTIMES)("under %s keeps one host for every project folder and reload, stops it with the last, and starts the next only then", async (_runtime, program, programArguments) => {
    const restore = replacedInProcessEntry(countingStart);
    try {
      const report = await loaded(program(), programArguments, ["folders"]);
      expect(report.refused).toEqual([]);
      expect(report.providers).toEqual([["forebay"], ["forebay"], ["forebay"], ["forebay"], ["forebay"]]);
      expect(report.hosts).toEqual({ starts: 3, stops: 3, mostAtOnce: 1 });
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("refuses with C's reason, naming the setting, when the front door the standard requires is disabled", async () => {
    await setLoaderSetting(home, "plugins.opencode-proxy.enabled", false);
    try {
      expectRefused(await loaded(process.execPath, []), "plugins.opencode-proxy.enabled");
    } finally {
      await setLoaderSetting(home, "plugins.opencode-proxy.enabled", true);
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("refuses once the bundle's koffi is gone, which Bun never fetches", async () => {
    rmSync(join(installedLanguageHost(home), "node_modules", "koffi"), { recursive: true });
    expectRefused(await loaded(bunBinary(), ["--no-install"]), "koffi");
  }, RUN_TIMEOUT_MILLISECONDS);

  it("stops waiting for a start that never answers after the bound, and refuses", async () => {
    replacedInProcessEntry(() => "export function startHost() {\n  return new Promise(() => {});\n}\n");
    const startedAt = Date.now();
    const report = await loaded(process.execPath, []);
    expect(Date.now() - startedAt).toBeGreaterThanOrEqual(START_BOUND_MILLISECONDS);
    expectRefused(report, "the host did not start within 60 seconds");
  }, RUN_TIMEOUT_MILLISECONDS);
});
