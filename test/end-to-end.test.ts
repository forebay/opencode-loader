import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, realpathSync, rmSync, writeFileSync } from "node:fs";
import { homedir, tmpdir } from "node:os";
import { basename, delimiter, dirname, join } from "node:path";
import { DatabaseSync } from "node:sqlite";
import { afterAll, afterEach, beforeAll, beforeEach, describe, expect, it } from "vitest";
import { interrupterSource } from "../siblings/opencode-proxy/test/fixtures/interrupter.js";
import {
  installedOpencode,
  isolatedEnvironment,
  madeFolders,
  OPENCODE_VERSIONS,
  opencodeBinary,
  processesOf,
  ranOpencode,
  startedServer,
  withoutCredentials,
  withVariables,
  type OpencodeServer,
} from "../siblings/opencode-proxy/test/fixtures/opencode-cli.js";
import { OWN_ANSWER, OWN_MODEL, ownProvider, type OwnProvider } from "../siblings/opencode-proxy/test/fixtures/own-provider.js";
import { leakedFiles, realOpencodeFiles } from "../siblings/opencode-proxy/test/fixtures/real-home.js";
import { builtCatalog, checkedSpisorHost, typedOc, type World } from "./catalog-world.js";
import { endToEndRoot, liesUnderOnWindows } from "./end-to-end-gate.js";
import { homeWithEntry, layerProcess, liveRuns, LOADER, recordRunHere, replacedInProcessEntry, runRecords, setLoaderSetting, changedBound, storeModelMap, type Home } from "./home.js";
import { bundledProvider, MODEL, MODEL_REFERENCE, PROVIDER, providerManifest, SERVED } from "./provider.js";
import { openedTerminal, recentIn, type Terminal } from "./terminal.js";
import { APP_PROMPTS, desktopApp } from "./desktop-app.js";
import { userPathEntriesUnder } from "./user-path.js";
import { witnessIn, type Witness } from "./witness.js";

const IS_LINUX = process.platform === "linux";
const IS_WINDOWS = process.platform === "win32";
const RUN_BOUND_MILLISECONDS = 180000;
const TEST_TIMEOUT_MILLISECONDS = 300000;
const SETUP_TIMEOUT_MILLISECONDS = 600000;
const REMOVE = { recursive: true, force: true, maxRetries: 30, retryDelay: 1000 };
/** How long the entry waits for a host to start, which nobody but its own models' prompts waits for. */
const START_BOUND_MILLISECONDS = 60000;
/** How long a layer a launch started may live on after it, until it finds that nobody holds it. */
const LAYER_BOUND_MILLISECONDS = 60000;
const ASKED = ["run", "--title", "asked", "-m", MODEL_REFERENCE, "say hi"];
/** The provider id opencode-proxy has unless its settings say otherwise. */
const PROVIDER_ID = "forebay";
const ASKED_NO_MODEL = ["run", "--title", "asked", "say hi"];
const ASKED_OWN = ["run", "--title", "asked", "-m", OWN_MODEL, "say hi"];

/** A provider written in C, which runs in a process of its own beside OpenCode, and what it answers. */
const C_PROVIDER = "connector-stub";
const C_SERVED = "served by stub-model";
const ASKED_C = ["run", "--title", "asked", "-m", `${PROVIDER_ID}/stub-model`, "say hi"];
/** Longer than another keeper takes to be started and another answer to come meanwhile. */
const LONG_ANSWER_MILLISECONDS = 25000;
/** How long what died may take to be replaced, or what nobody needs to end. */
const REPAIR_BOUND_MILLISECONDS = 60000;

const REAL_HOME = realpathSync(homedir());
let realBefore: Map<string, string>;

beforeAll(async () => {
  await installedOpencode();
  realBefore = await realOpencodeFiles(REAL_HOME);
}, SETUP_TIMEOUT_MILLISECONDS);

/** Stores another provider id in the settings of opencode-proxy, which had none stored. */
function setProviderId(home: Home, providerId: string): void {
  mkdirSync(dirname(home.frontDoorSettings), { recursive: true });
  writeFileSync(home.frontDoorSettings, JSON.stringify({ opencode: { providerId } }), { flag: "wx" });
}

/** Calls `use` with the store OpenCode keeps its sessions and its plugins' values in. */
function withStore<Answer>(environment: NodeJS.ProcessEnv, use: (store: DatabaseSync) => Answer): Answer {
  const store = new DatabaseSync(join(environment.XDG_DATA_HOME!, "opencode", "opencode.db"));
  try {
    return use(store);
  } finally {
    store.close();
  }
}

/** The one value OpenCode keeps for the entry, the models last offered. */
const KEPT = "key LIKE 'plugin:%:models-last-offered'";

function forgetKept(environment: NodeJS.ProcessEnv): void {
  expect(withStore(environment, (store) => store.prepare(`DELETE FROM kv WHERE ${KEPT}`).run().changes)).toBe(1);
}

function damageKept(environment: NodeJS.ProcessEnv): void {
  withStore(environment, (store) => {
    const { value } = store.prepare(`SELECT value FROM kv WHERE ${KEPT}`).get() as { value: string };
    const damaged = { ...(JSON.parse(value) as object), models: [{ id: "claude-old", providerID: PROVIDER_ID }] };
    store.prepare(`UPDATE kv SET value = ? WHERE ${KEPT}`).run(JSON.stringify(damaged));
  });
}

/** No OpenCode is left running, and nothing of the runs under `base` is in the real home. */
async function expectNothingLeft(version: string, base: string): Promise<void> {
  expect(processesOf(opencodeBinary(version))).toEqual([]);
  expect(await leakedFiles(REAL_HOME, realBefore, basename(base))).toEqual([]);
}

/** Those of `processes` that still run. */
function runningOf(processes: readonly number[]): number[] {
  return processes.filter((id) => {
    try {
      return process.kill(id, 0);
    } catch {
      return false;
    }
  });
}

describe.each(OPENCODE_VERSIONS)("the entry inside OpenCode %s, in a home laid out with a provider", (version) => {
  /** For what this loader does alike under every OpenCode, since a second version would prove nothing more. */
  const itOnce = it.runIf(version === OPENCODE_VERSIONS[0]);
  let home: Home | undefined;
  let own: OwnProvider;

  beforeEach(async () => {
    own = await ownProvider();
  });

  afterEach(async () => {
    await own.close();
    home?.remove();
  }, SETUP_TIMEOUT_MILLISECONDS);

  interface Laid {
    home: Home;
    project: string;
    environment: NodeJS.ProcessEnv;
    opencode(parameters: string[]): ReturnType<typeof ranOpencode>;
  }

  /** A home with the test provider under `settings`, and a provider of the user's own in OpenCode's configuration. */
  async function laidOut(settings: Record<string, unknown> = {}, configuration: object = {}): Promise<Laid> {
    const laid = await homeWithEntry(async (stage) => [{ manifest: providerManifest(), entry_source: await bundledProvider(join(stage, PROVIDER)), settings }]);
    home = laid;
    const isolated = { ...isolatedEnvironment(join(laid.base, "opencode"), laid.opencodeConfig), ...laid.places };
    const project = join(laid.base, "project");
    madeFolders(isolated, [project]);
    writeFileSync(join(laid.opencodeConfig, "opencode.json"), JSON.stringify({ ...own.config, ...configuration }));
    const environment = withVariables(withoutCredentials(process.env), isolated);
    return { home: laid, project, environment, opencode: (parameters) => ranOpencode(opencodeBinary(version), parameters, project, environment, RUN_BOUND_MILLISECONDS) };
  }

  /** A start delayed past the moment OpenCode picks a model. */
  const slowStart = (original: string): string => `import { startHost as start } from ${JSON.stringify(`./${original}`)};
export async function startHost(options) {
  await new Promise((resolve) => setTimeout(resolve, 7000));
  return start(options);
}
`;

  /** A plugin loaded after this entry that holds the start up, so that the host is up before OpenCode reads the user's providers. */
  const SLOW_PLUGIN = 'export default { id: "slow", setup: () => new Promise((resolve) => setTimeout(resolve, 3000)) };\n';

  const HUNG = "export function startHost() {\n  return new Promise(() => {});\n}\n";

  itOnce.each([
    ["is refused", {}, (laid: Laid) => setLoaderSetting(laid.home, "plugins.opencode-proxy.enabled", false), "plugins.opencode-proxy.enabled"],
    ["was removed but for its entry", {}, async (laid: Laid) => rmSync(laid.home.places.SPISOR_CACHE!, REMOVE), "spisor did not start opencode-loader"],
    ["runs a provider that fails at its start", { mode: 5 }, async (laid: Laid) => changedBound(laid.home, "SETTLE_MILLISECONDS", 2000), "the provider test-provider is not running, as its activate threw"],
  ])("answers through the user's own provider when this loader %s, and tells the reason to who asks for its model", async (_what, settings, broken, reason) => {
    const laid = await laidOut(settings);
    await broken(laid);

    const mine = await laid.opencode(ASKED_OWN);
    const ours = await laid.opencode(ASKED);

    expect(mine.stdout, mine.stderr).toContain(OWN_ANSWER);
    expect(mine.code).toBe(0);
    expect(ours.stderr).toContain(reason);
    expect(ours.code).toBe(1);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("answers through the user's own provider without waiting for a start that never ends", async () => {
    const laid = await laidOut();
    replacedInProcessEntry(laid.home, () => HUNG);
    const askedAt = Date.now();

    const mine = await laid.opencode(ASKED_OWN);

    expect(Date.now() - askedAt).toBeLessThan(START_BOUND_MILLISECONDS);
    expect(mine.stdout, mine.stderr).toContain(OWN_ANSWER);
  }, TEST_TIMEOUT_MILLISECONDS);

  /** Not on Windows, where a developer's machine may run a server of its own. */
  it.skipIf(IS_WINDOWS)("holds no project folder of a server that lives on up for a start that never ends", async () => {
    const laid = await laidOut();
    replacedInProcessEntry(laid.home, () => HUNG);
    const folders = ["first", "second", "third"].map((name) => join(laid.home.base, name));
    folders.forEach((folder) => mkdirSync(folder));
    const server = await startedServer(opencodeBinary(version), laid.project, laid.environment);
    try {
      const askedAt = Date.now();
      for (const folder of folders) {
        const run = await server.run(ASKED_OWN, folder, RUN_BOUND_MILLISECONDS);
        expect(run.stdout, run.stderr).toContain(OWN_ANSWER);
      }
      expect(Date.now() - askedAt).toBeLessThan(START_BOUND_MILLISECONDS);
    } finally {
      await server.stop();
    }
  }, TEST_TIMEOUT_MILLISECONDS);

  it("serves a prompt that names no model through the configured one of this loader, never through another", async () => {
    const laid = await laidOut({}, { model: MODEL_REFERENCE });

    const run = await laid.opencode(ASKED_NO_MODEL);

    expect(run.stdout, run.stderr).toContain(SERVED);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("serves a request through opencode-proxy and the provider", async () => {
    const { opencode } = await laidOut();

    const run = await opencode(ASKED);

    expect(run.stdout, run.stderr).toContain(SERVED);
    expect(run.code).toBe(0);
    await expectNothingLeft(version, home!.base);
    expect(userPathEntriesUnder(home!.base)).toEqual([]);
  }, TEST_TIMEOUT_MILLISECONDS);

  it.each([
    ["the list of models it kept", false],
    ["that list lost", true],
  ])("never lets another vendor answer a prompt for the model last used, one of this loader's, though it starts slowly, with %s", async (_what, lost) => {
    const laid = await laidOut();
    expect((await laid.opencode(ASKED)).stdout).toContain(SERVED);
    if (lost) forgetKept(laid.environment);
    replacedInProcessEntry(laid.home, slowStart);

    const run = await laid.opencode(ASKED_NO_MODEL);

    expect(run.stdout, run.stderr).toContain(SERVED);
  }, TEST_TIMEOUT_MILLISECONDS);

  itOnce("refuses a prompt for the model last used, one of this loader's, once it cannot start, and lets no other vendor answer", async () => {
    const laid = await laidOut();
    expect((await laid.opencode(ASKED)).stdout).toContain(SERVED);
    await setLoaderSetting(laid.home, "plugins.opencode-proxy.enabled", false);

    const run = await laid.opencode(ASKED_NO_MODEL);

    expect(run.stdout).not.toContain(OWN_ANSWER);
    expect(run.stderr).toContain("plugins.opencode-proxy.enabled");
  }, TEST_TIMEOUT_MILLISECONDS);

  itOnce("serves the first prompt ever though its provider lists its models only after seconds", async () => {
    const laid = await laidOut({ firstAskDelay: "6000" });

    const run = await laid.opencode(ASKED);

    expect(run.stdout, run.stderr).toContain(SERVED);
  }, TEST_TIMEOUT_MILLISECONDS);

  const RENAMED = "renamed";
  const RENAMED_MODEL = `${RENAMED}/${MODEL}`;

  /** A home OpenCode never ran in, whose host starts slowly or never, with a witness of who is asked. */
  async function firstStart(start: (original: string) => string, configuration: object = {}, providerId = PROVIDER_ID): Promise<Laid & Witness> {
    const laid = await laidOut({}, configuration);
    if (providerId !== PROVIDER_ID) setProviderId(laid.home, providerId);
    changedBound(laid.home, "START_BOUND_MILLISECONDS", 12000);
    replacedInProcessEntry(laid.home, start);
    return { ...laid, ...witnessIn(laid.home.opencodeConfig, [PROVIDER_ID, RENAMED]) };
  }

  it("has a first prompt of a first start, sent before the host is up, served with a configured model only the host knows", async () => {
    const laid = await firstStart(slowStart, { model: RENAMED_MODEL }, RENAMED);

    const run = await laid.opencode(ASKED_NO_MODEL);

    expect(`${run.stdout}${run.stderr}`).toContain(SERVED);
    expect(laid.asked()).toEqual([]);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("asks no vendor for a prompt that names no model while none is chosen, tells what to do, and ends with a failure", async () => {
    const laid = await firstStart((original) => `export { startHost } from ${JSON.stringify(`./${original}`)};\n`);

    const run = await laid.opencode(ASKED_NO_MODEL);

    expect(run.stderr).toMatch(/by itself, and no model is chosen[^]*fix: choose a model with \/models/);
    expect(run.code).toBe(1);
    expect(laid.asked()).toEqual([]);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("asks no vendor nobody chose while the host never comes, tells why, and leaves one that is named alone", async () => {
    const laid = await firstStart(() => HUNG);

    const refused = await laid.opencode(ASKED_NO_MODEL);
    const askedAt = Date.now();
    const named = await laid.opencode(["run", "--title", "asked", "-m", "opencode/big-pickle", "say hi"]);

    expect(refused.stderr).toMatch(/by itself, and no model is chosen[^]*did not start within 12 seconds/);
    expect(named.stderr).toContain("answered by the witness");
    expect(Date.now() - askedAt).toBeLessThan(12000);
    expect(laid.asked()).toEqual(["opencode"]);
  }, TEST_TIMEOUT_MILLISECONDS);

  /** Enters `commands`, then a prompt as soon as OpenCode's terminal takes one, and answers what it wrote by `until`. */
  async function typedAtOnce(laid: Laid & Witness, commands: readonly string[], until: (terminal: Terminal) => boolean): Promise<string> {
    const terminal = await openedTerminal(opencodeBinary(version), laid.project, laid.environment, laid);
    try {
      for (const command of commands) await terminal.entered(command);
      await terminal.prompted("say hi");
      await expect.poll(() => until(terminal), { timeout: 60000 }).toBe(true);
      return terminal.written();
    } finally {
      await terminal.closed();
    }
  }

  describe.runIf(IS_LINUX)("typed into its terminal before the host is up", () => {
    it.each([
      ["the configured model", { model: MODEL_REFERENCE }, PROVIDER_ID],
      ["the configured model under an id only the host knows", { model: RENAMED_MODEL }, RENAMED],
    ])("is served by this loader when it is meant for %s, though it is the first start", async (_what, configuration, providerId) => {
      const laid = await firstStart(slowStart, configuration, providerId);

      const written = await typedAtOnce(laid, [], (terminal) => laid.asked().length > 0 || terminal.written().includes("served by"));

      expect(laid.asked()).toEqual([]);
      expect(written).toContain("served by");
    }, TEST_TIMEOUT_MILLISECONDS);

    it("is refused rather than sent to a vendor nobody chose, and goes to one the user picks there", async () => {
      const laid = await firstStart(() => HUNG);

      const written = await typedAtOnce(laid, [], (terminal) => laid.asked().length > 0 || terminal.written().includes("by itself"));
      const refusedAt = laid.asked();
      const pickedWithItsDefaultVariant = ["/models", "own", ""];
      await typedAtOnce(laid, pickedWithItsDefaultVariant, () => laid.asked().length > 0);

      expect(refusedAt).toEqual([]);
      expect(written).toContain("by itself");
      expect(recentIn(laid.environment)[0]).toEqual({ providerID: "own", modelID: "m" });
      expect(laid.asked()).toEqual(["own"]);
    }, TEST_TIMEOUT_MILLISECONDS);
  });

  describe.runIf(IS_LINUX)("typed into its terminal, no model being chosen", () => {
    it.each([
      ["while the host does not come", () => HUNG],
      ["while the host runs", (original: string) => `export { startHost } from ${JSON.stringify(`./${original}`)};\n`],
    ])("is refused in every new terminal %s", async (_when, start) => {
      const laid = await firstStart(start);

      const refused = await typedAtOnce(laid, [], (terminal) => laid.asked().length > 0 || terminal.written().includes("by itself"));
      const refusedAgain = await typedAtOnce(laid, [], (terminal) => laid.asked().length > 0 || terminal.written().includes("by itself"));

      for (const written of [refused, refusedAgain]) expect(written).toContain("by itself");
      expect(laid.asked()).toEqual([]);
    }, TEST_TIMEOUT_MILLISECONDS);

    it("is not held while the user has opencode-proxy disabled", async () => {
      const laid = await firstStart((original) => `export { startHost } from ${JSON.stringify(`./${original}`)};\n`);
      await setLoaderSetting(laid.home, "plugins.opencode-proxy.enabled", false);

      await typedAtOnce(laid, [], (terminal) => laid.asked().length > 0 || terminal.written().includes("by itself"));

      expect(laid.asked()).toEqual(["opencode"]);
    }, TEST_TIMEOUT_MILLISECONDS);
  });

  /** Not on Windows, where a developer's machine may run a server of its own. */
  it.skipIf(IS_WINDOWS)("lets every prompt of the desktop app go to the user's model it names, the configured one being ours and the host not coming", async () => {
    const laid = await firstStart(() => HUNG, { model: MODEL_REFERENCE });
    const server = await startedServer(opencodeBinary(version), laid.project, laid.environment);
    try {
      for (const [nth, send] of APP_PROMPTS.entries()) {
        await send(await desktopApp(laid.environment, laid.project));
        await expect.poll(() => laid.asked(), { timeout: 60000 }).toEqual(Array.from({ length: nth + 1 }, () => "own"));
      }
    } finally {
      await server.stop();
    }
  }, TEST_TIMEOUT_MILLISECONDS);

  itOnce("lists the models it kept at once, before it is up", async () => {
    const laid = await laidOut();
    expect((await laid.opencode(ASKED)).stdout).toContain(SERVED);
    replacedInProcessEntry(laid.home, () => HUNG);

    const listed = await laid.opencode(["models"]);

    expect(listed.stdout.split(/\r?\n/)).toContain(MODEL_REFERENCE);
  }, TEST_TIMEOUT_MILLISECONDS);

  itOnce.each([
    ["a provider that is not installed", { model: "another-model" }, { [MODEL]: [{ provider: "alpha", model: "m" }] }, "the provider alpha is not running"],
    ["one that refuses to name its models", { mode: "models-refused" }, { [MODEL]: [{ provider: PROVIDER, model: MODEL }] }, "has not answered which models it serves"],
  ])("tells the reason that names the provider when a model is mapped to %s", async (_what, settings, modelMap, reason) => {
    const laid = await laidOut(settings);
    storeModelMap(laid.home, modelMap);

    const run = await laid.opencode(ASKED);

    expect(run.stderr).toContain(reason);
  }, TEST_TIMEOUT_MILLISECONDS);

  itOnce("answers through the user's own provider though the list of models it kept is damaged", async () => {
    const laid = await laidOut();
    expect((await laid.opencode(ASKED)).stdout).toContain(SERVED);
    replacedInProcessEntry(laid.home, () => HUNG);
    damageKept(laid.environment);

    const mine = await laid.opencode(ASKED_OWN);

    expect(mine.stdout, mine.stderr).toContain(OWN_ANSWER);
  }, TEST_TIMEOUT_MILLISECONDS);

  itOnce("serves a prompt for the model last used after its provider got another id, and lets no other vendor answer", async () => {
    const laid = await laidOut();
    expect((await laid.opencode(ASKED)).stdout).toContain(SERVED);
    setProviderId(laid.home, "renamed");

    for (let start = 0; start < 2; start++) {
      const run = await laid.opencode(ASKED_NO_MODEL);
      expect(run.stdout, run.stderr).toContain(SERVED);
    }
  }, TEST_TIMEOUT_MILLISECONDS);

  it("leaves a provider of the user's that has its id to them, and lists none of its models there", async () => {
    const { providers } = own.config as { providers: { own: object } };
    const laid = await laidOut({}, { providers: { [PROVIDER_ID]: providers.own } });
    writeFileSync(join(laid.home.opencodeConfig, "plugins", "z-slow.js"), SLOW_PLUGIN);

    const mine = await laid.opencode(["run", "--title", "asked", "-m", `${PROVIDER_ID}/m`, "say hi"]);
    const listed = await laid.opencode(["models"]);

    expect(mine.stdout, mine.stderr).toContain(OWN_ANSWER);
    expect(listed.code, listed.stderr).toBe(0);
    expect(listed.stdout).not.toContain(MODEL_REFERENCE);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("leaves a model of a provider that is not its own to OpenCode's error, and waits for none an unrelated agent names", async () => {
    const laid = await laidOut({}, { model: OWN_MODEL, agents: { unrelated: { mode: "primary", model: "gone/x" } } });
    replacedInProcessEntry(laid.home, () => HUNG);
    const askedAt = Date.now();

    const mine = await laid.opencode(ASKED_NO_MODEL);
    const foreign = await laid.opencode(["run", "--title", "asked", "-m", "gone/x", "say hi"]);

    expect(Date.now() - askedAt).toBeLessThan(START_BOUND_MILLISECONDS);
    expect(mine.stdout, mine.stderr).toContain(OWN_ANSWER);
    expect(foreign.stderr).toContain("Model unavailable: gone/x");
  }, TEST_TIMEOUT_MILLISECONDS);

  /** Not on Windows, where a developer's machine may run a server of its own. */
  it.skipIf(IS_WINDOWS)("answers a turn OpenCode takes up again by itself after its server was killed, though it starts slowly", async () => {
    const folder = mkdtempSync(join(tmpdir(), "ocl-resumed-"));
    const record = join(folder, "calls.log");
    const calls = (): string[] => (existsSync(record) ? readFileSync(record, "utf8").trim().split("\n").filter((line) => line.startsWith("handled")) : []);
    const laid = await laidOut({ mode: "silent", record });
    const binary = opencodeBinary(version);
    try {
      const first = await startedServer(binary, laid.project, laid.environment);
      const cut = first.run(ASKED, laid.project, RUN_BOUND_MILLISECONDS);
      await expect.poll(calls, { timeout: START_BOUND_MILLISECONDS }).toHaveLength(1);
      await first.kill();
      await cut;
      replacedInProcessEntry(laid.home, slowStart);

      const second = await startedServer(binary, laid.project, laid.environment);
      try {
        await second.run(["session", "list"], laid.project, RUN_BOUND_MILLISECONDS);
        await expect.poll(calls, { timeout: START_BOUND_MILLISECONDS }).toHaveLength(2);
      } finally {
        await second.stop();
      }
    } finally {
      rmSync(folder, REMOVE);
    }
  }, TEST_TIMEOUT_MILLISECONDS);

  /** A private server is killed with its command, on Windows before it can take its record back. */
  itOnce("leaves no run that counts as living, and clears the record of a killed one at the next start", async () => {
    const { opencode, home: laid } = await laidOut();
    const state = laid.places.SPISOR_STATE!;
    await opencode(ASKED);
    const left = runRecords(state);

    const next = await opencode(ASKED);

    expect(next.stdout, next.stderr).toContain(SERVED);
    expect(runRecords(state).filter((record) => left.includes(record))).toEqual([]);
    expect(await liveRuns(state)).toEqual([]);
    expect(runRecords(state)).toEqual([]);
    await recordRunHere(state);
    expect(await liveRuns(state)).toHaveLength(1);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("tells the provider of an interrupted request", async () => {
    const record = join(mkdtempSync(join(tmpdir(), "ocl-record-")), "calls.log");
    try {
      const { opencode } = await laidOut({ mode: "hang-handle", record });
      writeFileSync(join(home!.opencodeConfig, "plugins", "interrupter.js"), interrupterSource(record, false));

      await opencode(ASKED);

      const [handled, ...rest] = readFileSync(record, "utf8").trim().split("\n");
      expect(rest).toEqual([handled!.replace("handled", "cancelled")]);
      await expectNothingLeft(version, home!.base);
    } finally {
      rmSync(dirname(record), REMOVE);
    }
  }, TEST_TIMEOUT_MILLISECONDS);
});

const ROOT = endToEndRoot({ platform: process.platform, environment: process.env, systemTemporary: tmpdir() });

interface InstallReport {
  enabled: string[];
  loaders: Array<{ id: string; commands: string[] }>;
}

describe.runIf(ROOT !== undefined).each(OPENCODE_VERSIONS.slice(-1))("opencode-loader installed from a catalog, whose oc starts OpenCode %s", (version) => {
  let world: World;
  let catalog: string;
  let configDirectory: string;

  function systemPath(): string[] {
    const systemRoot = process.env.SystemRoot;
    return systemRoot === undefined ? ["/usr/bin", "/bin"] : [join(systemRoot, "System32"), systemRoot];
  }

  /** @implNote The running Node is on the PATH, since an install that finds none downloads one. */
  function environmentUnder(base: string): Record<string, string> {
    const systemRoot = process.env.SystemRoot;
    return {
      ...isolatedEnvironment(join(base, "opencode"), configDirectory),
      PATH: [dirname(opencodeBinary(version)), dirname(process.execPath), ...systemPath()].join(delimiter),
      ...(systemRoot === undefined ? {} : { SystemRoot: systemRoot }),
      SPISOR_HOME: join(base, "portable"),
      SPISOR_STATE: join(base, "state"),
      SPISOR_CACHE: join(base, "cache"),
      SPISOR_SECRETS: join(base, "secrets"),
    };
  }

  /** Installs the loader, which the user chooses, with `plugins`. */
  function installed(...plugins: string[]): InstallReport {
    const chosen = plugins.flatMap((plugin) => ["--plugin", plugin]);
    return JSON.parse(checkedSpisorHost(world, ["install", "--catalog", catalog, "--host", LOADER, ...chosen])) as InstallReport;
  }

  /** The world with `changes` in its environment, one of undefined taken out. */
  function worldWith(changes: Readonly<Record<string, string | undefined>>): World {
    const environment = Object.fromEntries(Object.entries({ ...world.environment, ...changes }).filter((entry): entry is [string, string] => entry[1] !== undefined));
    return { base: world.base, environment };
  }

  beforeAll(async () => {
    const base = realpathSync(mkdtempSync(join(ROOT!, "loader-end-to-end-")));
    if (IS_WINDOWS && !liesUnderOnWindows(base, process.env.RUNNER_TEMP!)) throw new Error(`the temp base ${base} lies outside RUNNER_TEMP`);
    configDirectory = join(base, "opencode", "user", ".config", "opencode");
    world = { base, environment: environmentUnder(base) };
    madeFolders(world.environment, []);
    catalog = await builtCatalog(world, {});
  }, SETUP_TIMEOUT_MILLISECONDS);

  afterAll(() => {
    try {
      checkedSpisorHost(world, ["remove", LOADER]);
      expect(userPathEntriesUnder(world.base)).toEqual([]);
    } finally {
      rmSync(world.base, REMOVE);
    }
  }, SETUP_TIMEOUT_MILLISECONDS);

  it("puts its entry into OpenCode's plugins folder and enables opencode-proxy alone", () => {
    const report = installed();

    expect(report.enabled).toEqual(["opencode-proxy"]);
    expect(report.loaders.find((loader) => loader.id === LOADER)?.commands).toEqual(["oc", "ocl", "opencode-loader"]);
    expect(readdirSync(join(configDirectory, "plugins"))).toEqual([`spisor-${LOADER}.js`]);
    expect(userPathEntriesUnder(world.base)).toEqual(IS_WINDOWS ? [join(world.environment.SPISOR_STATE!, "bin")] : []);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("serves a request through the provider it was given, and leaves no OpenCode and no layer running", async () => {
    installed(PROVIDER);

    const state = world.environment.SPISOR_STATE!;
    const launched = async (): Promise<void> => {
      const run = typedOc(world, ASKED);
      expect(run.stdout, run.stderr).toContain(SERVED);
      expect(run.status).toBe(0);
      await expectNothingLeft(version, world.base);
    };

    await launched();
    await launched();

    await expect.poll(() => liveRuns(state), { timeout: LAYER_BOUND_MILLISECONDS }).toEqual([]);
    expect(runRecords(state)).toEqual([]);
  }, TEST_TIMEOUT_MILLISECONDS);

  it.each([
    ["OPENCODE_CONFIG_DIR", (folder: string) => ({ OPENCODE_CONFIG_DIR: folder }), []],
    ["XDG_CONFIG_HOME", (folder: string) => ({ OPENCODE_CONFIG_DIR: undefined, XDG_CONFIG_HOME: folder }), ["opencode"]],
    ["the user's home", (folder: string) => ({ OPENCODE_CONFIG_DIR: undefined, XDG_CONFIG_HOME: undefined, HOME: folder, USERPROFILE: folder }), [".config", "opencode"]],
  ] as const)("serves a request where %s names OpenCode's folder", async (name, changes, below) => {
    installed(PROVIDER);
    const folder = join(world.base, "folders", name.replaceAll(/\W/g, "-"));
    mkdirSync(folder, { recursive: true });

    const run = typedOc(worldWith(changes(folder)), ASKED);

    expect(run.stdout, run.stderr).toContain(SERVED);
    expect(readdirSync(join(folder, ...below, "plugins"))).toEqual([`spisor-${LOADER}.js`]);
    await expectNothingLeft(version, world.base);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("starts nothing where OpenCode would read no entry", async () => {
    installed(PROVIDER);

    const run = typedOc(worldWith({ OPENCODE_CONFIG_DIR: "" }), ASKED);

    expect(run.stderr).toContain("OPENCODE_CONFIG_DIR is set to nothing");
    expect(run.stdout).toBe("");
    expect(run.status).toBe(1);
    await expectNothingLeft(version, world.base);
  }, TEST_TIMEOUT_MILLISECONDS);

  it.each(["upgrade", "update"])("hands `oc %s` to OpenCode, which has that version already", (word) => {
    installed(PROVIDER);

    const run = typedOc(world, [word, "--method", "npm", version]);

    expect(`${run.stdout}${run.stderr}`).toContain(`${version} is already installed`);
    expect(run.status).toBe(0);
  }, TEST_TIMEOUT_MILLISECONDS);

  describe("with a provider written in C", () => {
    let server: OpencodeServer;
    let state: string;
    let project: string;
    let providerFolder: string;

    beforeAll(async () => {
      installed(C_PROVIDER);
      const signedIn = typedOc(world, ["loader", "action", C_PROVIDER, "login"]);
      expect(signedIn.status, signedIn.stderr).toBe(0);
      state = world.environment.SPISOR_STATE!;
      project = join(world.base, "project");
      providerFolder = join(world.environment.SPISOR_HOME!, "plugins", C_PROVIDER);
      madeFolders(world.environment, [project]);
      server = await startedServer(opencodeBinary(version), project, world.environment);
    }, SETUP_TIMEOUT_MILLISECONDS);

    afterAll(() => server?.kill());

    const asked = () => server.run(ASKED_C, project, RUN_BOUND_MILLISECONDS);
    const isServed = async (): Promise<boolean> => (await asked()).stdout.includes(C_SERVED);
    const provider = (): number => layerProcess(state, "c")!;

    /** The process that looks after the provider, by the record a running spisor-host keeps of itself. */
    function keeper(): number | undefined {
      return runningOf(readdirSync(join(state, "bundles", "runs", "spisor-host")).map((record) => Number.parseInt(record, 10))).at(0);
    }

    /** Has the provider take `milliseconds` for each answer it begins from now on. */
    function answersTake(milliseconds: number): void {
      writeFileSync(join(providerFolder, "config.json"), JSON.stringify({ latency_ms: milliseconds }));
    }

    it("serves a request through it, and again through another process of it once it was killed", async () => {
      const first = await asked();
      expect(first.stdout, first.stderr).toContain(C_SERVED);
      const killed = provider();

      process.kill(killed, "SIGKILL");

      await expect.poll(isServed, { timeout: REPAIR_BOUND_MILLISECONDS }).toBe(true);
      expect(provider()).not.toBe(killed);
    }, TEST_TIMEOUT_MILLISECONDS);

    it("sends it no prompt from the moment it is switched off, and serves again at once when it is switched on", async () => {
      const accounts = (): string => readFileSync(join(providerFolder, "accounts.json"), "utf8");
      const file = join(world.environment.SPISOR_HOME!, "settings.json");
      const switched = (enabled: boolean): void => {
        const settings = JSON.parse(readFileSync(file, "utf8")) as { plugins: Record<string, { enabled: boolean }> };
        settings.plugins[C_PROVIDER]!.enabled = enabled;
        writeFileSync(file, JSON.stringify(settings));
      };
      expect(await isServed()).toBe(true);
      const accountsBefore = accounts();

      switched(false);
      const refused = [await asked(), await asked()];

      for (const { stdout, stderr, code } of refused) {
        expect(stderr, stdout).toContain(`the provider ${C_PROVIDER} is switched off, so nothing serves stub-model: switch it on again in the interface, which ${LOADER} opens, or pick another model with /models`);
        expect(code).toBe(1);
      }
      expect(accounts()).toBe(accountsBefore);
      switched(true);
      const again = await asked();
      expect(again.stdout, again.stderr).toContain(C_SERVED);
    }, TEST_TIMEOUT_MILLISECONDS);

    it("answers a running request whole when what looks after it is killed, and only then has another host take over", async () => {
      const accounts = (): string => readFileSync(join(providerFolder, "accounts.json"), "utf8");
      const accountsBefore = accounts();
      const hostsBefore = runRecords(state);
      const killed = keeper()!;
      let isAnswered = false;
      answersTake(LONG_ANSWER_MILLISECONDS);
      const long = asked().finally(() => (isAnswered = true));
      await expect.poll(accounts, { timeout: RUN_BOUND_MILLISECONDS }).not.toBe(accountsBefore);
      answersTake(0);

      process.kill(killed, "SIGKILL");
      await expect.poll(() => keeper() ?? killed, { timeout: REPAIR_BOUND_MILLISECONDS }).not.toBe(killed);
      const other = await asked();

      expect(other.stdout, other.stderr).toContain(C_SERVED);
      expect(isAnswered).toBe(false);
      expect(runRecords(state)).toEqual(hostsBefore);
      const { stdout, stderr } = await long;
      expect(stdout, stderr).toContain(C_SERVED);
      await expect.poll(() => runRecords(state).filter((record) => !hostsBefore.includes(record)), { timeout: REPAIR_BOUND_MILLISECONDS }).toHaveLength(1);
      await expect.poll(isServed, { timeout: REPAIR_BOUND_MILLISECONDS }).toBe(true);
    }, TEST_TIMEOUT_MILLISECONDS);

    it("leaves no process once OpenCode's server was killed", async () => {
      const processes = [provider(), keeper()!];
      expect(runningOf(processes)).toEqual(processes);

      await server.kill();

      await expect.poll(() => runningOf(processes), { timeout: REPAIR_BOUND_MILLISECONDS }).toEqual([]);
      await expect.poll(() => liveRuns(state), { timeout: REPAIR_BOUND_MILLISECONDS }).toEqual([]);
      await expectNothingLeft(version, world.base);
    }, TEST_TIMEOUT_MILLISECONDS);
  });
});
