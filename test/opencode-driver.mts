// Loads the entry as OpenCode loads a plugin, then prints the hooks it answered and the providers their config adds.
import { pathToFileURL } from "node:url";

interface Hooks {
  config?(config: { provider?: Record<string, unknown> }): Promise<void>;
}

const entry = process.argv[2]!;
const input = { client: { auth: { set: async () => undefined } } };
const { SpisorHost } = (await import(pathToFileURL(entry).href)) as { SpisorHost(input: unknown): Promise<Hooks> };
const hooks = await SpisorHost(input);
const config: { provider?: Record<string, unknown> } = {};
await hooks.config?.(config);
process.stdout.write(`${JSON.stringify({ hooks: Object.keys(hooks), providers: Object.keys(config.provider ?? {}) })}\n`);
process.exit(0);
