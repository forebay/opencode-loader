import { describe, expect, it } from "vitest";
import { endToEndRoot, liesUnderOnWindows } from "./end-to-end-gate.js";

const RUNNER = { GITHUB_ACTIONS: "true", RUNNER_TEMP: "D:\\a\\_temp" };
const RUNNER_SYSTEM_TEMPORARY = "C:\\Users\\RUNNER~1\\AppData\\Local\\Temp";

describe("the end-to-end test's gate", () => {
  it("runs on Linux and macOS in the system's temporary folder whatever the environment says", () => {
    expect(endToEndRoot({ platform: "linux", environment: {}, systemTemporary: "/tmp" })).toBe("/tmp");
    expect(endToEndRoot({ platform: "darwin", environment: RUNNER, systemTemporary: "/var/folders/x" })).toBe("/var/folders/x");
  });

  it("runs on a Windows GitHub Actions runner in RUNNER_TEMP, though the system's temporary folder is on another drive", () => {
    expect(endToEndRoot({ platform: "win32", environment: RUNNER, systemTemporary: RUNNER_SYSTEM_TEMPORARY })).toBe("D:\\a\\_temp");
  });

  it("does not run on a Windows machine that only says CI", () => {
    expect(endToEndRoot({ platform: "win32", environment: { CI: "true" }, systemTemporary: "C:\\Temp" })).toBeUndefined();
  });

  it("does not run on Windows without both GITHUB_ACTIONS and a RUNNER_TEMP", () => {
    expect(endToEndRoot({ platform: "win32", environment: { GITHUB_ACTIONS: "true" }, systemTemporary: "C:\\Temp" })).toBeUndefined();
    expect(endToEndRoot({ platform: "win32", environment: { GITHUB_ACTIONS: "true", RUNNER_TEMP: "" }, systemTemporary: "C:\\Temp" })).toBeUndefined();
    expect(endToEndRoot({ platform: "win32", environment: { RUNNER_TEMP: "D:\\a\\_temp" }, systemTemporary: "C:\\Temp" })).toBeUndefined();
  });

  it("knows a base below RUNNER_TEMP from one beside it", () => {
    expect(liesUnderOnWindows("d:\\A\\_temp\\loader-end-to-end-x", "D:\\a\\_temp")).toBe(true);
    expect(liesUnderOnWindows("D:\\a\\_temp2\\loader-end-to-end-x", "D:\\a\\_temp")).toBe(false);
    expect(liesUnderOnWindows(RUNNER_SYSTEM_TEMPORARY, "D:\\a\\_temp")).toBe(false);
  });
});
