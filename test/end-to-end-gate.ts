import { win32 } from "node:path";

/** Where the end-to-end test would run: the system, its environment and the system's temporary folder. */
export interface GateFacts {
  platform: NodeJS.Platform;
  environment: Readonly<Record<string, string | undefined>>;
  systemTemporary: string;
}

/** Whether path is root or lies below it, compared as Windows compares paths. */
export function liesUnderOnWindows(path: string, root: string): boolean {
  const between = win32.relative(root.toLowerCase(), path.toLowerCase());
  return between === "" || (!between.startsWith("..") && !win32.isAbsolute(between));
}

/**
 * The folder the end-to-end test makes its temp base in, or undefined where it does not run: the system's temporary
 * folder off Windows, and on Windows only on a GitHub Actions runner, in the runner's own RUNNER_TEMP.
 *
 * @implNote The install requests the `oc` command and its other names, which on Windows writes the real user PATH (RULES section 8), so
 * there it runs only where that PATH belongs to a disposable runner. The runner's system temporary folder lies on
 * another drive than RUNNER_TEMP, so the base is made in RUNNER_TEMP itself.
 */
export function endToEndRoot(facts: GateFacts): string | undefined {
  if (facts.platform !== "win32") return facts.systemTemporary;
  const runnerTemporary = facts.environment.RUNNER_TEMP;
  if (facts.environment.GITHUB_ACTIONS !== "true" || runnerTemporary === undefined || runnerTemporary === "") return undefined;
  return runnerTemporary;
}
