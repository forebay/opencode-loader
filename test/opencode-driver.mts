// Loads the entry as OpenCode's server does and plays the scenario it is given, printing what the entry did.
import { existsSync, mkdirSync, readFileSync, utimesSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { pathToFileURL } from "node:url";

type Unload = () => Promise<void>;

interface ModelRef {
  providerID: string;
  id: string;
}

interface Entry {
  default: { id: string; setup(context: unknown): Promise<Unload> };
}

interface ProviderInfo {
  id: string;
  package: string;
  activation?: string;
  settings?: { baseURL?: string; apiKey?: string };
}

interface Listed {
  provider: ProviderInfo;
  models: Map<string, { id: string; name?: string }>;
}

/** The user's model, one of OpenCode's own, or one of this loader's: offered, offered no more, or under an id that only the host knows. */
type Named = "own" | "free" | "another free" | "ours" | "ours gone" | "unknown";

/** A session's first prompt and what stood before it. */
interface Case {
  /** Who sends it, by the shapes OpenCode 2.5.1 and 2.6.6 were seen to send. */
  by: keyof typeof SHAPES;
  /** The model it names, or none, so that OpenCode picks one. */
  takes?: Named;
  /** What OpenCode's configuration names, and the session last used in the folder. */
  configured?: Named;
  lastUsed?: Named;
  /** The model of OpenCode's default agent, which a session that names none runs on. */
  ofAgent?: Named;
  /** The models the user picked in OpenCode's terminal, the newest first, and whether that was before its server ran. */
  picked?: Named[];
  pickedBefore?: boolean;
  /** Whether the user connected an account to the provider of OpenCode's own, or configured a key for it. */
  account?: "connected" | "configured";
  /** Whether the host has long been up as the prompt comes, so that its providers had their time. */
  isLate?: boolean;
}

type Hook = (event: Record<string, unknown>) => unknown;
type Listener = (event: { type: string; created: number; data: { sessionID?: string; model?: ModelRef; previous?: ModelRef } }) => void;

const SESSION = "ses_test";
const OWN: ModelRef = { providerID: "own", id: "m" };
const OURS: ModelRef = { providerID: "forebay", id: "claude-sonnet-4-5" };
/** A model of a provider OpenCode brings itself, which its terminal takes when it lists none the user chose. */
const FREE: ModelRef = { providerID: "free", id: "f" };
const ANOTHER_FREE: ModelRef = { providerID: "free", id: "g" };
const NAMED: Record<Named, ModelRef> = { own: OWN, free: FREE, "another free": ANOTHER_FREE, ours: OURS, "ours gone": { providerID: OURS.providerID, id: "claude-gone" }, unknown: { providerID: "only-the-host-knows", id: "m" } };
const TEXT = "hi";
const EMPTY = { files: [], agents: [] };
const SHAPES = {
  terminal: () => ({ prompt: { text: TEXT, ...EMPTY } }),
  "terminal with a skill": () => ({ prompt: { text: TEXT, ...EMPTY, skills: [{ id: "s" }] } }),
  "terminal with a file and an agent": () => ({ prompt: { text: TEXT, files: [{ uri: "file:///a" }], agents: [{ name: "a" }] } }),
  "app 2.5.1": ({ providerID, id }: ModelRef) => ({ prompt: { text: TEXT, ...EMPTY, skills: [] }, metadata: { displayText: TEXT, comments: [], attachments: [], agent: "build", model: { modelID: id, providerID } } }),
  "app 2.6.6": ({ providerID, id }: ModelRef) => ({ prompt: { text: TEXT }, metadata: { agent: "build", model: { providerID, modelID: id } } }),
  "app 2.5.1's command": () => ({ prompt: { text: TEXT, ...EMPTY, skills: [] } }),
  "app 2.6.6's command": () => ({ prompt: { text: TEXT } }),
  run: () => ({ prompt: { text: TEXT, files: [] } }),
};
const CLIENT = "@opencode/ai/providers/anthropic-compatible";

/** What OpenCode keeps for the plugin beside its sessions, in a file so that the next run finds it. */
const [entry, storage, scenario = "one", given] = process.argv.slice(2) as [string, string, string?, string?];

function stored(): Record<string, unknown> {
  return existsSync(storage) ? (JSON.parse(readFileSync(storage, "utf8")) as Record<string, unknown>) : {};
}

function store(change: Record<string, unknown>): void {
  writeFileSync(storage, JSON.stringify({ ...stored(), ...change }));
}

/** OpenCode loads a plugin's file anew whenever it changed, its module variables starting over. */
async function loaded(generation = 0): Promise<Entry["default"]> {
  return ((await import(`${pathToFileURL(entry).href}?generation=${generation}`)) as Entry).default;
}

/** One project folder of an OpenCode whose user has providers of their own, each with the model `m`. */
class Folder {
  /**
   * Once every plugin is loaded, OpenCode lays the configured providers over what plugins listed until then, and runs
   * later transforms after them.
   */
  readonly #earlyTransforms = new Set<(editor: unknown) => void>();
  readonly #laterTransforms = new Set<(editor: unknown) => void>();
  readonly #configuredProviders: string[];
  #isLoaded = false;
  readonly #hooks = new Set<{ name: string; run: Hook; providerID?: string }>();
  readonly #listeners = new Set<Listener>();
  #registry = new Map<string, Listed>();
  #answers: { type: "assistant"; model: ModelRef; agent?: string; error?: { message: string } }[] = [];
  #session: { id: string; model?: ModelRef; agent?: string } = { id: SESSION };
  /** The sessions before this one, the newest first: the model each has, and whether that ever answered in it. */
  before: { id: string; model: ModelRef; answered: boolean }[] = [];
  /** OpenCode builds its whole model list anew for each transform registered or disposed, and runs those that stay. */
  readonly #modelTransforms = new Set<(editor: unknown) => void>();
  #configured: ModelRef | undefined;
  modelBuilds = 0;
  /** What the request for the last session's title came to, which holds its first message. */
  title = "";
  /** The model last used, and those OpenCode's agents name. */
  lastUsed: ModelRef | undefined;
  agents: { id: string; mode: string; model?: ModelRef }[] = [{ id: "build", mode: "primary" }];
  /** Whether the user connected an account to OpenCode's own provider, or configured a key of theirs for it. */
  account: Case["account"];
  sessionsFail = false;
  /** Whether OpenCode never answers which sessions there are. */
  sessionsHang = false;
  #freeIsDenied = false;
  unload: Unload = async () => undefined;

  constructor(configuredProviders: string[]) {
    this.#configuredProviders = configuredProviders;
  }

  /** Loads `plugin` into a folder, and beside it others that take `othersMilliseconds`. */
  static async of(plugin: Entry["default"], configuredProviders = [OWN.providerID], othersMilliseconds = 0): Promise<Folder> {
    const folder = new Folder(configuredProviders);
    folder.#rebuilt();
    folder.unload = await plugin.setup(folder.#context());
    if (othersMilliseconds > 0) await new Promise((resolve) => setTimeout(resolve, othersMilliseconds));
    folder.#isLoaded = true;
    folder.#rebuilt();
    folder.#told("plugin.updated", {});
    return folder;
  }

  /** The model OpenCode's configuration names, which it reads again when the user changes it. */
  get configured(): ModelRef | undefined {
    return this.#configured;
  }

  set configured(model: ModelRef | undefined) {
    this.#configured = model;
    this.#modelsBuilt();
  }

  /** The models of this loader's provider that are listed now. */
  get ours(): string[] {
    return this.modelsOf(OURS.providerID);
  }

  modelsOf(providerID: string): string[] {
    return [...(this.#registry.get(providerID)?.models.keys() ?? [])];
  }

  /** What OpenCode shows for each model of the provider, by its id. */
  namesOf(providerID: string): Record<string, string | undefined> {
    return Object.fromEntries([...(this.#registry.get(providerID)?.models ?? [])].map(([id, { name }]) => [id, name]));
  }

  /**
   * Asks the session's `model`, or for none the one OpenCode picks: the configured one, the one last used, or else any
   * it lists. Answers which provider was asked, after how long, and what it said.
   */
  async asked(model?: ModelRef): Promise<{ milliseconds: number; provider: string; outcome: string }> {
    this.#session = { id: SESSION, ...(model === undefined ? {} : { model }) };
    const askedAt = Date.now();
    for (const hook of this.#hooksOf("prompt")) await hook.run({ sessionID: SESSION, prompt: { text: "hi" } });
    const chosen = model ?? [this.configured, this.lastUsed].find((each) => each !== undefined && this.#lists(each)) ?? OWN;
    const answer = this.#lists(chosen) ? await this.requested(chosen) : "not listed";
    return { milliseconds: Date.now() - askedAt, provider: chosen.providerID, outcome: answer };
  }

  /** Has OpenCode's own provider switched off, which its terminal may have listed a moment before. */
  denyFree(): void {
    this.#freeIsDenied = true;
    this.#rebuilt();
  }

  /** Begins a session that has no answer yet. */
  begun(): this {
    this.#answers = [];
    return this;
  }

  /** Sends a session's first prompt as the program `by` does, naming `taken` or, for none, having OpenCode pick. */
  async askedBy(by: Case["by"], taken?: ModelRef): Promise<{ provider: string; outcome: string }> {
    this.#session = { id: SESSION, ...(taken === undefined ? {} : { model: taken }) };
    for (const hook of this.#hooksOf("prompt")) await hook.run({ sessionID: SESSION, ...SHAPES[by](taken ?? FREE) });
    const model = this.#picked;
    const outcome = this.#lists(model) ? await this.requested(model) : "not listed";
    this.title = this.#lists(model) ? await this.requested(model, "title") : "not listed";
    this.#answers.push({ type: "assistant", model, ...(outcome === "sent" || outcome.startsWith("served") ? {} : { error: { message: outcome } }) });
    return { provider: model.providerID, outcome };
  }

  /** What OpenCode runs the session on: its model, or else the configured one, the newest session's, or the first it lists. */
  get #picked(): ModelRef {
    return this.#session.model ?? [this.agents[0]?.model, this.configured, this.before[0]?.model, this.lastUsed].find((each) => each !== undefined && this.#lists(each)) ?? FREE;
  }

  get model(): ModelRef | undefined {
    return this.#session.model;
  }

  /** Sets the session's model as a program or a command does, which OpenCode tells with the one before. */
  switched(model: ModelRef, isToldLate = false): () => void {
    const previous = this.#session.model;
    if (previous?.providerID === model.providerID && previous.id === model.id) return () => undefined;
    this.#session = { ...this.#session, model };
    const created = Date.now();
    const tell = (): void => this.#told("session.model.selected", { sessionID: this.#session.id, model, ...(previous === undefined ? {} : { previous }) }, created);
    if (!isToldLate) tell();
    return isToldLate ? tell : () => undefined;
  }

  /** Sends a prompt into the session as it is, by the terminal. */
  async sent(): Promise<{ provider: string; outcome: string }> {
    for (const hook of this.#hooksOf("prompt")) await hook.run({ sessionID: this.#session.id, ...SHAPES.terminal() });
    const model = this.#picked;
    const outcome = this.#lists(model) ? await this.requested(model) : "not listed";
    this.#answers.push({ type: "assistant", model, agent: this.#session.agent, ...(outcome === "sent" || outcome.startsWith("served") ? {} : { error: { message: outcome } }) });
    return { provider: model.providerID, outcome };
  }

  /** Has the session answered by `model` before this server ran, or, for none, compacted, so that OpenCode tells no answer. */
  told(model?: ModelRef): void {
    this.#answers = model === undefined ? [] : [{ type: "assistant", model, agent: this.#session.agent }];
  }

  /** Has the session go on with another agent, as the terminal does with the next prompt. */
  switchedAgent(agent: string): void {
    this.#session = { ...this.#session, agent };
  }

  /** Begins another session, the one before it staying as the newest. */
  another(id: string, model?: ModelRef): void {
    const answered = this.#answers.some(({ error }) => error === undefined);
    if (this.#session.model !== undefined) this.before.unshift({ id: this.#session.id, model: this.#session.model, answered });
    this.#answers = [];
    this.#session = { id, ...(model === undefined ? {} : { model, agent: "build" }) };
  }

  /** Sends a request for `model`, as a turn OpenCode takes up by itself does, with no prompt before it. */
  async requested(model: ModelRef, kind = "primary"): Promise<string> {
    const headers = { "content-type": "application/json", "x-api-key": "placeholder" };
    const body = JSON.stringify({ model: model.id, max_tokens: 1, messages: [{ role: "user", content: "hi" }] });
    const { baseURL } = this.#registry.get(model.providerID)!.provider.settings!;
    const request = new Request(`${baseURL}/messages`, { method: "POST", headers, body });
    const event: Record<string, unknown> = { sessionID: this.#session.id, agent: "build", kind, model, request };
    for (const hook of [...this.#hooksOf("http.request", model.providerID), ...this.#hooksOf("http.request")]) await hook.run(event);
    if (event.response === undefined) return "sent";
    const said = (await (event.response as Response).json()) as { error?: { message: string }; content?: { text: string }[] };
    return said.error?.message ?? said.content!.map(({ text }) => text).join("");
  }

  interrupted(): void {
    this.#told("session.execution.interrupted", { sessionID: SESSION });
  }

  #told(type: string, data: { sessionID?: string; model?: ModelRef; previous?: ModelRef }, created = Date.now()): void {
    for (const listener of this.#listeners) listener({ type, created, data });
  }

  #lists(model: ModelRef): boolean {
    return this.#registry.get(model.providerID)?.models.has(model.id) ?? false;
  }

  #hooksOf(name: string, providerID?: string): { run: Hook }[] {
    return [...this.#hooks].filter((hook) => hook.name === name && hook.providerID === providerID);
  }

  #rebuilt(): void {
    const registry = new Map<string, Listed>();
    const add = ({ info, models }: { info: ProviderInfo; models: { id: string; name?: string }[] }): void => void registry.set(info.id, { provider: info, models: new Map(models.map((model) => [model.id, model])) });
    add({ info: { id: FREE.providerID, package: CLIENT, activation: "enabled", settings: { baseURL: "https://free.invalid/v1" } }, models: [FREE, ANOTHER_FREE] });
    const editor = { add, get: (id: string) => registry.get(id), list: () => [...registry.values()] };
    for (const transform of this.#earlyTransforms) transform(editor);
    if (this.#isLoaded && this.account === "configured") add({ info: { ...registry.get(FREE.providerID)!.provider, settings: { ...registry.get(FREE.providerID)!.provider.settings, apiKey: "of-the-user" } }, models: [FREE] });
    for (const id of this.#isLoaded ? this.#configuredProviders : []) {
      const models = [...(registry.get(id)?.models.values() ?? []), OWN];
      add({ info: { id, package: CLIENT, settings: { baseURL: `https://${id}.of-the-user.invalid/v1` } }, models });
    }
    if (this.#isLoaded && this.#freeIsDenied) registry.delete(FREE.providerID);
    for (const transform of this.#laterTransforms) transform(editor);
    this.#registry = registry;
  }

  #modelsBuilt(): void {
    this.modelBuilds += 1;
    const configured = this.#configured === undefined ? undefined : { providerID: this.#configured.providerID, modelID: this.#configured.id };
    for (const transform of this.#modelTransforms) transform({ default: { get: () => configured } });
  }

  #context(): unknown {
    const registered = <Item,>(items: Set<Item>, item: Item) => {
      items.add(item);
      return { dispose: async () => void items.delete(item) };
    };
    return {
      provider: {
        transform: async (transform: (editor: unknown) => void) => {
          const { dispose } = registered(this.#isLoaded ? this.#laterTransforms : this.#earlyTransforms, transform);
          this.#rebuilt();
          return { dispose: async () => dispose().then(() => this.#rebuilt()) };
        },
        reload: async () => this.#rebuilt(),
      },
      model: {
        list: async () => ({ data: [...this.#registry.values()].flatMap(({ provider, models }) => [...models.keys()].map((id) => ({ providerID: provider.id, id }))) }),
        transform: async (transform: (editor: unknown) => void) => {
          const { dispose } = registered(this.#modelTransforms, transform);
          this.#modelsBuilt();
          return { dispose: async () => dispose().then(() => this.#modelsBuilt()) };
        },
      },
      plugin: { list: async () => ({ data: this.#isLoaded ? [{ id: "opencode-loader" }] : [] }) },
      storage: {
        get: async (key: string) => stored()[key],
        set: async (key: string, value: unknown) => store({ [key]: value }),
        remove: async (key: string) => store({ [key]: undefined }),
      },
      integration: { connection: { active: async (id: string) => (this.account === "connected" && id === FREE.providerID ? { type: "env", name: "KEY" } : undefined) } },
      agent: { list: async () => ({ data: this.agents }) },
      session: {
        get: async () => this.#session,
        switchModel: async ({ model }: { model: ModelRef }) => this.switched(model),
        context: async ({ sessionID }: { sessionID: string }) => {
          if (sessionID === "ses_before") return [{ type: "assistant", model: this.lastUsed }];
          const before = this.before.find(({ id }) => id === sessionID);
          if (before === undefined) return this.#answers;
          return [{ type: "assistant", model: before.model, ...(before.answered ? {} : { error: { message: "refused" } }) }];
        },
        list: async () => {
          if (this.sessionsFail) throw new Error("no sessions are told");
          if (this.sessionsHang) await new Promise(() => {});
          const used = this.lastUsed === undefined ? [] : [{ id: "ses_before", model: this.lastUsed, time: { updated: 0 } }];
          const before = this.before.map(({ id, model }, nth) => ({ id, model, time: { updated: this.before.length - nth } }));
          return { data: [{ ...this.#session, time: { updated: this.before.length + 1 } }, ...before, ...used] };
        },
        hook: async (name: string, run: Hook, options?: { providerID: string }) => registered(this.#hooks, { name, run, ...options }),
      },
      event: { subscribe: ({ types, signal }: { types: string[]; signal: AbortSignal }) => this.#events(types, signal) },
    };
  }

  async *#events(types: string[], signal: AbortSignal): AsyncGenerator<Parameters<Listener>[0]> {
    const waiting: Parameters<Listener>[0][] = [];
    let wake = (): void => undefined;
    const listener: Listener = (event) => {
      if (types.includes(event.type)) waiting.push(event);
      wake();
    };
    this.#listeners.add(listener);
    signal.addEventListener("abort", () => wake(), { once: true });
    while (!signal.aborted) {
      const event = waiting.shift();
      if (event !== undefined) yield event;
      else await new Promise<void>((resolve) => (wake = resolve));
    }
    this.#listeners.delete(listener);
  }
}

/** What a host replaced for the test counted of itself. */
function countedHosts(): { starts: number; stops: number; stopRequests?: number; judged?: number } {
  return (globalThis as { countedHosts?: ReturnType<typeof countedHosts> }).countedHosts!;
}

/** Has each answer that `HOST_WHOSE_ANSWERS_ARE_HELD` begins from now on wait in the list this answers, for its end to be called. */
function heldAnswers(): (() => void)[] {
  const answers: (() => void)[] = [];
  (globalThis as { heldAnswers?: (() => void)[] }).heldAnswers = answers;
  return answers;
}

function answersAtOnce(): void {
  delete (globalThis as { heldAnswers?: (() => void)[] }).heldAnswers;
}

function release(answers: (() => void)[], count = answers.length): void {
  for (const end of answers.splice(0, count)) end();
}

/** What the entry's loads share: the host they hold, whether its front door was asked for and it is to be swapped, and what new requests wait for. */
function sharedByEntry(): { held?: { isOutdated?: boolean; setup?: object; gate?: object; folders: Set<{ settled: boolean }> } } {
  const name = Object.getOwnPropertySymbols(globalThis).find(({ description }) => description?.startsWith("spisor in-process "))!;
  return (globalThis as unknown as Record<symbol, ReturnType<typeof sharedByEntry>>)[name]!;
}

/** When the entry said each time that it holds new requests back. */
const heldBackAt: number[] = [];
let toldHold = (): void => undefined;
const write = process.stderr.write.bind(process.stderr) as (text: string) => boolean;
process.stderr.write = ((text: string) => {
  if (text.includes("holds new requests back")) {
    heldBackAt.push(Date.now());
    toldHold();
  }
  return write(text);
}) as typeof process.stderr.write;

/** Comes as the entry begins to hold new requests back, before the timer that ends the hold can. */
function nextHold(): Promise<void> {
  return new Promise((resolve) => (toldHold = resolve));
}

/** Asks for answers of which the last always runs until new requests are held back for the `nth` time. */
async function overlappedUntilHeldBack(folder: Folder, answers: (() => void)[], nth: number): Promise<Promise<string>[]> {
  const asked: Promise<string>[] = [];
  while (heldBackAt.length < nth) {
    const running = answers.length;
    asked.push(folder.requested(OURS));
    await until(() => answers.length > running || heldBackAt.length >= nth);
    if (heldBackAt.length < nth) release(answers, running);
    await pause(10);
  }
  return asked;
}

/** Has the replaced keeper, which looks for the file, say that a provider serves that did not. */
function providerCame(): void {
  writeFileSync(given!, "");
}

function pause(milliseconds: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, milliseconds));
}

/** Writes the models the user picked in OpenCode's terminal as that keeps them. */
function pick(models: readonly Named[], before: boolean): void {
  const directory = join(process.env.XDG_STATE_HOME!, "opencode");
  mkdirSync(directory, { recursive: true });
  writeFileSync(join(directory, "model.json"), JSON.stringify({ recent: models.map((name) => ({ providerID: NAMED[name].providerID, modelID: NAMED[name].id })) }));
  if (before) utimesSync(join(directory, "model.json"), new Date(0), new Date(0));
}

/** Runs `scenario` in a process that nothing it waits for has to keep alive, as OpenCode's server is one. */
async function whileAlive<Answer>(scenario: () => Promise<Answer>): Promise<Answer> {
  const alive = setInterval(() => undefined, 1000);
  try {
    return await scenario();
  } finally {
    clearInterval(alive);
  }
}

async function until(condition: () => boolean): Promise<void> {
  while (!condition()) await new Promise((resolve) => setTimeout(resolve, 1));
}

/** Lets everything that is due run. */
function turn(): Promise<void> {
  return new Promise((resolve) => setImmediate(resolve));
}

async function timed<Answer>(work: () => Promise<Answer>): Promise<{ answer: Answer; milliseconds: number }> {
  const startedAt = Date.now();
  const answer = await work();
  return { answer, milliseconds: Date.now() - startedAt };
}

const scenarios: Record<string, () => Promise<object>> = {
  /** One folder: what its setup listed and how long it took, and what prompts to each provider came to. */
  async one() {
    const { answer: folder, milliseconds: setup } = await timed(async () => Folder.of(await loaded()));
    const listedAtOnce = folder.ours;
    const own = await folder.asked(OWN);
    const typo = await folder.asked({ providerID: OWN.providerID, id: "misspelt" });
    const foreign = await folder.asked({ providerID: "gone", id: "x" });
    const ours = await folder.asked(OURS);
    return { setup, listedAtOnce, own, typo, foreign, ours };
  },
  /** Prompts that name no model, where the configured, the last used or an agent's model is this loader's. */
  async unnamed() {
    const of = async (set: (folder: Folder) => void): Promise<string> => {
      const folder = await Folder.of(await loaded());
      set(folder);
      const { provider } = await folder.asked();
      await folder.unload();
      return provider;
    };
    const configured = await of((folder) => (folder.configured = OURS));
    const lastUsed = await of((folder) => (folder.lastUsed = OURS));
    const ownBeforeLastUsed = await of((folder) => Object.assign(folder, { configured: OWN, lastUsed: OURS }));
    return { configured, lastUsed, ownBeforeLastUsed };
  },
  /** The cases `given`, each in a folder that was just loaded, in one server. */
  async cases() {
    const cases = JSON.parse(given!) as Case[];
    const keepsHost = cases.some(({ isLate }) => isLate) ? await Folder.of(await loaded()) : undefined;
    const answers = [];
    const modelOf = (name?: Named): ModelRef | undefined => (name === undefined ? undefined : NAMED[name]);
    for (const { by, takes, configured, lastUsed, picked = [], pickedBefore = false, account, ofAgent, isLate = false } of cases) {
      pick(picked, pickedBefore);
      const folder = Object.assign(await Folder.of(await loaded()), { configured: modelOf(configured), lastUsed: modelOf(lastUsed), account, ...(ofAgent === undefined ? {} : { agents: [{ id: "build", mode: "primary", model: modelOf(ofAgent) }] }) });
      if (isLate) await until(() => [...sharedByEntry().held!.folders].every(({ settled }) => settled));
      const { answer, milliseconds } = await timed(() => folder.askedBy(by, modelOf(takes)));
      answers.push({ ...answer, title: folder.title, milliseconds });
      await folder.unload();
    }
    await keepsHost?.unload();
    return { answers };
  },
  /** The first prompts of sessions whose model the terminal took, each after the user configured another, and how often OpenCode built its model list for each. */
  async configuredWhileRunning() {
    const folder = await Folder.of(await loaded());
    const wentTo = [];
    const builds = [];
    for (const configured of [OWN, OURS, OWN, undefined]) {
      folder.configured = configured;
      const built = folder.modelBuilds;
      wentTo.push((await folder.begun().askedBy("terminal", FREE)).provider);
      builds.push(folder.modelBuilds - built);
    }
    return { wentTo, builds };
  },
  /** A model of ours that is configured by its provider and id: what is listed before a prompt asks for it, and who answers. */
  async configuredInFull() {
    const full = { providerID: OURS.providerID, id: `test-provider:${OURS.id}` };
    const folder = await Folder.of(await loaded());
    folder.configured = full;
    await until(() => folder.ours.includes(OURS.id));
    return { listed: folder.namesOf(OURS.providerID), answer: await folder.asked(full) };
  },
  /** What the front door is told of the session a request belongs to. */
  async whose() {
    const folder = await Folder.of(await loaded());
    await until(() => folder.ours.includes(OURS.id));
    return { outcome: (await folder.asked(OURS)).outcome };
  },
  /** One session's prompts whose model nobody chose: at first, at once after, later, and once the user picked it. */
  async sentAgain() {
    pick([], true);
    const folder = await Folder.of(await loaded());
    const first = await folder.askedBy("terminal", FREE);
    const atOnce = await folder.askedBy("terminal", FREE);
    await pause(Number(given));
    const later = await folder.askedBy("terminal", FREE);
    pick(["free"], false);
    return { outcomes: [first, atOnce, later, await folder.askedBy("terminal", FREE)].map(({ outcome }) => outcome) };
  },
  /** An empty Enter after a prompt that was moved: the terminal sets the free model again, and the next prompt comes. */
  async enteredTwice() {
    const folder = Object.assign(await Folder.of(await loaded()), { configured: OWN });
    const first = await folder.askedBy("terminal", FREE);
    await pause(Number(given));
    return { wentTo: [first, await folder.askedBy("terminal", FREE)].map(({ provider }) => provider) };
  },
  /** A prompt to a free model the terminal took and one to the user's, in an OpenCode that `given` does to its sessions. */
  async unjudged() {
    const folder = Object.assign(await Folder.of(await loaded()), { [given!]: true });
    const free = await folder.askedBy("app 2.6.6", FREE);
    const { title } = folder;
    const own = await folder.begun().askedBy("app 2.6.6", OWN);
    return { free: { ...free, title }, own };
  },
  /** `run` without a model after a terminal session was refused, which is the newest OpenCode has: `given` is what an older one used. */
  async afterRefused() {
    const used = { own: OWN, ours: OURS, nothing: undefined }[given as "own" | "ours" | "nothing"];
    const folder = Object.assign(await Folder.of(await loaded()), { lastUsed: used });
    const refused = await folder.askedBy("terminal", FREE);
    folder.another("ses_run");
    return { refused, run: await folder.sent() };
  },
  /** The same in a server that started since, which finds the refused session. */
  async afterRefusedBefore() {
    const folder = Object.assign(await Folder.of(await loaded()), { before: [{ id: "ses_refused", model: FREE, answered: false }] });
    folder.another("ses_run");
    return { run: await folder.sent() };
  },
  /** A command of the user's with the model `given`, as a session's first prompt and after an answer of ours. */
  async command() {
    const model = NAMED[given as Named];
    const folder = Object.assign(await Folder.of(await loaded()), { configured: OURS });
    folder.another("ses_first", OURS);
    folder.switched(model);
    await turn();
    const first = await folder.sent();
    folder.another("ses_later", OURS);
    await folder.sent();
    folder.switched(model);
    await turn();
    return { wentTo: [first, await folder.sent()].map(({ provider, outcome }) => [provider, outcome]) };
  },
  /** Another agent in a session that the user's model answered, for which the terminal takes a free one: just after the server started, and later. */
  async agentChanged() {
    const folder = await Folder.of(await loaded());
    folder.agents = [{ id: "build", mode: "primary" }, { id: "plan", mode: "primary" }];
    const wentTo = [];
    for (const isAnsweredHere of [false, true]) {
      folder.another(`ses_${isAnsweredHere}`, OWN);
      if (isAnsweredHere) await folder.sent();
      else folder.told(OWN);
      folder.switchedAgent("plan");
      folder.switched(FREE);
      await turn();
      wentTo.push((await folder.sent()).provider);
    }
    return { wentTo };
  },
  /** The same with the user's model gone: the prompt is sent twice, the switch being told late or in time, then after a pick. */
  async agentChangedSentAgain() {
    const outcomes = [];
    for (const isToldLate of [false, true]) {
      const folder = await Folder.of(await loaded(), []);
      pick([], true);
      folder.another(`ses_${isToldLate}`, OWN);
      folder.told(OWN);
      folder.switchedAgent("plan");
      const tell = folder.switched(FREE, isToldLate);
      await turn();
      const first = await folder.sent();
      tell();
      await turn();
      const second = await folder.sent();
      pick(["free"], false);
      outcomes.push([first, second, await folder.sent()].map(({ outcome }) => outcome));
      await folder.unload();
    }
    return { outcomes };
  },
  /** A free model the user picked, in a session that is compacted, ours being configured. */
  async compacted() {
    const folder = Object.assign(await Folder.of(await loaded()), { configured: OURS });
    pick(["free"], false);
    folder.another("ses_compacted", FREE);
    const before = await folder.sent();
    pick([], true);
    folder.told();
    return { wentTo: [before, await folder.sent()].map(({ provider }) => provider) };
  },
  /** A session without a model whose prompt comes while the front door is switched off, which OpenCode runs as it does alone. */
  async switchedOff() {
    const folder = await Folder.of(await loaded());
    folder.another("ses_run");
    const { outcome } = await folder.sent();
    return { outcome, model: folder.model };
  },
  /** A turn on a free model with no prompt before it: in a session it answered in, and in one it never did. */
  async unasked() {
    const folder = await Folder.of(await loaded());
    folder.another("ses_answered", FREE);
    pick(["free"], false);
    await folder.sent();
    const answered = await folder.requested(FREE);
    folder.another("ses_new", FREE);
    return { answered, never: await folder.requested(FREE) };
  },
  /** A free model the terminal listed before OpenCode's own provider was switched off. */
  async denied() {
    const folder = Object.assign(await Folder.of(await loaded()), { configured: OWN });
    folder.denyFree();
    return { ...(await folder.askedBy("terminal", FREE)) };
  },
  /** Two folders at once, then a reload of one, all unloaded, and a folder loaded while the host of another still stops. */
  async folders() {
    const outcomes: string[] = [];
    const opened = async (generation: number): Promise<Folder> => {
      const folder = await Folder.of(await loaded(generation));
      outcomes.push((await folder.asked(OURS)).outcome);
      return folder;
    };
    const [left, right] = await Promise.all([opened(0), opened(0)]);
    await left.unload();
    const back = await opened(1);
    await right.unload();
    await back.unload();
    const stopping = await opened(1);
    const stopped = stopping.unload();
    await until(() => countedHosts().stopRequests === 2);
    const last = await opened(2);
    await stopped;
    await last.unload();
    return { outcomes };
  },
  /** Folders loaded and unloaded again before their host is up, and one that stays. */
  async quick() {
    for (const generation of [0, 1, 2]) await (await Folder.of(await loaded(generation))).unload();
    const stays = await Folder.of(await loaded(3));
    return { outcome: (await stays.asked(OURS)).outcome };
  },
  /** Two folders whose host is asked for a swap with no answer running, and with one that ends only after another folder was answered. */
  async swapped() {
    const [left, right] = await Promise.all([Folder.of(await loaded()), Folder.of(await loaded())]);
    const [first] = (await Promise.all([left.asked(OURS), right.asked(OURS)])).map(({ outcome }) => outcome);
    providerCame();
    await until(() => countedHosts().starts === 2);
    const atOnce = [await left.requested(OURS), await right.requested(OURS)];
    const answers = heldAnswers();
    const running = left.requested(OURS);
    await until(() => answers.length === 1);
    answersAtOnce();
    providerCame();
    await until(() => sharedByEntry().held!.isOutdated === true);
    const meanwhile = await right.requested(OURS);
    const startsWhileRunning = countedHosts().starts;
    release(answers);
    const ran = await running;
    await until(() => countedHosts().starts === 3);
    const after = await right.requested(OURS);
    await Promise.all([left.unload(), right.unload()]);
    return { first, atOnce, meanwhile, startsWhileRunning, ran, after };
  },
  /** Answers of which one always runs while a swap is due, and one asked for once new requests are held back. */
  async overlapping() {
    const folder = await Folder.of(await loaded());
    await folder.asked(OURS);
    const answers = heldAnswers();
    const running = folder.requested(OURS);
    await until(() => answers.length === 1);
    providerCame();
    const overlapped = await overlappedUntilHeldBack(folder, answers, 1);
    const heldBack = folder.requested(OURS);
    answersAtOnce();
    release(answers);
    const outcomes = await Promise.all([running, ...overlapped]);
    const report = { first: outcomes[0], outcomes: [...new Set(outcomes)], heldBack: await heldBack, after: await folder.requested(OURS) };
    await folder.unload();
    return report;
  },
  /** An answer longer than the hold, one asked for as the hold begins, and others after it for longer than the next would take to come. */
  async long() {
    const folder = await Folder.of(await loaded());
    await folder.asked(OURS);
    const answers = heldAnswers();
    const long = folder.requested(OURS);
    await until(() => answers.length === 1);
    answersAtOnce();
    const hold = nextHold();
    providerCame();
    await hold;
    const heldBack = await timed(() => folder.requested(OURS));
    const later: string[] = [];
    for (let nth = 0; nth < 5; nth++) {
      await pause(200);
      later.push(await folder.requested(OURS));
    }
    const holds = heldBackAt.length;
    release(answers);
    const outcome = await long;
    await until(() => countedHosts().starts === 2);
    const after = await folder.requested(OURS);
    await folder.unload();
    return { long: outcome, heldBack, later, holds, after };
  },
  /** Answers of which one always runs, also through each hold but the third, and when each hold began. */
  async agents() {
    const folder = await Folder.of(await loaded());
    await folder.asked(OURS);
    const answers = heldAnswers();
    const asked = [folder.requested(OURS)];
    await until(() => answers.length === 1);
    providerCame();
    for (const hold of [1, 2]) {
      asked.push(...(await overlappedUntilHeldBack(folder, answers, hold)));
      await until(() => sharedByEntry().held!.gate === undefined);
    }
    asked.push(...(await overlappedUntilHeldBack(folder, answers, 3)));
    const startsBefore = countedHosts().starts;
    answersAtOnce();
    release(answers);
    const outcomes = [...new Set(await Promise.all(asked))];
    await until(() => countedHosts().starts === 2);
    const after = await folder.requested(OURS);
    await folder.unload();
    return { outcomes, startsBefore, after, heldBackAt };
  },
  /** A request that waits for a model as the host is swapped. */
  async waitingAtSwap() {
    const folder = await Folder.of(await loaded());
    const waited = folder.asked(OURS);
    await until(() => sharedByEntry().held!.setup !== undefined);
    await turn();
    providerCame();
    return { ...(await waited) };
  },
  /** A request that the host judges as it is swapped. */
  async judgedAtSwap() {
    const folder = await Folder.of(await loaded());
    const waited = folder.asked(OURS);
    await until(() => (countedHosts()?.judged ?? 0) > 0);
    providerCame();
    return { ...(await waited) };
  },
  /** A folder whose front door has not set up as the host is swapped. */
  async stuckAtSwap() {
    const folder = await Folder.of(await loaded());
    await until(() => sharedByEntry().held!.setup !== undefined);
    const { held } = sharedByEntry();
    providerCame();
    await until(() => held!.isOutdated === true);
    const first = await folder.asked(OURS);
    await pause(4000);
    const later = (await folder.asked(OURS)).outcome;
    const looks: string[] = (globalThis as { modelLooks?: string[] }).modelLooks ?? [];
    looks.length = 0;
    folder.configured = OWN;
    await pause(100);
    return { ...first, later, looks };
  },
  /** A prompt whose host ended by itself once it was up. */
  async endedByItself() {
    const folder = await Folder.of(await loaded());
    await until(() => countedHosts()?.starts === 1);
    await pause(4000);
    return { ...(await folder.asked(OURS)) };
  },
  /**
   * A prompt while what an older version of the entry shares in this process has a host. One that `leaves` lets go of it
   * once that was seen, and its host has stopped once it was asked for again after that.
   */
  async updated() {
    const looks = { atHeld: 0, atLeaving: 0 };
    let isStopped = false;
    const older = {
      get held(): object | undefined {
        looks.atHeld += 1;
        return looks.atHeld > 1 && given === "leaves" ? undefined : {};
      },
      get stopped(): Promise<void> {
        if (looks.atHeld > 1 && given === "leaves") looks.atLeaving += 1;
        isStopped = looks.atLeaving > 1;
        return isStopped ? Promise.resolve() : new Promise(() => {});
      },
    };
    (globalThis as Record<symbol, unknown>)[Symbol.for("spisor in-process opencode-loader 0")] = older;
    return { ...(await (await Folder.of(await loaded())).asked(OURS)), isStopped };
  },
  /** A folder that goes while a start is under way that is then refused. */
  async goneBeforeRefusal() {
    const folder = await Folder.of(await loaded());
    await until(() => countedHosts()?.starts === 1);
    await folder.unload();
    const lastOfKeeper = (): string | undefined => readFileSync(`${given!}.log`, "utf8").trim().split("\n").at(-1);
    for (const latest = Date.now() + 60000; lastOfKeeper() !== "closed" && Date.now() < latest; ) await pause(20);
    return { keeper: lastOfKeeper() };
  },
  /** A prompt, and another once a refused start may be tried again. */
  async askedTwice() {
    const folder = await Folder.of(await loaded());
    const first = (await folder.asked(OURS)).outcome;
    await pause(4000);
    return { first, second: (await folder.asked(OURS)).outcome };
  },
  /** A prompt while the keeper is not ready, and another once it was and had the host swapped. */
  async askedOnceReady() {
    const folder = await Folder.of(await loaded());
    const first = (await folder.asked(OURS)).outcome;
    writeFileSync(`${given!}.ready`, "");
    await until(() => countedHosts().starts === 2);
    return { first, second: (await folder.asked(OURS)).outcome };
  },
  /** A folder that goes during a hold, and what then still keeps the process alive. */
  async heldAtUnload() {
    const timers = (): number => process.getActiveResourcesInfo().filter((resource) => resource === "Timeout").length;
    const before = timers();
    const folder = await Folder.of(await loaded());
    await folder.asked(OURS);
    const answers = heldAnswers();
    const running = folder.requested(OURS);
    await until(() => answers.length === 1);
    providerCame();
    await until(() => heldBackAt.length === 1);
    await folder.unload();
    release(answers);
    await running;
    for (const latest = Date.now() + 30000; timers() > before && Date.now() < latest; ) await turn();
    return { timers: timers() - before };
  },
  /** A folder whose keeper ends by itself, then unloads. */
  async kept() {
    const folder = await Folder.of(await loaded());
    const first = (await folder.asked(OURS)).outcome;
    writeFileSync(`${given!}.end`, "");
    await until(() => countedHosts().starts === 2);
    const after = await folder.requested(OURS);
    await folder.unload();
    await pause(500);
    return { first, after };
  },
  /** A request that waits for the host while its folder unloads. */
  async waiting() {
    const folder = await Folder.of(await loaded());
    const waited = folder.asked(OURS);
    await turn();
    const { milliseconds } = await timed(() => folder.unload());
    return { waited: (await waited).outcome, milliseconds };
  },
  /**
   * Requests whose Session OpenCode interrupts at a point of their wait for a host that comes only when told to: long
   * before, after their folder unloaded, and at each time the entry looks at what is offered until they are answered.
   */
  async interrupted() {
    const gate = globalThis as { released?: Promise<void>; looked?: () => void };
    const cut = async (at: (folder: Folder, release: () => void) => Promise<void> | void): Promise<string> => {
      let release = (): void => undefined;
      gate.released = new Promise((resolve) => (release = resolve));
      const folder = await Folder.of(await loaded());
      const waiting = folder.asked(OURS);
      await turn();
      await at(folder, release);
      release();
      const { outcome } = await waiting;
      gate.looked = undefined;
      await folder.unload();
      return outcome;
    };
    const before = await cut(async (folder) => {
      folder.interrupted();
      await turn();
    });
    const unloaded = await cut(async (folder) => {
      await folder.unload();
      folder.interrupted();
      await turn();
    });
    const meanwhile: string[] = [];
    for (let nth = 1, isCut = true; isCut; nth++) {
      isCut = false;
      let looks = 0;
      const outcome = await cut((folder) => {
        gate.looked = () => {
          looks += 1;
          if (looks !== nth) return;
          isCut = true;
          folder.interrupted();
        };
      });
      if (isCut) meanwhile.push(outcome);
    }
    return { before, unloaded, meanwhile };
  },
  /** One folder whose prompts to this loader come far enough apart that each finds another start. */
  async again() {
    const folder = await Folder.of(await loaded());
    const outcomes = [];
    for (let nth = 0; nth < Number(given); nth++) {
      const own = await folder.asked(OWN);
      const ours = await folder.asked(OURS);
      outcomes.push({ own: own.milliseconds, ...ours });
      await new Promise((resolve) => setTimeout(resolve, 2100));
    }
    return { outcomes };
  },
  /** A model that was kept and that no provider offers any more. */
  async gone() {
    const folder = await Folder.of(await loaded());
    const listedAtOnce = folder.ours;
    const { milliseconds, outcome } = await folder.asked({ providerID: OURS.providerID, id: given! });
    await new Promise((resolve) => setTimeout(resolve, 200));
    return { listedAtOnce, milliseconds, outcome };
  },
  /** A request for a model nobody offers, whose folder unloads while it waits. */
  async unloading() {
    const folder = await Folder.of(await loaded());
    await folder.asked(OURS);
    const waiting = folder.asked({ providerID: OURS.providerID, id: "claude-gone" });
    await new Promise((resolve) => setTimeout(resolve, 200));
    await folder.unload();
    const unanswered = new Promise((resolve) => setTimeout(() => resolve({ outcome: "never answered" }), 30000));
    return { ...((await Promise.race([waiting, unanswered])) as object) };
  },
  /** Prompts that name no model where the one last used is of the provider `given`, at once and once the host is up. */
  async renamed() {
    const folder = await Folder.of(await loaded());
    folder.lastUsed = { providerID: given!, id: OURS.id };
    const atOnce = await folder.asked();
    const later = await folder.asked();
    folder.lastUsed = { providerID: given!, id: "claude-gone" };
    return { atOnce, later, gone: await folder.asked() };
  },
  /** A user whose own provider has the id `given`: prompts to it, at once and once the host is up, and what it lists. */
  async theirs() {
    const folder = await Folder.of(await loaded(), [given!]);
    const theirs = { providerID: given!, id: OWN.id };
    const atOnce = await folder.asked(theirs);
    folder.lastUsed = { providerID: given!, id: "claude-gone" };
    await folder.asked();
    const listedAtOnce = folder.modelsOf(given!);
    await until(() => countedHosts().starts === 1);
    await new Promise((resolve) => setTimeout(resolve, 1000));
    const later = await folder.asked(theirs);
    await folder.asked();
    return { atOnce, later, listedAtOnce, listed: folder.modelsOf(given!) };
  },
  /** The same user, whose OpenCode loads its other plugins, and with them the user's providers, after the host is up. */
  async theirsLater() {
    const folder = await Folder.of(await loaded(), [given!], 3000);
    const listedAtOnce = folder.modelsOf(given!);
    await new Promise((resolve) => setTimeout(resolve, 200));
    return { listedAtOnce, listed: folder.modelsOf(given!) };
  },
  /** A prompt that names no model in an OpenCode that no longer tells the sessions before it. */
  async untold() {
    const folder = await Folder.of(await loaded());
    folder.sessionsFail = true;
    return { ...(await folder.asked()) };
  },
  /** A folder that unloads while a request of its front door runs, and is loaded again before the request finished. */
  async running() {
    const folder = await Folder.of(await loaded(0));
    await folder.asked(OURS);
    const { milliseconds } = await timed(() => folder.unload());
    const stopsWhileRunning = countedHosts().stops;
    const back = await Folder.of(await loaded(1));
    const listedAtOnce = back.ours;
    const { outcome } = await back.asked(OURS);
    const { starts } = countedHosts();
    (globalThis as { requestFinished?: () => void }).requestFinished!();
    await back.unload();
    return { milliseconds, stopsWhileRunning, listedAtOnce, outcome, starts };
  },
};

const report = { id: (await loaded()).id, ...(await whileAlive(scenarios[scenario]!)) };
process.stdout.write(`${JSON.stringify({ ...report, hosts: countedHosts() })}\n`);
process.exit(0);
