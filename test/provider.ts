import { join } from "node:path";
import { bundlePlugin } from "@weivel/typescript/bundle";
import { SIBLINGS } from "../scripts/library-build.ts";

export const PROVIDER = "test-provider";
export const MODEL = "claude-sonnet-4-5";
export const MODEL_REFERENCE = `forebay/${MODEL}`;

/** What the provider answers every request with. */
export const SERVED = `served by ${PROVIDER}`;

/** The plugin.json of opencode-proxy's test provider, which answers from this process, with its settings as defaults. */
export function providerManifest(settings: Record<string, unknown> = {}): Record<string, unknown> & { entry: string } {
  return {
    contracts: { "weivel.typescript": 1, "forebay.connector": 1, "weivel.config": 1, [`${PROVIDER}:probe`]: 1 },
    importName: PROVIDER,
    id: PROVIDER,
    version: "1.0.0",
    language: "typescript",
    entry: "index.js",
    capabilities: { provides: ["forebay.connector"] },
    services: { consumes: ["weivel.config"], provides: [`${PROVIDER}:probe`] },
    config: { defaults: { mode: "as-asked", name: PROVIDER, model: MODEL, ...settings } },
  };
}

/** Bundles the provider into `directory`, answering the bundle. */
export function bundledProvider(directory: string): Promise<string> {
  return bundlePlugin(join(SIBLINGS, "opencode-proxy", "test", "fixtures", "provider", "index.ts"), directory);
}
