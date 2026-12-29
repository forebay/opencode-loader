import { spawn } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, readFileSync, realpathSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { homedir } from "node:os";
import { basename, join } from "node:path";
import { afterAll, afterEach, beforeAll, beforeEach, describe, expect, it } from "vitest";
import { REPOSITORY } from "../scripts/library-build.ts";
import { changedFiles, leakedFiles, realOpencodeFiles } from "../siblings/opencode-proxy/test/fixtures/real-home.js";
import { contentsUnder, homeWithEntry, installedLanguageHost, realPlaces, replacedInProcessEntry, replacedKeeper, setLoaderSetting, changedBound, storeModelMap, type Home } from "./home.js";
import { bundledProvider, MODEL, PROVIDER, providerManifest, SERVED } from "./provider.js";
import { userPathEntriesUnder } from "./user-path.js";

const RUN_TIMEOUT_MILLISECONDS = 240000;
/** What a prompt nobody holds back takes at most, far below any bound of the entry. */
const AT_ONCE_MILLISECONDS = 5000;
/** What a start may take where a test waits that out. Everywhere else it has the whole bound of the entry. */
const START_BOUND_MILLISECONDS = 8000;
/** For a bound of the entry that a test must not reach. */
const UNREACHED_MILLISECONDS = 600000;
const SETTLE_MILLISECONDS = 3000;
const SETUP_TIMEOUT_MILLISECONDS = 300000;
const DRIVER = "opencode-driver.mts";
const BUN_SYSTEMS: Readonly<Record<string, string>> = { win32: "windows", darwin: "darwin", linux: "linux" };
const BUN_ARCHITECTURES: Readonly<Record<string, string>> = { x64: "x64", arm64: "aarch64" };

/** What a prompt came to: how long it took, which provider OpenCode asked, and what that said. */
interface Asked {
  milliseconds: number;
  provider: string;
  outcome: string;
  /** What the request for the session's title came to. */
  title?: string;
}

/** What one project folder came to: its setup, what it listed at once, and prompts to several providers. */
interface FolderReport {
  setup: number;
  listedAtOnce: string[];
  own: Asked;
  typo: Asked;
  foreign: Asked;
  ours: Asked;
}

/** What the driver printed, and its stderr. */
type DriverReport<Report> = Report & { id: string; hosts?: { starts: number; stops: number; mostAtOnce: number; cut?: number }; stderr: string };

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
  const run = await ran(program, [...programArguments, join(home.base, DRIVER), home.entry, storage(), ...driverArguments], project, environment);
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

/** The bundle's own start, but for the first, which never answers, and the second, whose front door never sets up. */
function hangingStart(original: string): string {
  return `import { startHost as start } from ${JSON.stringify(`./${original}`)};
const hosts = (globalThis.countedHosts ??= { starts: 0, stops: 0, mostAtOnce: 0 });
export async function startHost(options) {
  hosts.starts += 1;
  if (hosts.starts === 1) return new Promise(() => {});
  if (hosts.starts === 2) return { ended: new Promise(() => {}), stop: async () => void (hosts.stops += 1), service: () => () => new Promise(() => {}) };
  return start(options);
}
`;
}

/** A host whose front door says at its unload that a request still runs, until the driver ends that request. */
const HOST_WITH_A_RUNNING_REQUEST = `export async function startHost() {
  const hosts = (globalThis.countedHosts ??= { starts: 0, stops: 0, mostAtOnce: 0 });
  hosts.starts += 1;
  const finished = new Promise((resolve) => (globalThis.requestFinished = resolve));
  const frontDoor = async (context) => {
    await new Promise((resolve) => setTimeout(resolve, 200));
    const adding = await context.provider.transform((editor) => editor.add({ info: { id: "forebay", name: "forebay", settings: { baseURL: "https://host.invalid/v1" } }, models: [{ id: ${JSON.stringify(MODEL)} }] }));
    await context.session.hook("http.request", (event) => void (event.response = Response.json({ content: [{ text: "served by the host" }] })), { providerID: "forebay" });
    return async () => {
      await adding.dispose();
      return { finished };
    };
  };
  return { ended: new Promise(() => {}), stop: async () => void (hosts.stops += 1), service: () => frontDoor };
}
`;

/** A host that comes when the driver releases it, whose front door tells the driver each time its models are looked at. */
const HOST_THAT_WAITS = `export async function startHost() {
  await globalThis.released;
  const frontDoor = async (context) => {
    await context.session.hook("http.request", (event) => void (event.response = Response.json({ content: [{ text: "served by the host" }] })), { providerID: "forebay" });
    const adding = await context.provider.transform((editor) => {
      globalThis.looked?.();
      editor.add({ info: { id: "forebay", name: "forebay", settings: { baseURL: "https://host.invalid/v1" } }, models: [{ id: ${JSON.stringify(MODEL)} }] });
    });
    return async () => void (await adding.dispose());
  };
  return { ended: new Promise(() => {}), stop: async () => undefined, service: () => frontDoor };
}
`;

/** A host whose front door asks OpenCode for the session of each request and answers with it. */
const HOST_THAT_ASKS_WHOSE = `export async function startHost() {
  const frontDoor = async (context) => {
    const answered = async (event) => {
      const { id } = await context.session.get({ sessionID: event.sessionID });
      event.response = Response.json({ content: [{ text: "asked by " + id }] });
    };
    await context.session.hook("http.request", answered, { providerID: "forebay" });
    const adding = await context.provider.transform((editor) => editor.add({ info: { id: "forebay", name: "forebay", settings: { baseURL: "https://host.invalid/v1" } }, models: [{ id: ${JSON.stringify(MODEL)} }] }));
    return async () => void (await adding.dispose());
  };
  return { ended: new Promise(() => {}), stop: async () => undefined, service: () => frontDoor };
}
`;

/** A host whose answers end at once, or while the driver holds them as it says, and which counts those a stop cut. */
const HOST_WHOSE_ANSWERS_ARE_HELD = `export async function startHost() {
  const hosts = (globalThis.countedHosts ??= { starts: 0, stops: 0, mostAtOnce: 0, cut: 0 });
  hosts.starts += 1;
  hosts.mostAtOnce = Math.max(hosts.mostAtOnce, hosts.starts - hosts.stops);
  const said = JSON.stringify({ content: [{ text: "host " + hosts.starts }] });
  const running = new Set();
  const answered = (event) => {
    const done = new Promise((resolve) => globalThis.heldAnswers ? globalThis.heldAnswers.push(resolve) : resolve());
    running.add(done);
    void done.then(() => running.delete(done));
    event.response = new Response(new ReadableStream({ start: (reply) => void done.then(() => (reply.enqueue(new TextEncoder().encode(said)), reply.close())) }));
  };
  const frontDoor = async (context) => {
    const adding = await context.provider.transform((editor) => editor.add({ info: { id: "forebay", name: "forebay", settings: { baseURL: "https://host.invalid/v1" } }, models: [{ id: ${JSON.stringify(MODEL)} }] }));
    const hook = await context.session.hook("http.request", answered, { providerID: "forebay" });
    return async () => {
      await adding.dispose();
      await hook.dispose();
      return {};
    };
  };
  const settled = () => (running.size === 0 ? undefined : Promise.all(running).then(() => undefined));
  const stop = async () => {
    hosts.stops += 1;
    hosts.cut += running.size;
  };
  return { ended: new Promise(() => {}), stop, service: () => Object.assign(frontDoor, { settled }) };
}
`;

/**
 * A host that says what its `number` tells of it: one with `offers` lists the model, and `setUp`, `isBare` and `start`
 * are run by the front door's setup, by its `isBare` and before the start answers. It ends by itself with `ended`.
 */
const HOST_BY_NUMBER = (behaviour: string): string => `const hosts = (globalThis.countedHosts ??= { starts: 0, stops: 0, mostAtOnce: 0, judged: 0 });
const behaviour = ${behaviour};
export async function startHost() {
  const number = (hosts.starts += 1);
  hosts.mostAtOnce = Math.max(hosts.mostAtOnce, hosts.starts - hosts.stops);
  let stopped;
  const isStopped = new Promise((resolve) => (stopped = resolve));
  const { offers = true, start, setUp, ended = new Promise(() => {}), isBare = async () => true } = behaviour(number, isStopped);
  await start?.();
  const frontDoor = async (context) => {
    await setUp?.(context);
    const models = offers ? [{ id: ${JSON.stringify(MODEL)} }] : [];
    const adding = await context.provider.transform((editor) => editor.add({ info: { id: "forebay", name: "forebay", settings: { baseURL: "https://host.invalid/v1" } }, models }));
    await context.session.hook("http.request", (event) => void (event.response = Response.json({ content: [{ text: "host " + number }] })), { providerID: "forebay" });
    return async () => void (await adding.dispose());
  };
  const stop = async () => {
    hosts.stops += 1;
    stopped();
  };
  return { ended, stop, service: () => Object.assign(frontDoor, { settled: () => undefined, isBare: () => ((hosts.judged += 1), isBare()) }) };
}
`;

/**
 * In the place of `spisor-host session`: says that it is ready after `readyAfter` or once the file `sign`.ready is there,
 * and that a provider came each time `sign` is there. It ends as its input closes, or by itself once `sign`.end is there.
 *
 * @implNote A file that Windows does not let go of yet is taken at the next look.
 */
const keeper = (sign: string, readyAfter = 0): string => `import { appendFileSync, existsSync, rmSync } from "node:fs";
const sign = ${JSON.stringify(sign)};
const took = (path) => {
  try {
    rmSync(path);
    return true;
  } catch {
    return false;
  }
};
const end = (how) => (appendFileSync(sign + ".log", how + "\\n"), process.exit(0));
appendFileSync(sign + ".log", "started " + process.argv.slice(2, 4).join(" ") + "\\n");
process.stdin.on("end", () => end("closed")).resume();
setTimeout(() => console.log("ready"), ${readyAfter});
setInterval(() => {
  if (took(sign)) console.log("changed");
  if (took(sign + ".ready")) console.log("ready");
  if (took(sign + ".end")) end("ended");
}, 20);
`;

const REFUSING_KEEPER = 'console.error("numbers-provider needs a newer host\\nfix: update it");\nprocess.exit(1);\n';

/** The provider id opencode-proxy has unless its settings say otherwise. */
const PROVIDER_ID = "forebay";

interface KeptList {
  providerID: string;
  name: string;
  models: { id: string }[];
}

/** Prompts to a provider of the user's and the models listed under its id, before the host was up and after. */
interface TheirsReport {
  atOnce: Asked;
  later: Asked;
  listedAtOnce: string[];
  listed: string[];
}

/** Under which key OpenCode keeps the models last offered for the entry. */
const KEPT_KEY = "models-last-offered";

function storage(): string {
  return join(home.base, "opencode-storage.json");
}

/** The models last offered, as OpenCode keeps them for the entry. */
function keptText(): string {
  return JSON.stringify((JSON.parse(readFileSync(storage(), "utf8")) as Record<string, unknown>)[KEPT_KEY]);
}

function keepText(text: string): void {
  writeFileSync(storage(), `{${JSON.stringify(KEPT_KEY)}:${text}}`);
}

function keptNow(): KeptList {
  return JSON.parse(keptText()) as KeptList;
}

function keptIds(): string[] {
  return keptNow().models.map(({ id }) => id);
}

/** Expects a folder whose other prompts were never held up, while a prompt to ours was answered with `refusal`. */
function expectRefused(folder: FolderReport, refusal: string): void {
  expectOthersAtOnce(folder);
  expect(folder.ours.outcome).toMatch(/^spisor did not start opencode-loader: /);
  expect(folder.ours.outcome).toContain(refusal);
}

function expectOthersAtOnce(folder: FolderReport): void {
  expect(folder.setup).toBeLessThan(AT_ONCE_MILLISECONDS);
  expect(folder.own).toMatchObject({ provider: "own", outcome: "sent" });
  expect(folder.typo.outcome).toBe("not listed");
  expect(folder.foreign.outcome).toBe("not listed");
  for (const { milliseconds } of [folder.own, folder.typo, folder.foreign]) expect(milliseconds).toBeLessThan(AT_ONCE_MILLISECONDS);
}

/** Well after the host is up, OpenCode lists its models and every program has seen them. */
const LONG_AFTER_MILLISECONDS = 4000;

const NO_HOST = 'export function startHost() {\n  throw new Error("no host today");\n}\n';

/** The bundle's own start, a second later. */
function startAfterASecond(original: string): string {
  return `import { startHost as start } from ${JSON.stringify(`./${original}`)};
export async function startHost(options) {
  await new Promise((resolve) => setTimeout(resolve, 1000));
  return start(options);
}
`;
}

/** A host whose front door sets up and has no model to offer. */
const HOST_WITHOUT_MODELS = `export async function startHost() {
  const frontDoor = async (context) => {
    await context.provider.transform((editor) => editor.add({ info: { id: "forebay", name: "forebay", settings: { baseURL: "https://host.invalid/v1" } }, models: [] }));
    return async () => undefined;
  };
  return { ended: new Promise(() => {}), stop: async () => undefined, service: () => frontDoor };
}
`;

/** How a prompt to a free model that nobody chose is answered in the end. */
const CHOOSE = "fix: choose a model with /models, set `model` in opencode.json, or name one with `opencode run --model`; sending the prompt again does not choose one";

/** What a case is, how the driver plays it, and what it comes to: who was asked and what that said, or the refusal. */
type NamedCase = [string, object, string];

/** First prompts to a model of the user's own provider that the desktop app names, which its user may have picked there. */
const THEIRS_FROM_THE_APP: NamedCase[] = ["app 2.5.1", "app 2.6.6", "app 2.5.1's command", "app 2.6.6's command"].flatMap((by): NamedCase[] => [
  [`the user's model from the ${by}, the configured one being ours`, { by, takes: "own", configured: "ours" }, "own, sent"],
  [`the user's model from the ${by}, ours being used last and in the terminal`, { by, takes: "own", lastUsed: "ours", picked: ["ours"] }, "own, sent"],
]);

function comeTo({ provider, outcome }: { provider: string; outcome: string }): string {
  if (/^OpenCode took \S+ by itself/.test(outcome)) return "refused";
  if (outcome === SERVED) return `${provider}, served`;
  if (outcome.includes("offers claude-gone")) return `${provider}, gone`;
  return `${provider}, ${outcome.includes("no host today") ? "no host today" : outcome}`;
}

/** Plays the cases one after another in one server and expects of each what it names, no other vendor's models being held. */
async function expectCases(cases: readonly NamedCase[]): Promise<void> {
  const { answers } = await loaded<{ answers: Asked[] }>(process.execPath, [], ["cases", JSON.stringify(cases.map(([, given]) => given))]);
  expect(cases.map(([what], nth) => [what, comeTo(answers[nth]!)])).toEqual(cases.map(([what, , outcome]) => [what, outcome]));
  for (const { provider, outcome, title } of answers) expect(comeTo({ provider, outcome: title! })).toBe(comeTo({ provider, outcome }));
  for (const { provider, milliseconds } of answers) if (provider !== PROVIDER_ID) expect(milliseconds).toBeLessThan(AT_ONCE_MILLISECONDS);
}

beforeEach(() => rmSync(storage(), { force: true }));

beforeAll(async () => {
  realBefore = await realOpencodeFiles(REAL_HOME);
  realSpisorPlaces = await realPlaces(process.env);
  realSpisorBefore = await contentsUnder(realSpisorPlaces);
  home = await homeWithEntry(async (stage) => [{ manifest: providerManifest(), entry_source: await bundledProvider(join(stage, PROVIDER)), settings: {} }]);
  copyFileSync(join(REPOSITORY, "test", DRIVER), join(home.base, DRIVER));
  changedBound(home, "SETTLE_MILLISECONDS", SETTLE_MILLISECONDS);
}, SETUP_TIMEOUT_MILLISECONDS);

afterAll(async () => {
  try {
    expect(await leakedFiles(REAL_HOME, realBefore, basename(home.base))).toEqual([]);
    expect(changedFiles(realSpisorBefore, await contentsUnder(realSpisorPlaces))).toEqual([]);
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
  it.each(RUNTIMES)("starts the host under %s beside OpenCode, keeps the models it offers and lists them at once the next time", async (_runtime, program, programArguments) => {
    const first = await loaded(program(), programArguments);
    const second = await loaded(program(), programArguments);

    expect(first.id).toBe("opencode-loader");
    for (const report of [first, second]) {
      expectOthersAtOnce(report);
      expect(report.ours.outcome).toBe(SERVED);
    }
    expect([first.listedAtOnce, second.listedAtOnce]).toEqual([[], [MODEL]]);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("keeps of a model nothing but what OpenCode lists of it: no key, no address", async () => {
    await loaded(process.execPath, []);

    const kept = keptText();
    expect(Object.keys(JSON.parse(kept) as object).sort()).toEqual(["earlier", "format", "models", "name", "providerID"]);
    expect(kept).not.toMatch(/https?:|sk-ant|apiKey|settings/);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("has OpenCode ask this loader for a prompt that names no model when the one it would pick is this loader's, and only then", async () => {
    const report = await loaded<Record<string, string>>(process.execPath, [], ["unnamed"]);
    expect(report).toMatchObject({ configured: "forebay", lastUsed: "forebay", ownBeforeLastUsed: "own" });
  }, RUN_TIMEOUT_MILLISECONDS);

  it("follows the model the user configures while OpenCode runs, and has no model list built anew for a prompt", async () => {
    const restore = replacedInProcessEntry(home, () => NO_HOST);
    try {
      const report = await loaded<object>(process.execPath, [], ["configuredWhileRunning"]);
      expect(report).toMatchObject({ wentTo: ["own", PROVIDER_ID, "own", "free"], builds: [expect.toBeOneOf([0, 1]) as number, 0, 0, 0] });
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("lists a model configured by its provider and id before a prompt asks for it, and has that provider answer at once", async () => {
    const { listed, answer } = await loaded<{ listed: Record<string, string>; answer: Asked }>(process.execPath, [], ["configuredInFull"]);
    expect(listed).toEqual({ [MODEL]: MODEL, [`${PROVIDER}:${MODEL}`]: `${MODEL} (${PROVIDER})` });
    expect(answer).toMatchObject({ provider: PROVIDER_ID, outcome: SERVED });
    expect(answer.milliseconds).toBeLessThan(AT_ONCE_MILLISECONDS);
  }, RUN_TIMEOUT_MILLISECONDS);

  /** First prompts of which it is certain or not who chose their model, and what becomes of them whenever they come. */
  const FIRST_PROMPTS: NamedCase[] = [
    ["a model of ours that the app names", { by: "app 2.6.6", takes: "ours" }, "forebay, served"],
    ["a free model that the app names, the configured one being ours", { by: "app 2.5.1", takes: "free", configured: "ours" }, "refused"],
    ["one, the configured model being the user's", { by: "app 2.6.6", takes: "free", configured: "own" }, "free, sent"],
    ["one that was used last", { by: "app 2.5.1", takes: "free", lastUsed: "free" }, "free, sent"],
    ["one of a connected account", { by: "app 2.6.6", takes: "free", account: "connected" }, "free, sent"],
    ["one the user configured a key for", { by: "app 2.6.6", takes: "free", account: "configured" }, "free, sent"],
    ...THEIRS_FROM_THE_APP,
    ["a free model the terminal took", { by: "terminal", takes: "free" }, "refused"],
    ["one with a skill attached", { by: "terminal with a skill", takes: "free" }, "refused"],
    ["one with a file and an agent", { by: "terminal with a file and an agent", takes: "free", configured: "own" }, "own, sent"],
    ["the user's model with a file and an agent, ours being configured", { by: "terminal with a file and an agent", takes: "own", configured: "ours" }, "own, sent"],
    ["one, what the user picked before being offered no more", { by: "terminal", takes: "free", picked: ["unknown"], pickedBefore: true }, "refused"],
    ["one, the configured model being ours", { by: "terminal", takes: "free", configured: "ours" }, "forebay, served"],
    ["one, the configured model being the user's", { by: "terminal", takes: "free", configured: "own" }, "own, sent"],
    ["one, the user's model being picked before", { by: "terminal", takes: "free", picked: ["own"], pickedBefore: true }, "own, sent"],
    ["one configured", { by: "terminal", takes: "free", configured: "free" }, "free, sent"],
    ["one picked in this server's time", { by: "terminal", takes: "free", configured: "ours", picked: ["free"] }, "free, sent"],
    ["one picked before, nothing being configured", { by: "terminal", takes: "free", picked: ["free"], pickedBefore: true }, "free, sent"],
    ["one picked before, ours being configured", { by: "terminal", takes: "free", configured: "ours", picked: ["free"], pickedBefore: true }, "forebay, served"],
    ["one of a connected account in the terminal", { by: "terminal", takes: "free", account: "connected" }, "free, sent"],
    ["the user's model the terminal took", { by: "terminal", takes: "own", configured: "ours" }, "forebay, served"],
    ["the user's model that was picked before", { by: "terminal", takes: "own", configured: "ours", picked: ["ours", "own"], pickedBefore: true }, "own, sent"],
    ["the user's model, the configured one being nobody's", { by: "terminal", takes: "own", configured: "unknown" }, "own, sent"],
    ["a model named to run", { by: "run", takes: "free", configured: "ours" }, "free, sent"],
    ["none named to run, ours being used last", { by: "run", lastUsed: "ours" }, "forebay, served"],
    ["none named to run, the default agent having the user's and ours being configured", { by: "run", ofAgent: "own", configured: "ours" }, "own, sent"],
    ["none named to run, the default agent having a free one", { by: "run", ofAgent: "free" }, "free, sent"],
    ["none named to run", { by: "run" }, "refused"],
  ];

  it("has a prompt sent while the host starts go to the model that was chosen, and to no vendor nobody chose", async () => {
    await expectCases(FIRST_PROMPTS);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("has one sent long after the start go there too", async () => {
    const fromTheScreenAndRun = FIRST_PROMPTS.filter(([, given]) => !(given as { by: string }).by.startsWith("app"));
    await expectCases(fromTheScreenAndRun.map(([what, given, outcome]) => [what, { ...given, isLate: true }, outcome]));
  }, RUN_TIMEOUT_MILLISECONDS);

  /** First prompts meant for a model of ours that no provider offers any more, wherever it was chosen. */
  const PROMPTS_FOR_A_GONE_MODEL: NamedCase[] = [
    ["configured, the terminal taking a free one", { by: "terminal", takes: "free", configured: "ours gone" }, "forebay, gone"],
    ["configured, the terminal taking the user's", { by: "terminal", takes: "own", configured: "ours gone" }, "forebay, gone"],
    ["configured, none named to run", { by: "run", configured: "ours gone" }, "forebay, gone"],
    ["configured, one that is offered used last", { by: "run", configured: "ours gone", lastUsed: "ours" }, "forebay, gone"],
    ["used last", { by: "run", lastUsed: "ours gone" }, "forebay, gone"],
    ["the session's own, from the terminal", { by: "terminal", takes: "ours gone", configured: "ours" }, "forebay, gone"],
    ["the session's own, from the app", { by: "app 2.6.6", takes: "ours gone", configured: "own" }, "forebay, gone"],
    ["named to run", { by: "run", takes: "ours gone", configured: "own" }, "forebay, gone"],
    ["picked before, the terminal taking a free one", { by: "terminal", takes: "free", picked: ["ours gone"], pickedBefore: true }, "forebay, gone"],
    ["the agent's", { by: "run", ofAgent: "ours gone", configured: "own" }, "forebay, gone"],
    ["the agent's, the terminal taking the user's", { by: "terminal", takes: "own", ofAgent: "ours gone" }, "forebay, gone"],
    ["configured, the app naming a free one", { by: "app 2.6.6", takes: "free", configured: "ours gone" }, "refused"],
  ];

  it.each([["while the host starts", false], ["long after the start", true]])("lets no other model answer for one of ours that is gone, %s", async (_when, isLate) => {
    await expectCases(PROMPTS_FOR_A_GONE_MODEL.map(([what, given, outcome]) => [what, { ...given, isLate }, outcome]));
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each<[string, object]>([
    ["configured", { by: "terminal", takes: "free", configured: "ours" }],
    ["used last", { by: "run", lastUsed: "ours" }],
    ["the agent's", { by: "run", ofAgent: "ours" }],
  ])("takes a model of ours for no gone one at a start that never listed it: %s", async (what, given) => {
    const restore = replacedInProcessEntry(home, startAfterASecond);
    try {
      await expectCases([[what, given, "forebay, served"]]);
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("holds no model the user picked when the host does not come, and none goes to a vendor nobody chose", async () => {
    const restore = replacedInProcessEntry(home, () => NO_HOST);
    try {
      await expectCases([
        ...THEIRS_FROM_THE_APP,
        ["a free model that the app names", { by: "app 2.6.6", takes: "free" }, "refused"],
        ["one, the configured model being the user's", { by: "app 2.6.6", takes: "free", configured: "own" }, "free, sent"],
        ["one used last", { by: "app 2.6.6", takes: "free", lastUsed: "free" }, "free, sent"],
        ["a free model the terminal took", { by: "terminal", takes: "free" }, "refused"],
        ["one in the next session", { by: "terminal", takes: "free" }, "refused"],
        ["one after the configured model changed", { by: "terminal", takes: "free", configured: "unknown" }, "refused"],
        ["one picked before", { by: "terminal", takes: "free", picked: ["free"], pickedBefore: true }, "free, sent"],
        ["one, the configured model being ours", { by: "terminal", takes: "free", configured: "ours" }, "forebay, no host today"],
        ["one of a connected account", { by: "terminal", takes: "free", account: "connected" }, "free, sent"],
        ["none named to run", { by: "run" }, "refused"],
        ["none named to run, ours being configured", { by: "run", configured: "ours" }, "forebay, no host today"],
      ]);
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each([
    ["the user's model", "own", "own", "sent"],
    ["a model of ours", "ours", "forebay", SERVED],
    ["nothing", "nothing", "free", "refused"],
  ])("lets no refused session decide what a prompt without a model runs on, %s being used before it", async (_what, used, provider, outcome) => {
    const { refused, run } = await loaded<{ refused: Asked; run: Asked }>(process.execPath, [], ["afterRefused", used]);
    expect([comeTo(refused), run.provider]).toEqual(["refused", provider]);
    expect(comeTo(run)).toBe(outcome === "refused" ? "refused" : comeTo({ provider, outcome }));
  }, RUN_TIMEOUT_MILLISECONDS);

  it("nor one that was refused before the server started", async () => {
    expect(comeTo((await loaded<{ run: Asked }>(process.execPath, [], ["afterRefusedBefore"])).run)).toBe("refused");
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each(["own", "free"])("leaves the model of a user's command alone, %s, as a first prompt and after an answer", async (model) => {
    const { wentTo } = await loaded<{ wentTo: string[][] }>(process.execPath, [], ["command", model]);
    expect(wentTo).toEqual([[model, "sent"], [model, "sent"]]);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("lets no free model answer that the terminal took for another agent of a session", async () => {
    expect(await loaded<object>(process.execPath, [], ["agentChanged"])).toMatchObject({ wentTo: ["own", "own"] });
  }, RUN_TIMEOUT_MILLISECONDS);

  it("takes no second Enter for a yes to the free model of another agent, but the user's pick", async () => {
    const { outcomes } = await loaded<{ outcomes: string[][] }>(process.execPath, [], ["agentChangedSentAgain"]);
    const refusal = expect.stringContaining(CHOOSE) as string;
    expect(outcomes).toEqual(Array.from({ length: 2 }, () => [refusal, refusal, "sent"]));
  }, RUN_TIMEOUT_MILLISECONDS);

  it("leaves a session the free model the user picked though it is compacted since", async () => {
    expect(await loaded<object>(process.execPath, [], ["compacted"])).toMatchObject({ wentTo: ["free", "free"] });
  }, RUN_TIMEOUT_MILLISECONDS);

  it("sets no model while the user has this loader's front door disabled", async () => {
    await setLoaderSetting(home, "plugins.opencode-proxy.enabled", false);
    try {
      const report = await loaded<{ outcome: string; model?: object }>(process.execPath, [], ["switchedOff"]);
      expect([report.outcome, report.model]).toEqual(["sent", undefined]);
    } finally {
      await setLoaderSetting(home, "plugins.opencode-proxy.enabled", true);
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("lets a free model take a turn no prompt began only where it answered before", async () => {
    const { answered, never } = await loaded<{ answered: string; never: string }>(process.execPath, [], ["unasked"]);
    expect(answered).toBe("sent");
    expect(never).toMatch(/^OpenCode took free\/f by itself/);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("names the model the user chose when it is offered no more", async () => {
    const { answers } = await loaded<{ answers: Asked[] }>(process.execPath, [], ["cases", JSON.stringify([{ by: "terminal", takes: "free", picked: ["unknown"], pickedBefore: true }])]);
    expect(answers[0]!.outcome).toMatch(/^OpenCode took free\/f by itself: only-the-host-knows\/m, which you chose, is not offered\n/);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("keeps a session on the chosen model though the terminal sets the one it took once more", async () => {
    expect(await loaded<object>(process.execPath, [], ["enteredTwice", "50"])).toMatchObject({ wentTo: ["own", "own"] });
    expect(await loaded<object>(process.execPath, [], ["enteredTwice", String(LONG_AFTER_MILLISECONDS)])).toMatchObject({ wentTo: ["own", "own"] });
  }, RUN_TIMEOUT_MILLISECONDS);

  it("moves a prompt off a free model that OpenCode lists no more", async () => {
    expect(await loaded<object>(process.execPath, [], ["denied"])).toMatchObject({ provider: "own", outcome: "sent" });
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each([
    ["fails", "sessionsFail"],
    ["never ends", "sessionsHang"],
  ])("stops a free model and no other when the check of who chose it %s", async (_what, broken) => {
    const restore = changedBound(home, "START_BOUND_MILLISECONDS", START_BOUND_MILLISECONDS);
    const { free, own } = await loaded<{ free: Asked; own: Asked }>(process.execPath, [], ["unjudged", broken]).finally(restore);
    for (const outcome of [free.outcome, free.title]) expect(outcome).toMatch(/^opencode-loader cannot tell whether you chose free\/f[^]*\nfix: choose a model/);
    expect(own).toMatchObject({ provider: "own", outcome: "sent" });
  }, RUN_TIMEOUT_MILLISECONDS);

  it("holds up no model of the user's for a start that never ends", async () => {
    const restore = replacedInProcessEntry(home, () => "export function startHost() {\n  return new Promise(() => {});\n}\n");
    try {
      await expectCases([
        ...THEIRS_FROM_THE_APP,
        ["the user's model that the app names, the configured one being nobody's", { by: "app 2.6.6", takes: "own", configured: "unknown" }, "own, sent"],
        ["the user's model the terminal took", { by: "terminal", takes: "own" }, "own, sent"],
        ["the user's model that was picked before, the configured one being nobody's", { by: "terminal", takes: "own", configured: "unknown", picked: ["own"], pickedBefore: true }, "own, sent"],
        ["a model named to run that nobody has", { by: "run", takes: "unknown" }, "only-the-host-knows, not listed"],
      ]);
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("leaves every model somebody chose alone while none of its providers offers one", async () => {
    const restore = replacedInProcessEntry(home, () => HOST_WITHOUT_MODELS);
    try {
      await expectCases([
        ...THEIRS_FROM_THE_APP.filter(([, given]) => !("configured" in given)),
        ["a free model that the app names", { by: "app 2.6.6", takes: "free" }, "free, sent"],
        ["a free model the terminal took", { by: "terminal", takes: "free" }, "refused"],
        ["the user's model that the app names, the configured one being ours", { by: "app 2.6.6", takes: "own", configured: "ours" }, "own, sent"],
      ]);
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("holds nothing while the user has this loader's front door disabled", async () => {
    await setLoaderSetting(home, "plugins.opencode-proxy.enabled", false);
    try {
      await expectCases([
        ...THEIRS_FROM_THE_APP,
        ["a free model that the app names", { by: "app 2.6.6", takes: "free" }, "free, sent"],
        ["a free model the terminal took", { by: "terminal", takes: "free" }, "free, sent"],
        ["none named to run", { by: "run" }, "free, sent"],
      ]);
    } finally {
      await setLoaderSetting(home, "plugins.opencode-proxy.enabled", true);
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("takes no prompt sent again for a yes to a model nobody chose, but the user's pick", async () => {
    const { outcomes } = await loaded<{ outcomes: string[] }>(process.execPath, [], ["sentAgain", "3500"]);
    const refusal = expect.stringContaining(CHOOSE) as string;
    expect(outcomes).toEqual([refusal, refusal, refusal, "sent"]);
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each(RUNTIMES)("under %s keeps one host for every project folder and reload, stops it with the last, and starts the next only then", async (_runtime, program, programArguments) => {
    const restore = replacedInProcessEntry(home, countingStart);
    try {
      const report = await loaded<{ outcomes: string[] }>(program(), programArguments, ["folders"]);
      expect(report.outcomes).toEqual(Array.from({ length: 5 }, () => SERVED));
      expect(report.hosts).toMatchObject({ starts: 3, stops: 3, mostAtOnce: 1 });
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  describe("whose keeper says that a provider came", () => {
    const sign = (): string => join(home.base, "provider-came");
    let restores: (() => void)[] = [];

    beforeEach(() => {
      rmSync(`${sign()}.log`, { force: true });
      restores = [replacedInProcessEntry(home, () => HOST_WHOSE_ANSWERS_ARE_HELD), replacedKeeper(home, keeper(sign()))];
      changedBound(home, "QUIET_MILLISECONDS", 2000);
      changedBound(home, "HOLD_MILLISECONDS", 1000);
    }, SETUP_TIMEOUT_MILLISECONDS);

    afterEach(() => restores.reverse().forEach((restore) => restore()));

    function played<Report>(scenario: string): Promise<DriverReport<Report>> {
      return loaded<Report>(process.execPath, [], [scenario, sign()]);
    }

    it("swaps the host at once when no answer runs, and else as soon as the last one is over, for every folder", async () => {
      changedBound(home, "QUIET_MILLISECONDS", UNREACHED_MILLISECONDS);
      const report = await played<Record<string, unknown>>("swapped");
      expect(report).toMatchObject({ first: "host 1", atOnce: ["host 2", "host 2"], meanwhile: "host 2", startsWhileRunning: 2, ran: "host 2", after: "host 3" });
      expect(report.hosts).toMatchObject({ starts: 3, stops: 3, mostAtOnce: 1, cut: 0 });
    }, RUN_TIMEOUT_MILLISECONDS);

    it("holds new requests back for a moment when answers overlap without a pause, and cuts none", async () => {
      changedBound(home, "HOLD_MILLISECONDS", UNREACHED_MILLISECONDS);
      const report = await played<{ first: string; outcomes: string[]; heldBack: string; after: string }>("overlapping");
      expect(report).toMatchObject({ first: "host 1", heldBack: "host 2", after: "host 2" });
      expect(report.hosts).toMatchObject({ starts: 2, mostAtOnce: 1, cut: 0 });
    }, RUN_TIMEOUT_MILLISECONDS);

    it("has others wait once and no longer than the hold for an answer that takes longer, then swaps after it", async () => {
      changedBound(home, "QUIET_MILLISECONDS", 300);
      const report = await played<{ heldBack: { milliseconds: number } }>("long");
      expect(report).toMatchObject({ long: "host 1", heldBack: { answer: "host 1" }, later: Array(5).fill("host 1"), holds: 1, after: "host 2" });
      expect(report.heldBack.milliseconds).toBeGreaterThan(500);
      expect(report.hosts).toMatchObject({ starts: 2, stops: 2, mostAtOnce: 1, cut: 0 });
    }, RUN_TIMEOUT_MILLISECONDS);

    it("holds new requests back less and less often while several agents leave no quiet moment, and cuts none", async () => {
      const quiet = 300;
      changedBound(home, "QUIET_MILLISECONDS", quiet);
      changedBound(home, "HOLD_MILLISECONDS", 300);
      const report = await played<{ outcomes: string[]; heldBackAt: number[] }>("agents");
      expect(report).toMatchObject({ startsBefore: 1, after: "host 2" });
      expect(report.outcomes).toContain("host 1");
      const [first, second, third] = report.heldBackAt as [number, number, number];
      expect(second - first).toBeGreaterThan(2 * quiet);
      expect(third - second).toBeGreaterThan(4 * quiet);
      expect(report.hosts).toMatchObject({ mostAtOnce: 1, cut: 0 });
    }, RUN_TIMEOUT_MILLISECONDS);

    it("leaves no timer that keeps the process alive once the folder went during a hold", async () => {
      changedBound(home, "QUIET_MILLISECONDS", 500);
      changedBound(home, "HOLD_MILLISECONDS", UNREACHED_MILLISECONDS);
      const report = await played<{ timers: number }>("heldAtUnload");
      expect(report.stderr).toContain("holds new requests back");
      expect(report.timers).toBe(0);
    }, RUN_TIMEOUT_MILLISECONDS);

    describe("and a host that is refused, stuck or slow at that moment", () => {
      /** Plays the scenario with a host that behaves as `behaviour` says of its number, and what the keeper did. */
      async function behaving<Report>(scenario: string, behaviour: string): Promise<DriverReport<Report>> {
        restores.push(replacedInProcessEntry(home, () => HOST_BY_NUMBER(behaviour)));
        return played<Report>(scenario);
      }

      it("tells the reason to a request that waited for a model when the next host is refused", async () => {
        changedBound(home, "SETTLE_MILLISECONDS", UNREACHED_MILLISECONDS);
        const report = await behaving<Asked>("waitingAtSwap", '(number) => ({ offers: false, start: () => { if (number > 1) throw new Error("no host today"); } })');
        expect(report.outcome).toContain("no host today");
      }, RUN_TIMEOUT_MILLISECONDS);

      it("has the next host answer a request whose own was stopped while it was judged", async () => {
        const report = await behaving<Asked>("judgedAtSwap", '(number, isStopped) => ({ offers: number > 1, isBare: () => isStopped.then(() => { throw new Error("the host stopped"); }) })');
        expect(report.outcome).toBe("host 2");
      }, RUN_TIMEOUT_MILLISECONDS);

      it("starts the next host though the front door of the one before never set up", async () => {
        changedBound(home, "STOP_BOUND_MILLISECONDS", 2000);
        const report = await behaving<Asked>("stuckAtSwap", "(number) => ({ setUp: () => (number === 1 ? new Promise(() => {}) : undefined) })");
        expect(report.outcome).toBe("host 2");
      }, RUN_TIMEOUT_MILLISECONDS);

      it("lets a front door that sets up after its host was stopped take nothing from the next", async () => {
        changedBound(home, "STOP_BOUND_MILLISECONDS", 1000);
        const report = await behaving<Asked & { later: string }>("stuckAtSwap", "(number) => ({ setUp: () => (number === 1 ? new Promise((resolve) => setTimeout(resolve, 4000)) : undefined) })");
        expect(report).toMatchObject({ outcome: "host 2", later: "host 2" });
      }, RUN_TIMEOUT_MILLISECONDS);

      it("has no front door look at the models but the one of the host that serves, however late another sets up", async () => {
        changedBound(home, "STOP_BOUND_MILLISECONDS", 1000);
        const looks = "async (context) => { const look = (when) => context.model.transform((editor) => void (globalThis.modelLooks ??= []).push(when + number + editor.default.get()?.providerID)); "
          + "await look(\"early \"); if (number === 1) await new Promise((resolve) => setTimeout(resolve, 4000)); await look(\"late \"); }";
        const report = await behaving<Asked & { looks: string[] }>("stuckAtSwap", `(number) => ({ setUp: ${looks} })`);
        expect(report).toMatchObject({ outcome: "host 2", looks: ["late 2own"] });
      }, RUN_TIMEOUT_MILLISECONDS);

      it("has the next host answer a request whose own was stopped and never judged it", async () => {
        const report = await behaving<Asked>("judgedAtSwap", "(number) => ({ offers: number > 1, isBare: () => new Promise(() => {}) })");
        expect(report.outcome).toBe("host 2");
      }, RUN_TIMEOUT_MILLISECONDS);

      it("has another host answer when the one before ended by itself", async () => {
        const report = await behaving<Asked>("endedByItself", "(number) => ({ offers: number > 1, ended: number > 1 ? undefined : new Promise((resolve) => setTimeout(resolve, 500)) })");
        expect(report).toMatchObject({ outcome: "host 2", hosts: { starts: 2 } });
      }, RUN_TIMEOUT_MILLISECONDS);

      it("tells the reason when each host ends by itself, and starts one for a prompt", async () => {
        const report = await behaving<Asked>("endedByItself", "() => ({ ended: Promise.resolve() })");
        expect(report.outcome).toContain("the host ended by itself");
        expect(report.hosts).toMatchObject({ starts: 2 });
      }, RUN_TIMEOUT_MILLISECONDS);

      it("gives a keeper its time though the start had to wait for the one before", async () => {
        const endsAtFirst = 'if (!existsSync(sign + ".log")) {\n  appendFileSync(sign + ".log", "first\\n");\n  process.exit(1);\n}\n';
        restores.pop()!();
        restores.push(replacedKeeper(home, keeper(sign(), 2000).replace("const took", `${endsAtFirst}const took`)));
        changedBound(home, "START_BOUND_MILLISECONDS", 3 * START_BOUND_MILLISECONDS);
        const report = await behaving<{ second: string }>("askedTwice", "(number) => ({ start: () => (number === 1 ? new Promise(() => {}) : undefined) })");
        expect(report.second).toBe("host 2");
        expect(report.stderr).not.toContain("goes on without the providers");
      }, RUN_TIMEOUT_MILLISECONDS);

      it.each([
        ["starts its host once that of an older version of the entry was stopped", "leaves", "host 1", 1],
        ["starts none beside that of an older version of the entry which still answers", "stays", "the entry from before the update has not let go of its host", 0],
      ])("%s", async (_what, older, outcome, starts) => {
        restores.push(replacedInProcessEntry(home, () => HOST_BY_NUMBER("() => ({})")));
        if (older === "stays") changedBound(home, "START_BOUND_MILLISECONDS", START_BOUND_MILLISECONDS);
        const report = await loaded<Asked & { isStopped: boolean }>(process.execPath, [], ["updated", older]);
        expect(report.outcome).toContain(outcome);
        expect(report.isStopped).toBe(starts > 0);
        expect(report.hosts?.starts ?? 0).toBe(starts);
      }, RUN_TIMEOUT_MILLISECONDS);

      it("starts no host beside one whose start takes longer than it may", async () => {
        changedBound(home, "START_BOUND_MILLISECONDS", START_BOUND_MILLISECONDS);
        const report = await behaving<{ first: string; second: string }>("askedTwice", "(number) => ({ start: () => (number === 1 ? new Promise((resolve) => setTimeout(resolve, 13000)) : undefined) })");
        expect(report).toMatchObject({ first: expect.stringContaining("the host did not start within 8 seconds") as string, second: "host 2" });
        expect(report.hosts).toMatchObject({ mostAtOnce: 1 });
      }, RUN_TIMEOUT_MILLISECONDS);

      it("closes the keeper when the last folder went before the start was refused", async () => {
        const report = await behaving<{ keeper: string }>("goneBeforeRefusal", '() => ({ start: () => new Promise((resolve, reject) => setTimeout(() => reject(new Error("no host today")), 1000)) })');
        expect(report.keeper).toBe("closed");
      }, RUN_TIMEOUT_MILLISECONDS);

      it.each([
        ["never ready", "askedTwice", "host 1", 1],
        ["ready later", "askedOnceReady", "host 2", 2],
      ])("starts the host without a keeper that is %s, and another once it is", async (_what, scenario, second, starts) => {
        restores.pop()!();
        restores.push(replacedKeeper(home, keeper(sign(), UNREACHED_MILLISECONDS)));
        changedBound(home, "START_BOUND_MILLISECONDS", START_BOUND_MILLISECONDS);
        const report = await behaving(scenario, "() => ({})");
        expect(report).toMatchObject({ first: "host 1", second, hosts: { starts, mostAtOnce: 1 } });
      }, RUN_TIMEOUT_MILLISECONDS);

      it("keeps the keeper for another try after a refused start", async () => {
        const report = await behaving("askedTwice", '(number) => ({ start: () => { if (number === 1) throw new Error("no host today"); } })');
        expect(report).toMatchObject({ first: expect.stringContaining("no host today") as string, second: "host 2" });
        expect(readFileSync(`${sign()}.log`, "utf8").split("started").length - 1).toBe(1);
      }, RUN_TIMEOUT_MILLISECONDS);
    });

    /** What was shown of the lines that `pattern` finds, with a keeper that says `lines` at once, the first one alone. */
    async function shownOf(lines: string[], pattern: RegExp): Promise<string[]> {
      const says = `if (!existsSync(sign + ".log")) console.error(${JSON.stringify(lines.join("\n"))});\nconst took`;
      restores.pop()!();
      restores.push(replacedKeeper(home, keeper(sign()).replace("const took", () => says)));
      return (await played<{ stderr: string }>("kept")).stderr.split(/\r?\n/).filter((line) => pattern.test(line));
    }

    it("shows each warning of a keeper with its fix, one that comes again too", async () => {
      const said = ["numbers-provider is away", "fix: wait", "numbers-provider is back", "numbers-provider is away", "fix: wait", "numbers-provider is back", "numbers-provider is away", "fix: sign in again", "words-provider is away", "fix: sign in again"];
      expect(await shownOf(said, /-provider is|^fix: (wait|sign in again)$/)).toEqual(said);
    }, RUN_TIMEOUT_MILLISECONDS);

    it("shows the first warnings of a flood, and as the keeper ends how many more there were and the last", async () => {
      const said = Array.from({ length: 1000 }, (_, number) => [`numbers-provider ended as process ${number}`, `fix: look at ${number}`]).flat();
      expect(await shownOf(said, /ended as process|^fix: look at|not shown/)).toEqual([...said.slice(0, 60), "opencode-loader: 970 more warnings came within a minute and are not shown but for the last", ...said.slice(-2)]);
    }, RUN_TIMEOUT_MILLISECONDS);

    it("starts another keeper for one that ended by itself, and closes it with the last folder", async () => {
      expect(await played("kept")).toMatchObject({ first: "host 1", after: "host 2" });
      const started = "started session --for";
      expect(readFileSync(`${sign()}.log`, "utf8").trim().split("\n")).toEqual([started, "ended", started, "closed"]);
    }, RUN_TIMEOUT_MILLISECONDS);
  });

  it("tells why the providers beside OpenCode were not started when the host refuses", async () => {
    const restores = [replacedInProcessEntry(home, () => NO_HOST), replacedKeeper(home, REFUSING_KEEPER)];
    try {
      const report = await loaded(process.execPath, []);
      expectRefused(report, "no host today");
      expect(report.ours.outcome).toContain("numbers-provider needs a newer host\nfix: update it");
    } finally {
      restores.forEach((restore) => restore());
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("tells the last that they said in the refusal, though so much came before it that it was not shown", async () => {
    const flood = Array.from({ length: 1000 }, (_, number) => `numbers-provider ended as process ${number}\nfix: look at ${number}`);
    const says = [...flood, "numbers-provider needs a newer host", "fix: update it"].join("\n");
    const restores = [replacedInProcessEntry(home, () => NO_HOST), replacedKeeper(home, `process.exitCode = 1;\nconsole.error(${JSON.stringify(says)});\n`)];
    try {
      const { ours } = await loaded(process.execPath, []);
      expect(ours.outcome).toContain("process 999\nfix: look at 999\nnumbers-provider needs a newer host\nfix: update it");
      expect(ours.outcome.split("ended as process")).toHaveLength(30);
    } finally {
      restores.forEach((restore) => restore());
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("starts one host though folders come and go before it is up", async () => {
    const restore = replacedInProcessEntry(home, countingStart);
    try {
      const report = await loaded<{ outcome: string }>(process.execPath, [], ["quick"]);
      expect(report.outcome).toBe(SERVED);
      expect(report.hosts).toMatchObject({ starts: 1, stops: 0 });
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("answers a request that waited while its folder unloaded", async () => {
    const report = await loaded<{ waited: string; milliseconds: number }>(process.execPath, [], ["waiting"]);
    expect(report.waited).toBe(SERVED);
    expect(report.milliseconds).toBeLessThan(AT_ONCE_MILLISECONDS);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("asks no provider for a request interrupted at any point of its wait", async () => {
    const restore = replacedInProcessEntry(home, () => HOST_THAT_WAITS);
    try {
      const { before, unloaded, meanwhile } = await loaded<{ before: string; unloaded: string; meanwhile: string[] }>(process.execPath, [], ["interrupted"]);
      const ended = "OpenCode ended the request";
      expect({ before, unloaded, meanwhile }).toEqual({ before: ended, unloaded: ended, meanwhile: meanwhile.map(() => ended) });
      expect(meanwhile.length).toBeGreaterThan(1);
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("hands the front door what OpenCode tells of a session", async () => {
    const restore = replacedInProcessEntry(home, () => HOST_THAT_ASKS_WHOSE);
    try {
      expect(await loaded(process.execPath, [], ["whose"])).toMatchObject({ outcome: "asked by ses_test" });
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("keeps the host while a request runs that began before an unload, for the folder loaded again too", async () => {
    const restore = replacedInProcessEntry(home, () => HOST_WITH_A_RUNNING_REQUEST);
    try {
      const report = await loaded(process.execPath, [], ["running"]);
      expect(report).toMatchObject({ stopsWhileRunning: 0, listedAtOnce: [MODEL], outcome: "served by the host", starts: 1 });
      expect((report as unknown as Asked).milliseconds).toBeLessThan(AT_ONCE_MILLISECONDS);
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("refuses a kept model once its provider had its time to bring it back, and keeps it no longer", async () => {
    await loaded(process.execPath, []);
    const kept = keptNow();
    keepText(JSON.stringify({ ...kept, models: [...kept.models, { ...kept.models[0], id: "claude-gone" }] }));

    const report = await loaded<{ listedAtOnce: string[]; outcome: string }>(process.execPath, [], ["gone", "claude-gone"]);

    expect(report.listedAtOnce).toEqual([MODEL, "claude-gone"]);
    expect(report.outcome).toMatch(/no running provider offers claude-gone[^]*the interface, which opencode-loader opens/);
    expect(keptIds()).toEqual([MODEL]);
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each<[string, (kept: KeptList) => unknown]>([
    ["of another format", (kept) => ({ ...kept, format: 0 })],
    ["that is no list at all", () => 7],
    ["without a name", ({ name: _name, ...kept }) => kept],
    ["whose earlier providers are no ids", (kept) => ({ ...kept, earlier: [null] })],
    ["with an empty entry", (kept) => ({ ...kept, models: [...kept.models, null] })],
    ["with an entry that is an id alone", (kept) => ({ ...kept, models: [...kept.models, { id: "claude-old" }] })],
    ["with an entry that lacks a field of a field", (kept) => ({ ...kept, models: [{ ...kept.models[0], time: {} }] })],
    ["with an entry whose field holds another kind", (kept) => ({ ...kept, models: [{ ...kept.models[0], variants: [null] }] })],
    ["with a model of another provider", (kept) => ({ ...kept, models: [{ ...kept.models[0], providerID: "own" }] })],
  ])("takes no list %s, and writes it anew", async (_what, damaged) => {
    await loaded(process.execPath, []);
    const whole = keptText();
    keepText(JSON.stringify(damaged(JSON.parse(whole) as KeptList)));

    const report = await loaded(process.execPath, []);

    expect(report).toMatchObject({ listedAtOnce: [], own: { outcome: "sent" }, ours: { outcome: SERVED } });
    expect(keptText()).toBe(whole);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("answers a request for a model nobody offers though its folder unloads while it waits", async () => {
    const report = await loaded<Asked>(process.execPath, [], ["unloading"]);
    expect(report.outcome).toContain("no running provider offers claude-gone");
  }, RUN_TIMEOUT_MILLISECONDS);

  it("tells the front door's reason, which names the provider, for a model mapped to one that is not installed", async () => {
    const forget = storeModelMap(home, { "claude-sonnet-gone": [{ provider: "alpha", model: "m" }] });
    try {
      const report = await loaded<Asked>(process.execPath, [], ["gone", "claude-sonnet-gone"]);
      expect(report.outcome).toContain("the provider alpha is not running");
    } finally {
      forget();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("names the interface to who asks for a model while no provider is there", async () => {
    await setLoaderSetting(home, `plugins.${PROVIDER}.enabled`, false);
    try {
      const report = await loaded<Asked>(process.execPath, [], ["gone", "claude-sonnet-gone"]);
      expect(report.outcome).toContain("fix: install a provider or sign in to one in the interface, which opencode-loader opens, then open OpenCode again");
    } finally {
      await setLoaderSetting(home, `plugins.${PROVIDER}.enabled`, true);
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("still takes a model last used under an earlier provider id for its own, and serves or refuses it", async () => {
    await loaded(process.execPath, []);
    const kept = keptNow();
    const models = kept.models.map((model) => ({ ...model, providerID: "former" }));
    keepText(JSON.stringify({ ...kept, providerID: "former", name: "former", models }));

    for (let start = 0; start < 2; start++) {
      const report = await loaded<Record<"atOnce" | "later" | "gone", Asked>>(process.execPath, [], ["renamed", "former"]);
      expect(report.atOnce).toMatchObject({ provider: "former", outcome: SERVED });
      expect(report.later).toMatchObject({ provider: "former", outcome: SERVED });
      expect(report.gone).toMatchObject({ provider: "former", outcome: expect.stringContaining("no running provider offers claude-gone") as string });
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("leaves a provider of the user's that has its id to them, lists nothing under it, and says so", async () => {
    const restore = replacedInProcessEntry(home, countingStart);
    try {
      const report = await loaded<TheirsReport>(process.execPath, [], ["theirs", PROVIDER_ID]);
      for (const asked of [report.atOnce, report.later]) expect(asked).toMatchObject({ provider: PROVIDER_ID, outcome: "sent" });
      expect([report.listedAtOnce, report.listed]).toEqual([["m"], ["m"]]);
      expect(report.stderr).toContain("opencode.providerId");
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("lists nothing under the user's id either when OpenCode reads their providers only after the host is up", async () => {
    const report = await loaded<TheirsReport>(process.execPath, [], ["theirsLater", PROVIDER_ID]);
    expect([report.listedAtOnce, report.listed]).toEqual([["m"], ["m"]]);
  }, RUN_TIMEOUT_MILLISECONDS);

  it("answers for no provider of the user's whose id it had before", async () => {
    await loaded(process.execPath, []);
    const kept = keptNow();
    keepText(JSON.stringify({ ...kept, providerID: "former", models: [] }));
    const restore = replacedInProcessEntry(home, countingStart);
    try {
      const report = await loaded<TheirsReport>(process.execPath, [], ["theirs", "former"]);
      for (const asked of [report.atOnce, report.later]) expect(asked).toMatchObject({ provider: "former", outcome: "sent" });
      expect([report.listedAtOnce, report.listed]).toEqual([["m"], ["m"]]);
    } finally {
      restore();
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it("says so when OpenCode no longer tells which model it takes for a prompt", async () => {
    const report = await loaded<Asked>(process.execPath, [], ["untold"]);
    expect(report.provider).toBe("own");
    expect(report.stderr).toContain("no sessions are told");
  }, RUN_TIMEOUT_MILLISECONDS);

  it("answers with C's reason, naming the setting, when the front door the standard requires is disabled", async () => {
    await setLoaderSetting(home, "plugins.opencode-proxy.enabled", false);
    try {
      const report = await loaded(process.execPath, []);
      expectRefused(report, "plugins.opencode-proxy.enabled");
      expect(report.stderr.split("spisor did not start opencode-loader").length - 1).toBe(1);
      expect(report.ours.outcome).not.toContain("the host ended by itself");
    } finally {
      await setLoaderSetting(home, "plugins.opencode-proxy.enabled", true);
    }
  }, RUN_TIMEOUT_MILLISECONDS);

  it.each([
    ["is gone", undefined],
    ["is empty", ""],
    ["says nothing", "null"],
  ])("tells once what mends the record of what is in use when it %s", async (_what, text) => {
    const record = join(home.places.SPISOR_CACHE!, "hosts", "spisor-host.json");
    const kept = readFileSync(record);
    if (text === undefined) rmSync(record);
    else writeFileSync(record, text);
    try {
      const report = await loaded(process.execPath, []);
      expectRefused(report, `${record}, which records what is in use, cannot be read`);
      expect(report.ours.outcome.match(/^fix: /gm)).toHaveLength(1);
      expect(report.ours.outcome).not.toMatch(/no such file|JSON input|Cannot read properties|run spisor-host/);
    } finally {
      writeFileSync(record, kept);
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

  it("tells of a start and of a front door that never answer after the bound, holding up nothing else, and serves once a later start does", async () => {
    const restores = [replacedInProcessEntry(home, hangingStart), changedBound(home, "START_BOUND_MILLISECONDS", 2 * START_BOUND_MILLISECONDS)];
    try {
      const { outcomes } = await loaded<{ outcomes: { own: number; milliseconds: number; outcome: string }[] }>(process.execPath, [], ["again", "3"]);
      expect(outcomes.map(({ outcome }) => outcome)).toEqual([
        expect.stringContaining("the host did not start within 16 seconds"),
        expect.stringContaining("opencode-proxy did not set up within 16 seconds"),
        SERVED,
      ]);
      expect(outcomes[0]!.milliseconds).toBeGreaterThan(START_BOUND_MILLISECONDS);
      for (const { own } of outcomes) expect(own).toBeLessThan(AT_ONCE_MILLISECONDS);
    } finally {
      restores.forEach((restore) => restore());
    }
  }, RUN_TIMEOUT_MILLISECONDS);
});
