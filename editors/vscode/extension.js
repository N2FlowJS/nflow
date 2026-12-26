"use strict";

const fs = require("fs");
const path = require("path");
const vscode = require("vscode");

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
