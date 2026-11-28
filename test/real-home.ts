import type { Dirent } from "node:fs";
import { readdir, stat } from "node:fs/promises";
import { join } from "node:path";

/** The folders OpenCode, its Bun and npm keep in a home, wherever each system puts them. */
const REAL_OPENCODE_FOLDERS = [
  ".opencode",
  ".config/opencode",
  ".local/share/opencode",
  ".cache/opencode",
  ".local/state/opencode",
  "AppData/Roaming/opencode",
  "AppData/Local/opencode",
  ".bun",
  ".cache/bun",
  "Library/Caches/bun",
  "AppData/Local/bun",
  ".npm",
  "AppData/Local/npm-cache",
];

/** The npm debug-log folders, which the npm that launches the suite writes while it runs. */
const LAUNCHER_LOGS = [".npm/_logs", "AppData/Local/npm-cache/_logs"];

/**
 * Every file under each of `folders`, outside `skipped`, with its size and modification time.
 *
 * @implNote The walk is asynchronous: a real home's npm cache and OpenCode folder hold well over a hundred thousand
 * files, and a synchronous walk blocks the test worker long enough for vitest's own calls to it to time out.
 */
export async function filesUnder(folders: readonly string[], skipped: ReadonlySet<string> = new Set()): Promise<Map<string, string>> {
  const files = new Map<string, string>();
  const walked = async (path: string): Promise<void> => {
    if (skipped.has(path)) return;
    let entries: Dirent[];
    try {
      entries = await readdir(path, { withFileTypes: true });
    } catch {
      return;
    }
    files.set(path, "folder");
    await Promise.all(
      entries.map(async (entry) => {
        const child = join(path, entry.name);
        if (entry.isDirectory()) return walked(child);
        const found = await stat(child).catch(() => undefined);
        if (found !== undefined) files.set(child, `${found.size}:${found.mtimeMs}`);
      }),
    );
  };
  await Promise.all(folders.map(walked));
  return files;
}

/** Every file under the OpenCode, Bun and npm folders of `home` with its size and modification time. */
export function realOpencodeFiles(home: string): Promise<Map<string, string>> {
  return filesUnder(
    REAL_OPENCODE_FOLDERS.map((folder) => join(home, folder)),
    new Set(LAUNCHER_LOGS.map((folder) => join(home, folder))),
  );
}

export function changedFiles(before: Map<string, string>, after: Map<string, string>): string[] {
  const names = new Set([...before.keys(), ...after.keys()]);
  return [...names].filter((name) => before.get(name) !== after.get(name));
}
