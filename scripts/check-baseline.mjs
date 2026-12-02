#!/usr/bin/env node
// Baseline compliance checks for GRʷAVE Player.
// Usage: node scripts/check-baseline.mjs [--only kiro|core|files|names]
// Zero dependencies. Exit code 1 on any failure.

import { execFileSync } from "node:child_process";
import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import { join, relative, sep } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(fileURLToPath(new URL(".", import.meta.url)), "..");
const onlyIdx = process.argv.indexOf("--only");
const only = onlyIdx > -1 ? process.argv[onlyIdx + 1] : null;
const failures = [];
const fail = (msg) => failures.push(msg);
const rel = (p) => relative(root, p).split(sep).join("/");

const SKIP_DIRS = new Set([".git", "node_modules", "build", "dist", "out", ".cache"]);
function* walk(dir) {
  for (const name of readdirSync(dir)) {
    if (SKIP_DIRS.has(name)) continue;
    const p = join(dir, name);
    const st = statSync(p);
    if (st.isDirectory()) yield* walk(p);
    else yield p;
  }
}

// 1. .kiro/ must exist and must not be ignored by git.
function checkKiro() {
  if (!existsSync(join(root, ".kiro"))) return fail(".kiro/ directory is missing");
  const probes = [".kiro", ".kiro/steering/product.md", ".kiro/hooks/x.kiro.hook", ".kiro/specs/x/requirements.md"];
  try {
    execFileSync("git", ["rev-parse", "--is-inside-work-tree"], { cwd: root, stdio: "ignore" });
  } catch {
    // Not a git repo yet: fall back to a plain text scan of .gitignore.
    const gi = join(root, ".gitignore");
    if (existsSync(gi) && /^\s*\/?\.kiro\b/m.test(readFileSync(gi, "utf8")))
      fail(".gitignore contains a pattern that ignores .kiro/");
    return;
  }
  for (const probe of probes) {
    try {
      const out = execFileSync("git", ["check-ignore", "-v", "--no-index", probe], { cwd: root, encoding: "utf8" });
      fail(`.kiro is ignored: ${out.trim()}`);
    } catch (e) {
      if (e.status !== 1) fail(`git check-ignore failed: ${e.message}`);
    }
  }
}

// 2. Required root files.
function checkFiles() {
  for (const f of ["LICENSE", "README.md", ".gitignore", "ASSETS.md"])
    if (!existsSync(join(root, f))) fail(`missing ${f}`);
  const lic = join(root, "LICENSE");
  if (existsSync(lic) && !/MIT License/.test(readFileSync(lic, "utf8"))) fail("LICENSE is not MIT");
}

// 3. core/ must stay platform-agnostic.
function checkCore() {
  const core = join(root, "core");
  if (!existsSync(core)) return;
  const banned = /#\s*include\s*[<"](emscripten[^>"]*|windows\.h|winuser\.h|d2d1[^>"]*|dsound\.h|mmsystem\.h)[>"]/i;
  for (const f of walk(core)) {
    if (!/\.(h|hpp|c|cc|cpp)$/.test(f)) continue;
    readFileSync(f, "utf8").split(/\r?\n/).forEach((line, i) => {
      if (banned.test(line)) fail(`${rel(f)}:${i + 1} platform header in core/: ${line.trim()}`);
    });
  }
}

// 4. Clean-room: the reference project's name may appear only in README.md.
// Stored encoded so this script does not itself contain the name.
function checkNames() {
  const terms = ["aGVsbHNpbmtlcg=="].map((b) => Buffer.from(b, "base64").toString("utf8"));
  const allowed = new Set(["README.md"]);
  const textExt = /\.(md|txt|json|hook|js|mjs|ts|tsx|css|html|h|hpp|c|cc|cpp|cmake|yml|yaml|toml|py|ps1|sh)$|CMakeLists\.txt$/i;
  for (const f of walk(root)) {
    const r = rel(f);
    if (allowed.has(r)) continue;
    const lower = r.toLowerCase();
    for (const t of terms) if (lower.includes(t)) fail(`forbidden name in path: ${r}`);
    if (!textExt.test(f)) continue;
    const text = readFileSync(f, "utf8").toLowerCase();
    for (const t of terms) if (text.includes(t)) fail(`forbidden name in ${r} (allowed only in README.md Provenance)`);
  }
}

const checks = { kiro: checkKiro, files: checkFiles, core: checkCore, names: checkNames };
if (only && !checks[only]) {
  console.error(`unknown --only value: ${only}`);
  process.exit(2);
}
for (const [name, fn] of Object.entries(checks)) {
  if (only && name !== only && !(only === "core" && name === "names")) continue;
  fn();
}

if (failures.length) {
  console.error("check-baseline: FAIL");
  for (const f of failures) console.error("  - " + f);
  process.exit(1);
}
console.log(`check-baseline: OK${only ? ` (${only})` : ""}`);
