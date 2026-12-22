import { spawn } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, readFileSync, realpathSync, renameSync } from "node:fs";
import { homedir } from "node:os";
import { basename, join } from "node:path";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { REPOSITORY } from "../scripts/library-build.ts";
import { changedFiles, filesUnder, leakedFiles, realOpencodeFiles } from "../siblings/opencode-proxy/test/fixtures/real-home.js";
import { homeWithEntry, installedLanguageHost, realPlaces, replacedInProcessEntry, setLoaderSetting, type Home } from "./home.js";
import { userPathEntriesUnder } from "./user-path.js";

const RUN_TIMEOUT_MILLISECONDS = 240000;
/** What a prompt nobody holds back takes at most, far below any bound of the entry. */
const AT_ONCE_MILLISECONDS = 5000;
const START_BOUND_MILLISECONDS = 60000;
const SETUP_TIMEOUT_MILLISECONDS = 300000;
const DRIVER = "opencode-driver.mts";
const BUN_SYSTEMS: Readonly<Record<string, string>> = { win32: "windows", darwin: "darwin", linux: "linux" };
const BUN_ARCHITECTURES: Readonly<Record<string, string>> = { x64: "x64", arm64: "aarch64" };

/** What a prompt came to: how long it was held back, and what OpenCode then does with it. */
interface Asked {
  milliseconds: number;
  outcome: string;
}

/** What one project folder came to: its setup, and a prompt to the user's own provider, to ours and to no model. */
interface FolderReport {
  setup: number;
  own: Asked;
  ours: Asked;
  typo: Asked;
  providers: string[];
}

/** What the driver printed, and its stderr. */
type DriverReport<Report> = Report & { id: string; hosts?: { starts: number; stops: number; mostAtOnce: number }; stderr: string };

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
async function loaded<Report = FolderReport>(program: string, programArguments: string[], driverArguments: string[] = []): Promise<DriverReport<Report>> {
  const project = join(home.base, "project");
  const environment = isolatedEnvironment();
  for (const folder of [project, environment.TEMP!, environment.APPDATA!, environment.LOCALAPPDATA!]) mkdirSync(folder, { recursive: true });
  const run = await ran(program, [...programArguments, join(home.base, DRIVER), home.entry, ...driverArguments], project, environment);
  const output = `${run.stdout}\n${run.stderr}`;
  if (run.status !== 0) throw new Error(`${program} answered ${run.status}: ${output}`);
  const line = run.stdout.split(/\r?\n/).find((candidate) => candidate.startsWith("{\"id\""));
  if (line === undefined) throw new Error(`the driver printed no report: ${output}`);
  return { ...(JSON.parse(line) as Omit<DriverReport<Report>, "stderr">), stderr: run.stderr } as DriverReport<Report>;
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
    ended: host.ended,
    service: (plugin, id) => host.service(plugin, id),
    stop: async () => {
      hosts.stopRequests = (hosts.stopRequests ?? 0) + 1;
      const code = await host.stop();
      hosts.stops += 1;
      return code;
    },
  };
}
`;
}

/**
 * A start that is refused in turn: the first never answers, and the second answers a host whose front door never sets
 * up. Both count as the bundle's own does.
 */
const HANGING_START = `export async function startHost() {
  const hosts = (globalThis.countedHosts ??= { starts: 0, stops: 0, mostAtOnce: 0 });
  hosts.starts += 1;
  if (hosts.starts === 1) return new Promise(() => {});
  return { ended: new Promise(() => {}), stop: async () => void (hosts.stops += 1), service: () => () => new Promise(() => {}) };
}
`;

/** A host whose front door says at its unload that a request still runs, until the driver ends that request. */
const HOST_WITH_A_RUNNING_REQUEST = `export async function startHost() {
  const hosts = (globalThis.countedHosts ??= { starts: 0, stops: 0, mostAtOnce: 0 });
  hosts.starts += 1;
  const finished = new Promise((resolve) => (globalThis.requestFinished = resolve));
  const frontDoor = async (context) => {
    await new Promise((resolve) => setTimeout(resolve, 200));
    const adding = await context.provider.transform((editor) => editor.add({ info: { id: "forebay" }, models: [] }));
    return async () => {
      await adding.dispose();
      return { finished };
    };
  };
  return { ended: new Promise(() => {}), stop: async () => void (hosts.stops += 1), service: () => frontDoor };
}
`;

/** Expects a folder whose own provider was never held up, while a prompt to ours was answered with `refusal`. */
function expectRefused(folder: FolderReport, refusal: string): void {
  expect(folder.setup).toBeLessThan(AT_ONCE_MILLISECONDS);
  expect(folder.own).toEqual({ milliseconds: expect.any(Number), outcome: "sent" });
  expect(folder.own.milliseconds).toBeLessThan(AT_ONCE_MILLISECONDS);
  expect(folder.ours.outcome).toMatch(/^spisor did not start opencode-loader: /);
  expect(folder.ours.outcome).toContain(refusal);
  expect(folder.typo.outcome).toBe("not listed");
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
  it.each(RUNTIMES)("starts the in-process host under %s beside OpenCode and sets opencode-proxy up, which adds its provider", async (_runtime, program, programArguments) => {
    const report = await loaded(program(), programArguments);
    expect(report).toMatchObject({ id: "opencode-loader", providers: ["own", "forebay"], own: { outcome: "sent" }, typo: { outcome: "not listed" } });
    expect(report.ours.outcome).toMatch(/none of its providers offers claude-test[^]*spisor-host action opencode-loader/);
    expect(report.setup).toBeLessThan(AT_ONCE_MILLISECONDS);
    expect(report.own.milliseconds).toBeLessThan(AT_ONCE_MILLISECONDS);
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each(RUNTIMES)("under %s keeps one host for every project folder and reload, stops it with the last, and starts the next only then", async (_runtime, program, programArguments) => {
    const restore = replacedInProcessEntry(home, countingStart);
    try {
      const report = await loaded<{ providers: string[][] }>(program(), programArguments, ["folders"]);
      expect(report.providers).toEqual(Array.from({ length: 5 }, () => ["own", "forebay"]));
      expect(report.hosts).toMatchObject({ starts: 3, stops: 3, mostAtOnce: 1 });
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("holds back a prompt with no model of its own when the configured model is this loader's", async () => {
    const report = await loaded<{ providers: string[] }>(process.execPath, [], ["configured"]);
    expect(report.providers).toEqual(["own", "forebay"]);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("keeps the host while a request runs that began before an unload, for the folder loaded again too", async () => {
    const restore = replacedInProcessEntry(home, () => HOST_WITH_A_RUNNING_REQUEST);
    try {
      const report = await loaded<{ milliseconds: number; stopsWhileRunning: number; providersAtOnce: string[] }>(process.execPath, [], ["running"]);
      expect(report.milliseconds).toBeLessThan(AT_ONCE_MILLISECONDS);
      expect(report.stopsWhileRunning).toBe(0);
      expect(report.providersAtOnce).toEqual(["own", "forebay"]);
      expect(report.hosts).toMatchObject({ starts: 1 });
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("answers with C's reason, naming the setting, when the front door the standard requires is disabled", async () => {
    await setLoaderSetting(home, "plugins.opencode-proxy.enabled", false);
    try {
      const report = await loaded(process.execPath, []);
      expectRefused(report, "plugins.opencode-proxy.enabled");
      expect(report.stderr).toContain("plugins.opencode-proxy.enabled");
    } finally {
      await setLoaderSetting(home, "plugins.opencode-proxy.enabled", true);
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("answers with the reason once the bundle's koffi is gone, which Bun never fetches", async () => {
    const koffi = join(installedLanguageHost(home), "node_modules", "koffi");
    renameSync(koffi, `${koffi}.away`);
    try {
      expectRefused(await loaded(bunBinary(), ["--no-install"]), "koffi");
    } finally {
      renameSync(`${koffi}.away`, koffi);
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("holds no other prompt up for a start or a front door that never answers, tells it after the bound, and tries a new folder afresh", async () => {
    const restore = replacedInProcessEntry(home, () => HANGING_START);
    try {
      const report = await loaded<{ first: FolderReport; second: FolderReport }>(process.execPath, [], ["hung"]);
      expectRefused(report.first, "the host did not start within 60 seconds");
      expect(report.first.ours.milliseconds).toBeGreaterThan(START_BOUND_MILLISECONDS - AT_ONCE_MILLISECONDS);
      expectRefused(report.second, "opencode-proxy did not set up within 60 seconds");
      expect(report.hosts).toMatchObject({ starts: 2 });
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);
});
