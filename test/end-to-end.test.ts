import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, realpathSync, rmSync, writeFileSync } from "node:fs";
import { homedir, tmpdir } from "node:os";
import { basename, delimiter, dirname, join } from "node:path";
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
} from "../siblings/opencode-proxy/test/fixtures/opencode-cli.js";
import { OWN_ANSWER, OWN_MODEL, ownProvider, type OwnProvider } from "../siblings/opencode-proxy/test/fixtures/own-provider.js";
import { leakedFiles, realOpencodeFiles } from "../siblings/opencode-proxy/test/fixtures/real-home.js";
import { builtCatalog, checkedSpisorHost, spisorHost, type World } from "./catalog-world.js";
import { endToEndRoot, liesUnderOnWindows } from "./end-to-end-gate.js";
import { homeWithEntry, keptList, liveRuns, LOADER, recordRunHere, replacedInProcessEntry, runRecords, setLoaderSetting, shortenedBound, type Home } from "./home.js";
import { bundledProvider, MODEL_REFERENCE, PROVIDER, providerManifest, SERVED } from "./provider.js";
import { userPathEntriesUnder } from "./user-path.js";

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

/** No OpenCode is left running, and nothing of the runs under `base` is in the real home. */
async function expectNothingLeft(version: string, base: string): Promise<void> {
  expect(processesOf(opencodeBinary(version))).toEqual([]);
  expect(await leakedFiles(REAL_HOME, realBefore, basename(base))).toEqual([]);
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
    ["runs a provider that fails at its start", { mode: 5 }, async (laid: Laid) => shortenedBound(laid.home, "SETTLE_MILLISECONDS", 2000), "none of its providers offers claude-sonnet-4-5"],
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
    if (lost) rmSync(keptList(laid.home));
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

  itOnce("lists the models it kept at once, before it is up", async () => {
    const laid = await laidOut();
    expect((await laid.opencode(ASKED)).stdout).toContain(SERVED);
    replacedInProcessEntry(laid.home, () => HUNG);

    const listed = await laid.opencode(["models"]);

    expect(listed.stdout.split(/\r?\n/)).toContain(MODEL_REFERENCE);
  }, TEST_TIMEOUT_MILLISECONDS);

  itOnce("answers through the user's own provider though the list of models it kept is damaged", async () => {
    const laid = await laidOut();
    expect((await laid.opencode(ASKED)).stdout).toContain(SERVED);
    replacedInProcessEntry(laid.home, () => HUNG);
    const kept = JSON.parse(readFileSync(keptList(laid.home), "utf8")) as object;
    writeFileSync(keptList(laid.home), JSON.stringify({ ...kept, models: [{ id: "claude-old", providerID: PROVIDER_ID }] }));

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

describe.runIf(ROOT !== undefined).each(OPENCODE_VERSIONS.slice(-1))("opencode-loader installed from a catalog, launching OpenCode %s", (version) => {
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
    const report = JSON.parse(checkedSpisorHost(world, ["install", "--catalog", catalog])) as InstallReport;

    expect(report.enabled).toEqual(["opencode-proxy"]);
    expect(report.loaders.find((loader) => loader.id === LOADER)?.commands).toHaveLength(1);
    expect(readdirSync(join(configDirectory, "plugins"))).toEqual([`spisor-${LOADER}.js`]);
    expect(userPathEntriesUnder(world.base)).toEqual(IS_WINDOWS ? [join(world.environment.SPISOR_STATE!, "bin")] : []);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("serves a request through the provider it was given, and leaves no OpenCode and no layer running", async () => {
    checkedSpisorHost(world, ["install", "--catalog", catalog, "--plugin", PROVIDER]);

    const state = world.environment.SPISOR_STATE!;
    const launched = async (): Promise<void> => {
      const run = spisorHost(world, ["launch", LOADER, "--standalone", ...ASKED]);
      expect(run.stdout, run.stderr).toContain(SERVED);
      expect(run.status).toBe(0);
      await expectNothingLeft(version, world.base);
    };

    await launched();
    await launched();

    await expect.poll(() => liveRuns(state), { timeout: LAYER_BOUND_MILLISECONDS }).toEqual([]);
    expect(runRecords(state)).toEqual([]);
  }, TEST_TIMEOUT_MILLISECONDS);
});
