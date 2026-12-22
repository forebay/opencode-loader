// Loads the entry as OpenCode's server does and plays the scenario it is given, printing what the entry did.
import { pathToFileURL } from "node:url";

type Unload = () => Promise<void>;

interface ModelRef {
  providerID: string;
  id: string;
}

interface Entry {
  default: { id: string; setup(context: unknown): Promise<Unload> };
}

interface Listed {
  provider: { id: string };
  models: Map<string, ModelRef>;
}

interface Editor {
  list(): Listed[];
  get(providerID: string): Listed | undefined;
  add(source: { info: { id: string }; models: ModelRef[] }): void;
  models: { set(providerID: string, models: ModelRef[]): void };
}

type Hook = (event: Record<string, unknown>) => unknown;

const OWN: ModelRef = { providerID: "own", id: "m" };
const OURS: ModelRef = { providerID: "forebay", id: "claude-test" };

const [entry, scenario = "one"] = process.argv.slice(2) as [string, string?];

/** OpenCode loads a plugin's file anew whenever it changed, its module variables starting over. */
async function loaded(generation: number): Promise<Entry["default"]> {
  return ((await import(`${pathToFileURL(entry).href}?generation=${generation}`)) as Entry).default;
}

/** One project folder of an OpenCode whose user has a provider of their own. */
class Folder {
  readonly #transforms = new Set<(editor: Editor) => void>();
  readonly #hooks = new Set<{ name: string; run: Hook; providerID?: string }>();
  #session: { model?: ModelRef } = {};
  /** The model OpenCode's configuration names. */
  configured: ModelRef | undefined;
  unload: Unload = async () => undefined;

  static async of(plugin: Entry["default"]): Promise<Folder> {
    const folder = new Folder();
    folder.unload = await plugin.setup(folder.#context());
    return folder;
  }

  get registry(): Map<string, Listed> {
    const registry = new Map<string, Listed>();
    const set = (providerID: string, models: ModelRef[]): void => void (registry.get(providerID)!.models = new Map(models.map((model) => [model.id, model])));
    const editor: Editor = {
      list: () => [...registry.values()],
      get: (providerID) => registry.get(providerID),
      add: ({ info, models }) => {
        registry.set(info.id, { provider: info, models: new Map() });
        set(info.id, models);
      },
      models: { set },
    };
    editor.add({ info: { id: OWN.providerID }, models: [OWN] });
    this.#transforms.forEach((transform) => transform(editor));
    return registry;
  }

  /**
   * Asks the session's `model`, or the configured one for none: how long the prompt was held back, and what OpenCode
   * then does with it.
   */
  async asked(model?: ModelRef): Promise<{ milliseconds: number; outcome: string }> {
    this.#session = model === undefined ? {} : { model };
    const askedAt = Date.now();
    await this.#ran("prompt", { sessionID: "ses_test" });
    const milliseconds = Date.now() - askedAt;
    const chosen = model ?? this.configured!;
    if (!this.registry.get(chosen.providerID)?.models.has(chosen.id)) return { milliseconds, outcome: "not listed" };
    const headers = { "content-type": "application/json", "x-api-key": "placeholder" };
    const body = JSON.stringify({ model: chosen.id, max_tokens: 1, messages: [{ role: "user", content: "hi" }] });
    const request = new Request("https://provider.invalid/v1/messages", { method: "POST", headers, body });
    const event: Record<string, unknown> = { sessionID: "ses_test", kind: "primary", model: chosen, request };
    await this.#ran("http.request", event, chosen.providerID);
    if (event.response === undefined) return { milliseconds, outcome: "sent" };
    return { milliseconds, outcome: ((await (event.response as Response).json()) as { error: { message: string } }).error.message };
  }

  async #ran(name: string, event: Record<string, unknown>, providerID?: string): Promise<void> {
    for (const hook of [...this.#hooks]) if (hook.name === name && hook.providerID === providerID) await hook.run(event);
  }

  #context(): unknown {
    const registered = <Item,>(items: Set<Item>, item: Item) => {
      items.add(item);
      return { dispose: async () => void items.delete(item) };
    };
    return {
      provider: {
        transform: async (transform: (editor: Editor) => void) => {
          const registration = registered(this.#transforms, transform);
          void this.registry;
          return registration;
        },
        reload: async () => undefined,
      },
      model: {
        list: async () => ({ data: [...this.registry.values()].flatMap(({ provider, models }) => [...models.values()].map(({ id }) => ({ providerID: provider.id, id }))) }),
        transform: async (transform: (editor: unknown) => void) => {
          transform({ default: { get: () => (this.configured === undefined ? undefined : { providerID: this.configured.providerID, modelID: this.configured.id }) } });
          return { dispose: async () => undefined };
        },
      },
      agent: { list: async () => ({ data: [{ id: "build", mode: "primary" }] }) },
      session: {
        get: async () => this.#session,
        hook: async (name: string, run: Hook, options?: { providerID: string }) => registered(this.#hooks, { name, run, ...options }),
      },
      event: { subscribe: ({ signal }: { signal: AbortSignal }) => endless(signal) },
    };
  }
}

async function* endless(signal: AbortSignal): AsyncGenerator<never> {
  await new Promise<void>((resolve) => signal.addEventListener("abort", () => resolve(), { once: true }));
}

/** What a host replaced for the test counted of itself. */
function countedHosts(): { stops: number; stopRequests?: number } {
  return (globalThis as { countedHosts?: { stops: number; stopRequests?: number } }).countedHosts!;
}

async function timed<Answer>(work: () => Promise<Answer>): Promise<{ answer: Answer; milliseconds: number }> {
  const startedAt = Date.now();
  const answer = await work();
  return { answer, milliseconds: Date.now() - startedAt };
}

/** One folder: what its setup, a prompt to the user's own provider and one to ours came to. */
async function one(): Promise<object> {
  const { answer: folder, milliseconds: setup } = await timed(async () => Folder.of(await loaded(0)));
  const own = await folder.asked(OWN);
  const ours = await folder.asked(OURS);
  const typo = await folder.asked({ providerID: OWN.providerID, id: "misspelt" });
  return { setup, own, ours, typo, providers: [...folder.registry.keys()] };
}

const scenarios: Record<string, () => Promise<object>> = {
  one,
  /** Two folders at once, then a reload of one, all unloaded, and a folder loaded while the host of another still stops. */
  async folders() {
    const providers: string[][] = [];
    const opened = async (generation: number): Promise<Folder> => {
      const folder = await Folder.of(await loaded(generation));
      await folder.asked(OURS);
      providers.push([...folder.registry.keys()]);
      return folder;
    };
    const [left, right] = await Promise.all([opened(0), opened(0)]);
    await left.unload();
    const back = await opened(1);
    await right.unload();
    await back.unload();
    const stopping = await opened(1);
    const stopped = stopping.unload();
    while (countedHosts().stopRequests !== 2) await new Promise((resolve) => setTimeout(resolve, 1));
    const last = await opened(2);
    await stopped;
    await last.unload();
    return { providers };
  },
  /** A prompt with no model of its own, whose configured model is ours. */
  async configured() {
    const folder = await Folder.of(await loaded(0));
    folder.configured = OURS;
    await folder.asked();
    return { providers: [...folder.registry.keys()] };
  },
  /** Two folders, one after the other, each with a start of its own that never comes to an end. */
  async hung() {
    return { first: await one(), second: await one() };
  },
  /** A folder that unloads while a request of its front door runs, and is loaded again before the request finished. */
  async running() {
    const control = globalThis as { requestFinished?: () => void };
    const folder = await Folder.of(await loaded(0));
    await folder.asked(OURS);
    const { milliseconds } = await timed(() => folder.unload());
    const stopsWhileRunning = countedHosts().stops;
    const back = await Folder.of(await loaded(1));
    const providersAtOnce = [...back.registry.keys()];
    control.requestFinished!();
    await back.unload();
    return { milliseconds, stopsWhileRunning, providersAtOnce };
  },
};

const report = { id: (await loaded(0)).id, ...(await scenarios[scenario]!()) };
process.stdout.write(`${JSON.stringify({ ...report, hosts: countedHosts() })}\n`);
process.exit(0);
