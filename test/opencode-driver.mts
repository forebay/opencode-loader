// Loads the entry as OpenCode's server does and plays the scenario it is given, printing what the entry did.
import { pathToFileURL } from "node:url";

type Unload = () => Promise<void>;

interface Entry {
  default: { id: string; setup(context: unknown): Promise<Unload> };
}

interface Report {
  id: string;
  /** The provider ids each project folder's setup added, in the order the folders were set up. */
  providers: string[][];
  /** What each refused setup threw. */
  refused: string[];
}

const [entry, scenario = "one"] = process.argv.slice(2) as [string, string?];
const report: Report = { id: "", providers: [], refused: [] };

/** OpenCode loads a plugin's file anew whenever it changed, its module variables starting over. */
async function loaded(generation: number): Promise<Entry["default"]> {
  return ((await import(`${pathToFileURL(entry).href}?generation=${generation}`)) as Entry).default;
}

/** One project folder's context, recording the providers added in it. */
function folderContext(): unknown {
  const added: string[] = [];
  report.providers.push(added);
  const registration = { dispose: async (): Promise<void> => undefined };
  return {
    provider: {
      transform: async (callback: (editor: unknown) => void) => {
        callback({ add: (source: { info: { id: string } }) => added.push(source.info.id) });
        return registration;
      },
      reload: async () => undefined,
    },
    session: { hook: async () => registration },
    event: { subscribe: ({ signal }: { signal: AbortSignal }) => endless(signal) },
  };
}

async function* endless(signal: AbortSignal): AsyncGenerator<never> {
  await new Promise<void>((resolve) => signal.addEventListener("abort", () => resolve(), { once: true }));
}

async function setUp(plugin: Entry["default"]): Promise<Unload> {
  try {
    return await plugin.setup(folderContext());
  } catch (error) {
    report.refused.push((error as Error).message);
    return async () => undefined;
  }
}

const scenarios: Record<string, () => Promise<void>> = {
  async one() {
    await setUp(await loaded(0));
  },
  /** Two folders at once, then a reload of each, and at last both unloaded and one set up again. */
  async folders() {
    const first = await loaded(0);
    const [left, right] = await Promise.all([setUp(first), setUp(first)]);
    await left();
    const reloaded = await loaded(1);
    const back = await setUp(reloaded);
    await right();
    await back();
    const stopping = await setUp(reloaded);
    const stopped = stopping();
    const last = await setUp(await loaded(2));
    await stopped;
    await last();
  },
};

report.id = (await loaded(0)).id;
await scenarios[scenario]!();
const { countedHosts } = globalThis as { countedHosts?: object };
process.stdout.write(`${JSON.stringify({ ...report, hosts: countedHosts })}\n`);
process.exit(0);
