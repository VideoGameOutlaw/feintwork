// Type-checks and emits plain ES modules, then copies the static files.
import { execFileSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, rmSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const tsc = process.env.TSC ?? join(here, "node_modules/typescript/lib/tsc.js");
if (!existsSync(tsc)) throw new Error("run npm ci first, or point TSC at a typescript/lib/tsc.js");
rmSync(join(here, "dist"), { recursive: true, force: true });
mkdirSync(join(here, "dist"));
execFileSync(process.execPath, [tsc, "-p", join(here, "tsconfig.json")], { stdio: "inherit" });
cpSync(join(here, "public"), join(here, "dist"), { recursive: true });
console.log("built web/dist");
