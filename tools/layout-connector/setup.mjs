import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

const directory = fileURLToPath(new URL(".", import.meta.url));
const serverPath = fileURLToPath(new URL("./build/main.mjs", import.meta.url));
const usage = "Usage: npm run setup -- http://panel.local [--name espdesktop-office]";

function setup() {
  const { values, positionals } = parseArgs({
    options: { name: { type: "string", default: "espdesktop" } },
    allowPositionals: true,
  });
  const [address] = positionals;
  const name = values.name;
  if (positionals.length !== 1 || !address || !/^[A-Za-z0-9_-]+$/.test(name)) {
    throw new Error(usage);
  }
  const panel = new URL(address.includes("://") ? address : `http://${address}`);
  if (!["http:", "https:"].includes(panel.protocol) || panel.username || panel.password ||
      panel.pathname !== "/" || panel.search || panel.hash) {
    throw new Error("Enter the display’s HTTP or HTTPS address without credentials or a path.");
  }

  const npmPath = process.env.npm_execpath;
  if (!npmPath) throw new Error(usage);
  const cliPrefix = ["exec", "--yes", "--package", "@openai/codex", "--", "codex"];
  const npm = (args, options) => spawnSync(process.execPath, [npmPath, ...args], { cwd: directory, ...options });
  const codex = (args, options) => {
    const result = spawnSync("codex", args, { cwd: directory, ...options });
    return result.error?.code === "ENOENT" ? npm([...cliPrefix, ...args], options) : result;
  };
  const list = codex(["mcp", "list", "--json"], { encoding: "utf8" });
  if (list.status !== 0) throw new Error("Could not read the Codex MCP configuration. Check that Codex can run and try again.");
  const entries = JSON.parse(list.stdout);
  if (!Array.isArray(entries)) throw new Error("Codex returned an unexpected MCP server list.");

  const args = [serverPath, panel.origin];
  const existing = entries.find(entry => entry.name === name);
  if (existing && (existing.transport?.command !== process.execPath ||
      JSON.stringify(existing.transport?.args) !== JSON.stringify(args))) {
    throw new Error(`An MCP server named ${name} is already configured. Choose another name with --name or edit the existing entry in Codex.`);
  }

  for (const command of [["ci", "--no-audit", "--no-fund"], ["run", "build"]]) {
    if (npm(command, { stdio: "inherit" }).status !== 0) {
      throw new Error(`The connector could not finish npm ${command.join(" ")}.`);
    }
  }
  if (!existing && codex(["mcp", "add", name, "--", process.execPath, ...args], { stdio: "inherit" }).status !== 0) {
    throw new Error("The connector was built, but Codex could not register it.");
  }
  console.log(`Ready in Codex as ${name}. Start a new local session or restart your client if it is open.`);
  console.log("Enable Allow AI layout access under System > AI Layout Access on the display when you’re ready.");
}

try {
  setup();
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
