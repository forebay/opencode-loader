import { execFileSync } from "node:child_process";
import { join } from "node:path";
import { LOADER_BUNDLE, REPOSITORY, STAGE_BUNDLE } from "./library-build.ts";

execFileSync(STAGE_BUNDLE, ["loader", LOADER_BUNDLE, join(REPOSITORY, "standard.json")], { stdio: "inherit" });
