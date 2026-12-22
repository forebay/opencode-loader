import { randomUUID } from "node:crypto";
import { readFileSync } from "node:fs";
import { join } from "node:path";

/** A session the desktop app made for a first prompt, whose model the user picked there, and how it calls the server. */
interface AppSession {
  model: { providerID: string; modelID: string };
  sent(call: "prompt" | "command", body: object): Promise<void>;
}

const EMPTY = { files: [], agents: [], skills: [] };

/** What the desktop apps of OpenCode 2.5.1 and 2.6.6 were seen to send for a prompt and for a command. */
export const APP_PROMPTS: readonly ((session: AppSession) => Promise<void>)[] = [
  ({ model, sent }) => sent("prompt", { text: "say hi", ...EMPTY, metadata: { displayText: "say hi", comments: [], attachments: [], agent: "build", model }, delivery: "steer" }),
  ({ model, sent }) => sent("prompt", { text: "say hi", metadata: { agent: "build", model } }),
  ({ sent }) => sent("command", { name: "init", text: "", ...EMPTY, delivery: "steer" }),
  ({ sent }) => sent("command", { name: "init", text: "" }),
];

/** Makes a session on the server registered under `environment` as the desktop app does, on the user's own model. */
export async function desktopApp(environment: NodeJS.ProcessEnv, directory: string): Promise<AppSession> {
  const { url, password } = JSON.parse(readFileSync(join(environment.XDG_STATE_HOME!, "opencode", "service.json"), "utf8")) as { url: string; password: string };
  const authorization = `Basic ${Buffer.from(`opencode:${password}`).toString("base64")}`;
  const posted = async (path: string, body: object): Promise<void> => {
    const answer = await fetch(new URL(path, url), { method: "POST", headers: { authorization, "content-type": "application/json" }, body: JSON.stringify(body) });
    if (!answer.ok) throw new Error(`OpenCode answered ${path} with ${answer.status}: ${await answer.text()}`);
  };
  const id = `ses_${randomUUID().replaceAll("-", "").slice(0, 26)}`;
  await posted("/api/session", { id, location: { directory }, agent: "build", model: { providerID: "own", id: "m" } });
  return { model: { providerID: "own", modelID: "m" }, sent: (call, body) => posted(`/api/session/${id}/${call}`, body) };
}
