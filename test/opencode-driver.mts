// Loads the entry as OpenCode loads a plugin and prints its hooks, their config's providers and what reached OpenCode.
import { pathToFileURL } from "node:url";

interface Hooks {
  config?(config: { provider?: Record<string, unknown> }): Promise<void>;
}

const entry = process.argv[2]!;
const answersNever = process.argv[3] === "never-answers";
const told: string[] = [];

/** Records what reached OpenCode and answers it, or, for a client that never answers, records it and never settles. */
function teller(channel: string): (options: { body: { message: string } }) => Promise<unknown> {
  return (options) => {
    told.push(`${channel}: ${options.body.message}`);
    return answersNever ? new Promise(() => {}) : Promise.resolve(true);
  };
}

const input = { client: { auth: { set: async () => undefined }, app: { log: teller("log") }, tui: { showToast: teller("toast") } } };
const { SpisorHost } = (await import(pathToFileURL(entry).href)) as { SpisorHost(input: unknown): Promise<Hooks> };
const hooks = await SpisorHost(input);
const config: { provider?: Record<string, unknown> } = {};
await hooks.config?.(config);
process.stdout.write(`${JSON.stringify({ hooks: Object.keys(hooks), providers: Object.keys(config.provider ?? {}), told })}\n`);
process.exit(0);
