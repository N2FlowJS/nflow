"use strict";

const crypto = require("crypto");
const fs = require("fs");
const os = require("os");
const path = require("path");
const vscode = require("vscode");

const UPDATE_REPO = "N2FlowJS/nflow";

function cmpSemver(a, b) {
  const pa = String(a).replace(/^v/i, "").split(".").map((n) => parseInt(n, 10) || 0);
  const pb = String(b).replace(/^v/i, "").split(".").map((n) => parseInt(n, 10) || 0);
  for (let i = 0; i < 3; i++) {
    if ((pa[i] || 0) !== (pb[i] || 0)) return (pa[i] || 0) > (pb[i] || 0) ? 1 : -1;
  }
  return 0;
}

async function checkAndPromptUpdate(context, silent) {
  try {
    const current = context.extension.packageJSON.version || "0.0.0";
    const res = await fetch(`https://api.github.com/repos/${UPDATE_REPO}/releases/latest`, {
      headers: { Accept: "application/vnd.github+json", "User-Agent": "nflow-copilot-updater/1.0" },
    });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const rel = await res.json();
    const latest = String(rel.tag_name || "").replace(/^v/i, "");
    if (!latest || cmpSemver(latest, current) <= 0) {
      if (!silent) vscode.window.showInformationMessage(`nflow-copilot is up to date (v${current}).`);
      return;
    }
    const assets = Array.isArray(rel.assets) ? rel.assets : [];
    const vsix = assets.find((a) => typeof a.name === "string" && a.name.endsWith(".vsix"));
    const sums = assets.find((a) => a.name === "SHA256SUMS.txt");
    const choice = await vscode.window.showInformationMessage(
      `nflow-copilot update available: v${current} → v${latest}`,
      ...(vsix && sums ? ["Install Update"] : []),
      "Open Release"
    );
    if (choice === "Open Release" && rel.html_url) {
      await vscode.env.openExternal(vscode.Uri.parse(rel.html_url));
      return;
    }
    if (choice !== "Install Update" || !vsix || !sums) return;

    await vscode.window.withProgress(
      { location: vscode.ProgressLocation.Notification, title: `Updating nflow-copilot to v${latest}...` },
      async () => {
        const sumsText = await (await fetch(sums.browser_download_url)).text();
        const line = sumsText.split(/\r?\n/).find((l) => l.trim().endsWith(vsix.name));
        const expected = line ? line.trim().split(/\s+/)[0].toLowerCase() : "";
        if (!/^[0-9a-f]{64}$/.test(expected)) throw new Error("SHA-256 entry not found in SHA256SUMS.txt");

        const buf = Buffer.from(await (await fetch(vsix.browser_download_url)).arrayBuffer());
        const actual = crypto.createHash("sha256").update(buf).digest("hex");
        if (actual !== expected) throw new Error("SHA-256 verification failed");

        const dest = path.join(os.tmpdir(), path.basename(vsix.name));
        fs.writeFileSync(dest, buf);
        await vscode.commands.executeCommand("workbench.extensions.installExtension", vscode.Uri.file(dest));
        const reload = await vscode.window.showInformationMessage(
          `nflow-copilot v${latest} installed (SHA-256 verified). Reload window to activate.`,
          "Reload Window"
        );
        if (reload === "Reload Window") {
          await vscode.commands.executeCommand("workbench.action.reloadWindow");
        }
      }
    );
  } catch (err) {
    if (!silent) vscode.window.showWarningMessage(`nflow-copilot update check failed: ${err.message}`);
  }
}

function resolveMcpCommand(rawCmd) {
  if (rawCmd && rawCmd !== "nflow-mcp") return rawCmd;
  if (process.platform === "win32") {
    const candidates = [
      process.env.ProgramFiles ? path.join(process.env.ProgramFiles, "nflow", "bin", "nflow-mcp.exe") : "",
      process.env.LOCALAPPDATA ? path.join(process.env.LOCALAPPDATA, "nflow", "bin", "nflow-mcp.exe") : "",
    ].filter(Boolean);
    for (const c of candidates) {
      if (fs.existsSync(c)) return c;
    }
  }
  return rawCmd || "nflow-mcp";
}

function getConfig() {
  const cfg = vscode.workspace.getConfiguration("nflow");
  const url = String(cfg.get("url", "http://127.0.0.1:8787")).replace(/\/+$/, "");
  const apiKey = String(cfg.get("apiKey", "")).trim();
  const mcpCommand = resolveMcpCommand(String(cfg.get("mcpCommand", "nflow-mcp")).trim() || "nflow-mcp");
  return { url, apiKey, mcpCommand };
}

function buildMcpArgs({ url, apiKey }) {
  const args = ["--url", url];
  if (apiKey) args.push("--api-key", apiKey);
  return args;
}

async function nflowFetch(path) {
  const { url, apiKey } = getConfig();
  const headers = { Accept: "application/json" };
  if (apiKey) headers.Authorization = `Bearer ${apiKey}`;
  const res = await fetch(`${url}${path}`, { headers });
  const text = await res.text();
  if (!res.ok) {
    throw new Error(`HTTP ${res.status}: ${text || res.statusText}`);
  }
  return text ? JSON.parse(text) : {};
}

function activate(context) {
  // 1. Register nflow-mcp with GitHub Copilot Agent Mode (VS Code 1.99+)
  if (vscode.lm && typeof vscode.lm.registerMcpServerDefinitionProvider === "function") {
    const provider = {
      provideMcpServerDefinitions() {
        const cfg = getConfig();
        return [new vscode.McpStdioServerDefinition("nflow", cfg.mcpCommand, buildMcpArgs(cfg))];
      },
    };
    context.subscriptions.push(
      vscode.lm.registerMcpServerDefinitionProvider("nflow.mcp", provider)
    );
  }

  // 2. Register @nflow chat participant for GitHub Copilot Chat
  if (vscode.chat && typeof vscode.chat.createChatParticipant === "function") {
    const participant = vscode.chat.createChatParticipant("nflow.chat", async (request, _chatCtx, stream) => {
      const cmd = request.command || "stats";
      try {
        if (cmd === "health") {
          const data = await nflowFetch("/api/health/full");
          stream.markdown(`### nflow Health\n\`\`\`json\n${JSON.stringify(data, null, 2)}\n\`\`\``);
        } else if (cmd === "providers") {
          const data = await nflowFetch("/api/providers");
          stream.markdown(`### nflow Providers\n\`\`\`json\n${JSON.stringify(data, null, 2)}\n\`\`\``);
        } else if (cmd === "traces") {
          const data = await nflowFetch("/api/traces?limit=10");
          stream.markdown(`### Recent nflow Traces\n\`\`\`json\n${JSON.stringify(data, null, 2)}\n\`\`\``);
        } else {
          const data = await nflowFetch("/api/stats");
          stream.markdown(`### nflow Gateway Stats\n\`\`\`json\n${JSON.stringify(data, null, 2)}\n\`\`\``);
        }
      } catch (err) {
        stream.markdown(`Failed to query nflow (${getConfig().url}): \`${err.message}\``);
      }
    });
    context.subscriptions.push(participant);
  }

  // 3. Status bar health indicator (auto-refreshes every 30s)
  const statusItem = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Right, 99);
  statusItem.command = "nflow.health";
  const updateStatus = async () => {
    try {
      await nflowFetch("/api/health/full");
      statusItem.text = "$(pulse) nflow: ON";
      statusItem.tooltip = `Connected to ${getConfig().url}`;
      statusItem.color = undefined;
    } catch {
      statusItem.text = "$(pulse) nflow: OFF";
      statusItem.tooltip = `Unreachable: ${getConfig().url}`;
      statusItem.color = new vscode.ThemeColor("statusBarItem.warningForeground");
    }
  };
  statusItem.show();
  void updateStatus();
  const timer = setInterval(() => void updateStatus(), 30000);
  context.subscriptions.push(statusItem, { dispose: () => clearInterval(timer) });
  setTimeout(() => void checkAndPromptUpdate(context, true), 5000);

  // 3b. Activity Bar Sidebar Webview Panel
  context.subscriptions.push(
    vscode.window.registerWebviewViewProvider("nflow.panel", {
      resolveWebviewView(webviewView) {
        webviewView.webview.options = { enableScripts: true };
        const render = async () => {
          const cfg = getConfig();
          let online = false;
          let stats = {};
          let health = {};
          try {
            health = await nflowFetch("/api/health/full");
            stats = await nflowFetch("/api/stats");
            online = true;
          } catch {}
          const reqs = online ? (stats.total_requests ?? 0) : "—";
          const hit = online && typeof stats.cache_hit_rate === "number" ? `${(stats.cache_hit_rate * 100).toFixed(1)}%` : "—";
          const provs = online ? (health.providers ?? "—") : "—";
          const nb = online ? (health.nbase_reachable ? "OK" : "OFF") : "—";
          const badge = online
            ? `<span style="background:#065f46;color:#6ee7b7;padding:2px 8px;border-radius:4px;font-size:10px;font-weight:700;">RUNNING</span>`
            : `<span style="background:#7f1d1d;color:#fca5a5;padding:2px 8px;border-radius:4px;font-size:10px;font-weight:700;">OFFLINE</span>`;
          webviewView.webview.html = `<!DOCTYPE html><html><body style="font-family:var(--vscode-font-family);padding:12px;color:var(--vscode-foreground);margin:0;">
            <div style="height:3px;background:linear-gradient(90deg,#0b3c78 75%,#dc2626 25%);margin:-12px -12px 12px -12px;"></div>
            <div style="display:flex;align-items:center;justify-content:space-between;margin-bottom:10px;">
              <div><b style="font-size:14px;">nflow Studio</b><div style="font-size:10px;opacity:.7;">${cfg.url}</div></div>${badge}
            </div>
            <div style="display:grid;grid-template-columns:1fr 1fr;gap:6px;margin-bottom:10px;">
              <div style="border:1px solid var(--vscode-panel-border);border-left:3px solid #0b3c78;border-radius:4px;padding:6px 8px;"><div style="font-size:9px;opacity:.7;">REQUESTS</div><b style="font-size:15px;">${reqs}</b></div>
              <div style="border:1px solid var(--vscode-panel-border);border-left:3px solid #0b3c78;border-radius:4px;padding:6px 8px;"><div style="font-size:9px;opacity:.7;">CACHE HIT</div><b style="font-size:15px;">${hit}</b></div>
              <div style="border:1px solid var(--vscode-panel-border);border-left:3px solid #0b3c78;border-radius:4px;padding:6px 8px;"><div style="font-size:9px;opacity:.7;">PROVIDERS</div><b style="font-size:15px;">${provs}</b></div>
              <div style="border:1px solid var(--vscode-panel-border);border-left:3px solid #0b3c78;border-radius:4px;padding:6px 8px;"><div style="font-size:9px;opacity:.7;">nbase</div><b style="font-size:15px;">${nb}</b></div>
            </div>
            <div style="display:grid;grid-template-columns:1fr 1fr;gap:6px;">
              <button onclick="vscode.postMessage({cmd:'refresh'})" style="padding:6px;border:1px solid var(--vscode-panel-border);background:var(--vscode-button-secondaryBackground);color:var(--vscode-button-secondaryForeground);border-radius:3px;font-size:11px;cursor:pointer;">Refresh</button>
              <button onclick="vscode.postMessage({cmd:'openStudio'})" style="padding:6px;border:none;background:#0b3c78;color:#fff;border-radius:3px;font-size:11px;cursor:pointer;">Open Studio</button>
              <button onclick="vscode.postMessage({cmd:'clearCache'})" style="padding:6px;border:1px solid var(--vscode-panel-border);background:var(--vscode-button-secondaryBackground);color:var(--vscode-button-secondaryForeground);border-radius:3px;font-size:11px;cursor:pointer;">Clear Cache</button>
              <button onclick="vscode.postMessage({cmd:'clearTraces'})" style="padding:6px;border:1px solid var(--vscode-panel-border);background:var(--vscode-button-secondaryBackground);color:var(--vscode-button-secondaryForeground);border-radius:3px;font-size:11px;cursor:pointer;">Clear Traces</button>
              <button onclick="vscode.postMessage({cmd:'copyMcp'})" style="padding:6px;border:1px solid var(--vscode-panel-border);background:var(--vscode-button-secondaryBackground);color:var(--vscode-button-secondaryForeground);border-radius:3px;font-size:11px;cursor:pointer;">Copy .mcp.json</button>
              <button onclick="vscode.postMessage({cmd:'checkUpdate'})" style="padding:6px;border:1px solid var(--vscode-panel-border);background:var(--vscode-button-secondaryBackground);color:var(--vscode-button-secondaryForeground);border-radius:3px;font-size:11px;cursor:pointer;">Check Update</button>
            </div>
            <script>const vscode = acquireVsCodeApi();</script>
          </body></html>`;
        };
        webviewView.webview.onDidReceiveMessage(async (msg) => {
          if (msg.cmd === "refresh") await render();
          else if (msg.cmd === "openStudio") vscode.commands.executeCommand("nflow.openStudio");
          else if (msg.cmd === "copyMcp") vscode.commands.executeCommand("nflow.copyMcpConfig");
          else if (msg.cmd === "checkUpdate") vscode.commands.executeCommand("nflow.checkUpdate");
          else if (msg.cmd === "clearCache" || msg.cmd === "clearTraces") {
            const { url, apiKey } = getConfig();
            const ep = msg.cmd === "clearCache" ? "/api/cache/clear" : "/api/traces/clear";
            const headers = { "Content-Type": "application/json" };
            if (apiKey) headers.Authorization = `Bearer ${apiKey}`;
            try {
              await fetch(`${url}${ep}`, { method: "POST", headers, body: "{}" });
              await render();
            } catch (err) {
              vscode.window.showErrorMessage(`nflow action failed: ${err.message}`);
            }
          }
        });
        void render();
      },
    })
  );

  // 4. Utility commands
  context.subscriptions.push(
    vscode.commands.registerCommand("nflow.openStudio", () => {
      vscode.env.openExternal(vscode.Uri.parse(getConfig().url));
    }),
    vscode.commands.registerCommand("nflow.health", async () => {
      try {
        const data = await nflowFetch("/api/health/full");
        await updateStatus();
        vscode.window.showInformationMessage(`nflow OK (${getConfig().url}): ${JSON.stringify(data)}`);
      } catch (err) {
        await updateStatus();
        vscode.window.showErrorMessage(`nflow unreachable (${getConfig().url}): ${err.message}`);
      }
    }),
    vscode.commands.registerCommand("nflow.checkUpdate", () => checkAndPromptUpdate(context, false)),
    vscode.commands.registerCommand("nflow.copyMcpConfig", async () => {
      const cfg = getConfig();
      const snippet = JSON.stringify(
        { mcpServers: { nflow: { command: cfg.mcpCommand, args: buildMcpArgs(cfg) } } },
        null,
        2
      );
      await vscode.env.clipboard.writeText(snippet);
      vscode.window.showInformationMessage("Copied nflow mcp.json snippet to clipboard.");
    })
  );
}

function deactivate() {}

module.exports = { activate, deactivate };
