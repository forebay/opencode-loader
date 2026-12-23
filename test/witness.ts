import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";

export interface ModelReference {
  providerID: string;
  modelID: string;
}

export interface Witness {
  /** The provider of each request nobody but it would have answered. */
  asked(): string[];
  /** How many sessions OpenCode made. */
  sessions(): number;
}

/**
 * Writes a plugin of OpenCode's into `opencodeConfig` that records the provider of every request that is about to leave
 * for one but `ours`, and answers it itself, so that nothing leaves. A request another plugin answered goes to nobody.
 */
export function witnessIn(opencodeConfig: string, ours: readonly string[]): Witness {
  const events = join(opencodeConfig, "events.log");
  const record = join(opencodeConfig, "asked.log");
  const source = `import { appendFileSync } from "node:fs";
export default {
  id: "witness",
  setup: async (context) => {
    void (async () => {
      const heard = context.event.subscribe({ types: ["session.created"], signal: new AbortController().signal });
      for await (const { type } of heard) appendFileSync(${JSON.stringify(events)}, type + "\\n");
    })().catch(() => undefined);
    await context.session.hook("http.request", (event) => {
      if (event.response !== undefined || event.kind === "title" || ${JSON.stringify(ours)}.includes(event.model.providerID)) return;
      appendFileSync(${JSON.stringify(record)}, event.model.providerID + "\\n");
      event.response = Response.json({ type: "error", error: { type: "invalid_request_error", message: "answered by the witness" } }, { status: 400 });
    });
  },
};
`;
  writeFileSync(join(opencodeConfig, "plugins", "z-witness.js"), source);
  const linesOf = (file: string): string[] => (existsSync(file) ? readFileSync(file, "utf8").trim().split("\n") : []);
  return { asked: () => linesOf(record), sessions: () => linesOf(events).length };
}
