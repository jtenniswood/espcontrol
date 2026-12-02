import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";

test("setup builds and registers espdesktop without replacing another entry", () => {
  const directory = mkdtempSync(join(tmpdir(), "espdesktop-setup-"));
  const npm = join(directory, "npm.mjs");
  const log = join(directory, "calls.jsonl");
  const setup = fileURLToPath(new URL("./setup.mjs", import.meta.url));
  const server = fileURLToPath(new URL("./build/main.mjs", import.meta.url));
  writeFileSync(npm, `
    import { appendFileSync } from "node:fs";
    const args = process.argv.slice(2);
    appendFileSync(process.env.ESPDESKTOP_TEST_LOG, JSON.stringify(args) + "\\n");
    if (args.includes("list")) console.log(process.env.ESPDESKTOP_TEST_SERVERS);
  `);
  function run(args, entries = []) {
    writeFileSync(log, "");
    const result = spawnSync(process.execPath, [setup, ...args], {
      encoding: "utf8",
      env: { ...process.env, PATH: directory, npm_execpath: npm,
        ESPDESKTOP_TEST_LOG: log, ESPDESKTOP_TEST_SERVERS: JSON.stringify(entries) },
    });
    return { ...result, calls: readFileSync(log, "utf8").split("\n").filter(Boolean).map(line => JSON.parse(line)) };
  }

  try {
    const prefix = ["exec", "--yes", "--package", "@openai/codex", "--", "codex", "mcp"];
    const initial = run(["192.168.1.20"]);
    assert.equal(initial.status, 0, initial.stderr);
    assert.deepEqual(initial.calls, [
      [...prefix, "list", "--json"], ["ci", "--no-audit", "--no-fund"], ["run", "build"],
      [...prefix, "add", "espdesktop", "--", process.execPath, server, "http://192.168.1.20"],
    ]);
    const entry = { name: "espdesktop", transport: { command: process.execPath, args: [server, "http://192.168.1.20"] } };
    const same = run(["192.168.1.20"], [entry]);
    assert.equal(same.status, 0, same.stderr);
    assert.equal(same.calls.length, 3);
    const conflict = run(["http://panel.local"], [entry]);
    assert.equal(conflict.status, 1);
    assert.match(conflict.stderr, /already configured/);
    assert.equal(conflict.calls.length, 1);
    const second = run(["https://panel.local", "--name", "espdesktop-office"], [entry]);
    assert.equal(second.status, 0, second.stderr);
    assert.deepEqual(second.calls.at(-1),
      [...prefix, "add", "espdesktop-office", "--", process.execPath, server, "https://panel.local"]);
    const invalid = run(["http://user:password@panel.local"]);
    assert.equal(invalid.status, 1);
    assert.match(invalid.stderr, /without credentials/);
    assert.deepEqual(invalid.calls, []);
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});
