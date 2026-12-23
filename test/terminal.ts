import { spawn } from "node:child_process";
import { readFileSync } from "node:fs";
import type { ModelReference, Witness } from "./witness.js";

/** What a terminal answers OpenCode's questions for its cursor and its kind. */
const ANSWERS: readonly (readonly [string, string])[] = [
  ["\x1b[6n", "\x1b[1;1R"],
  ["\x1b[c", "\x1b[?62;22c"],
];
const KEY_MILLISECONDS = 500;
const BOUND_MILLISECONDS = 60000;
/** How long a dialog needs to narrow its list to what was typed, and to close. */
const DIALOG_MILLISECONDS = 2000;
/** The line under the prompt once it names a model, drawn whole or over the one before. Until then a prompt opens a dialog. */
const NAMES_A_MODEL = /(Build|No provider selected|Connect a provider) (?!Build No|No |Connect|Ask|\/)\S/;

/** OpenCode's terminal interface, run in a terminal of its own. */
export interface Terminal {
  /** Types `text` and enters it. */
  entered(text: string): Promise<void>;
  /** Types a session's first prompt and enters it as soon as OpenCode takes it, which it does once it has a model. */
  prompted(text: string): Promise<void>;
  /** Everything OpenCode wrote so far, a space in place of each control sequence. */
  written(): string;
  closed(): Promise<void>;
}

function waited(milliseconds: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, milliseconds));
}

/**
 * Starts OpenCode's `binary` on a private server in a terminal, and answers once it takes input.
 * @implNote Node opens no terminal, so util-linux's `script` does, which every Linux has.
 */
export async function openedTerminal(binary: string, directory: string, environment: NodeJS.ProcessEnv, witness: Witness): Promise<Terminal> {
  const command = `stty rows 45 cols 150; exec '${binary}' --standalone`;
  const child = spawn("script", ["-qfec", command, "/dev/null"], { cwd: directory, env: { ...environment, TERM: "xterm-256color" }, stdio: ["pipe", "pipe", "ignore"] });
  const ended = new Promise<void>((resolve) => child.once("close", () => resolve()));
  let output = "";
  child.stdout.on("data", (chunk: Buffer) => {
    const text = chunk.toString("utf8");
    output += text;
    for (const [question, answer] of ANSWERS) if (text.includes(question)) child.stdin.write(answer);
  });
  const written = (): string => output.replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, " ").replace(/[^\x20-\x7e]+/g, " ").replace(/ +/g, " ");
  /** Calls `meanwhile` until `condition` holds, ending the terminal when it never does. */
  const until = async (condition: () => boolean, meanwhile: () => Promise<void>): Promise<void> => {
    const boundAt = Date.now() + BOUND_MILLISECONDS;
    while (!condition()) {
      if (child.exitCode !== null || Date.now() > boundAt) {
        child.kill();
        throw new Error(`OpenCode's terminal went no further: ${written()}`);
      }
      await meanwhile();
    }
  };
  await until(() => NAMES_A_MODEL.test(written()), () => waited(50));
  const typed = async (keys: string): Promise<void> => {
    child.stdin.write(keys);
    await waited(KEY_MILLISECONDS);
  };
  return {
    entered: async (text) => {
      child.stdin.write(text);
      await waited(DIALOG_MILLISECONDS);
      child.stdin.write("\r");
      await waited(DIALOG_MILLISECONDS);
    },
    prompted: async (text) => {
      const sessionsBefore = witness.sessions();
      child.stdin.write(text);
      await until(() => witness.sessions() > sessionsBefore, () => typed("\r"));
    },
    written,
    closed: () => {
      child.kill();
      return ended;
    },
  };
}

/** The models the user last chose in OpenCode's terminal, the newest first, as it keeps them. */
export function recentIn(environment: NodeJS.ProcessEnv): ModelReference[] {
  return (JSON.parse(readFileSync(`${environment.XDG_STATE_HOME}/opencode/model.json`, "utf8")) as { recent: ModelReference[] }).recent;
}
