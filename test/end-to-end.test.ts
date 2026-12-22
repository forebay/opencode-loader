import { existsSync, mkdtempSync, readdirSync, readFileSync, realpathSync, rmSync, writeFileSync } from "node:fs";
import { homedir, tmpdir } from "node:os";
import { basename, delimiter, dirname, join } from "node:path";
import { afterAll, afterEach, beforeAll, describe, expect, it } from "vitest";
import { interrupterSource } from "../siblings/opencode-proxy/test/fixtures/interrupter.js";
import {
  isolatedEnvironment,
  madeFolders,
  OPENCODE_VERSIONS,
  opencodeBinary,
  processesOf,
  ranOpencode,
  withoutCredentials,
  withVariables,
} from "../siblings/opencode-proxy/test/fixtures/opencode-cli.js";
import { leakedFiles, realOpencodeFiles } from "../siblings/opencode-proxy/test/fixtures/real-home.js";
import { builtCatalog, checkedSpisorHost, spisorHost, type World } from "./catalog-world.js";
import { endToEndRoot, liesUnderOnWindows } from "./end-to-end-gate.js";
import { homeWithEntry, LOADER, type Home } from "./home.js";
import { bundledProvider, MODEL_REFERENCE, PROVIDER, providerManifest, SERVED } from "./provider.js";
import { userPathEntriesUnder } from "./user-path.js";

const IS_WINDOWS = process.platform === "win32";
const RUN_BOUND_MILLISECONDS = 180000;
const TEST_TIMEOUT_MILLISECONDS = 300000;
const SETUP_TIMEOUT_MILLISECONDS = 600000;
const REMOVE = { recursive: true, force: true, maxRetries: 30, retryDelay: 1000 };
const ASKED = ["run", "--title", "asked", "-m", MODEL_REFERENCE, "say hi"];

const REAL_HOME = realpathSync(homedir());
let realBefore: Map<string, string>;

beforeAll(async () => {
  realBefore = await realOpencodeFiles(REAL_HOME);
}, SETUP_TIMEOUT_MILLISECONDS);

/** No OpenCode is left running, and nothing of the runs under `base` is in the real home or on the real user PATH. */
async function expectNothingLeft(version: string, base: string): Promise<void> {
  expect(processesOf(opencodeBinary(version))).toEqual([]);
  expect(userPathEntriesUnder(base)).toEqual([]);
  expect(await leakedFiles(REAL_HOME, realBefore, basename(base))).toEqual([]);
}

describe.each(OPENCODE_VERSIONS)("the entry inside OpenCode %s, in a home laid out with a provider", (version) => {
  let home: Home | undefined;

  afterEach(() => home?.remove(), SETUP_TIMEOUT_MILLISECONDS);

  /** Lays the home out with the test provider under `settings`, and answers how OpenCode is asked something in it. */
  async function opencodeIn(settings: Record<string, unknown>): Promise<(parameters: string[]) => ReturnType<typeof ranOpencode>> {
    const laid = await homeWithEntry(async (stage) => [{ manifest: providerManifest(), entry_source: await bundledProvider(join(stage, PROVIDER)), settings }]);
    home = laid;
    const isolated = { ...isolatedEnvironment(join(laid.base, "opencode"), laid.opencodeConfig), ...laid.places };
    const project = join(laid.base, "project");
    madeFolders(isolated, [project]);
    const environment = withVariables(withoutCredentials(process.env), isolated);
    return (parameters) => ranOpencode(opencodeBinary(version), parameters, project, environment, RUN_BOUND_MILLISECONDS);
  }

  it("serves a request through opencode-proxy and the provider", async () => {
    const opencode = await opencodeIn({});

    const run = await opencode(ASKED);

    expect(run.stdout, run.stderr).toContain(SERVED);
    expect(run.code).toBe(0);
    await expectNothingLeft(version, home!.base);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("tells the provider of an interrupted request", async () => {
    const record = join(mkdtempSync(join(tmpdir(), "ocl-record-")), "calls.log");
    try {
      const opencode = await opencodeIn({ mode: "hang-handle", record });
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

describe.runIf(ROOT !== undefined).each(OPENCODE_VERSIONS)("opencode-loader installed from a catalog, launching OpenCode %s", (version) => {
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
  }, TEST_TIMEOUT_MILLISECONDS);

  it("serves a request through the provider it was given, and leaves no OpenCode and no layer running", async () => {
    checkedSpisorHost(world, ["install", "--catalog", catalog, "--plugin", PROVIDER]);

    const run = spisorHost(world, ["launch", LOADER, "--standalone", ...ASKED]);

    expect(run.stdout, run.stderr).toContain(SERVED);
    expect(run.status).toBe(0);
    await expectNothingLeft(version, world.base);
    const runs = join(world.environment.SPISOR_STATE!, "bundles", "runs", LOADER);
    await expect.poll(() => (existsSync(runs) ? readdirSync(runs) : []), { timeout: 60000 }).toEqual([]);
  }, TEST_TIMEOUT_MILLISECONDS);
});
