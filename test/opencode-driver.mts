// Loads the entry as OpenCode loads a plugin and prints its hooks, their config's providers and what reached OpenCode.
import { pathToFileURL } from "node:url";

interface Hooks {
  config?(config: { provider?: Record<string, unknown> }): Promise<void>;
}

const entry = process.argv[2]!;
const told: string[] = [];
const input = {
  client: {
    auth: { set: async () => undefined },
    app: { log: async (options: { body: { message: string } }) => told.push(`log: ${options.body.message}`) },
    tui: { showToast: async (options: { body: { message: string } }) => told.push(`toast: ${options.body.message}`) },
  },
};
const { SpisorHost } = (await import(pathToFileURL(entry).href)) as { SpisorHost(input: unknown): Promise<Hooks> };
const hooks = await SpisorHost(input);
const config: { provider?: Record<string, unknown> } = {};
await hooks.config?.(config);
process.stdout.write(`${JSON.stringify({ hooks: Object.keys(hooks), providers: Object.keys(config.provider ?? {}), told })}\n`);
process.exit(0);
