"use strict";

const assert = require("assert");
const crypto = require("crypto");
const Module = require("module");
const path = require("path");

function makeMockVscode(options) {
  const opts = options || {};
  const events = [];
  let progressActive = false;
  let progressActiveDuringReloadPrompt = false;
  const commands = [];

  return {
    ProgressLocation: { Notification: 15 },
    StatusBarAlignment: { Right: 2 },
    ThemeColor: function ThemeColor(id) {
      this.id = id;
    },
    Uri: {
      file(p) {
        return { scheme: "file", fsPath: p };
      },
      parse(u) {
        return { scheme: "https", toString: () => u };
      },
    },
    window: {
      async withProgress(progOpts, task) {
        events.push(`withProgress:start:${progOpts.title}`);
        progressActive = true;
        try {
          const token = {
            isCancellationRequested: false,
            onCancellationRequested() {
              return { dispose() {} };
            },
          };
          return await task({ report(item) { events.push(`progress:${item && item.message}`); } }, token);
        } finally {
          progressActive = false;
          events.push(`withProgress:end:${progOpts.title}`);
        }
      },
      async showInformationMessage(msg, ...buttons) {
        events.push(`info:${msg}`);
        if (String(msg).includes("Reload window to activate")) {
          if (progressActive) progressActiveDuringReloadPrompt = true;
          return opts.reloadChoice || undefined;
        }
        if (String(msg).includes("update available")) {
          return opts.updateChoice || undefined;
        }
        return buttons[0];
      },
      async showWarningMessage(msg) {
        events.push(`warn:${msg}`);
      },
    },
    commands: {
      async executeCommand(cmd, arg) {
        commands.push({ cmd, arg });
      },
    },
    env: {
      async openExternal() {},
    },
    _state() {
      return { events, commands, progressActiveDuringReloadPrompt };
    },
  };
}

function loadExtensionWithMock(vscodeMock) {
  const origLoad = Module._load;
  Module._load = function (request, parent, isMain) {
    if (request === "vscode") return vscodeMock;
    return origLoad.apply(this, arguments);
  };
  try {
    const extPath = path.join(__dirname, "..", "editors", "vscode", "extension.js");
    delete require.cache[require.resolve(extPath)];
    return require(extPath);
  } finally {
    Module._load = origLoad;
  }
}

(async () => {
  /* 1. Verify Reload prompt happens AFTER withProgress closes (no hanging spinner) */
  {
    const mock = makeMockVscode({ updateChoice: "Install Update" });
    const ext = loadExtensionWithMock(mock);
    const { cmpSemver, createUpdater } = ext._internals;

    assert.strictEqual(cmpSemver("2.4.34", "2.4.4"), 1);
    assert.strictEqual(cmpSemver("v2.4.34", "2.4.34"), 0);

    const vsixBuf = Buffer.from("fake-nflow-vsix");
    const sha = crypto.createHash("sha256").update(vsixBuf).digest("hex");

    const origFetch = global.fetch;
    global.fetch = async (url) => {
      if (String(url).includes("/releases/latest")) {
        return {
          ok: true,
          status: 200,
          async json() {
            return {
              tag_name: "v2.4.35",
              html_url: "https://github.com/N2FlowJS/nflow/releases/tag/v2.4.35",
              assets: [
                { name: "nflow-copilot-2.4.35.vsix", browser_download_url: "https://example.com/nflow.vsix" },
                { name: "SHA256SUMS.txt", browser_download_url: "https://example.com/SHA256SUMS.txt" },
              ],
            };
          },
        };
      }
      if (String(url).includes("SHA256SUMS.txt")) {
        return { ok: true, status: 200, async text() { return `${sha}  nflow-copilot-2.4.35.vsix\n`; } };
      }
      return { ok: true, status: 200, async arrayBuffer() { return vsixBuf; } };
    };

    try {
      const states = [];
      const updater = createUpdater("N2FlowJS/nflow", "nflow-copilot", (s) => states.push(s.status));
      await updater.checkAndPromptUpdate({ extension: { packageJSON: { version: "2.4.34" } } }, false);

      const st = mock._state();
      assert.strictEqual(st.progressActiveDuringReloadPrompt, false, "Reload prompt must wait until withProgress finishes");
      assert.strictEqual(updater.state.status, "installed");
      assert.ok(states.includes("checking") && states.includes("available") && states.includes("installing") && states.includes("installed"));
    } finally {
      global.fetch = origFetch;
    }
  }

  /* 2. Verify SHA-256 mismatch stops cleanly without leaving withProgress hanging */
  {
    const mock = makeMockVscode({ updateChoice: "Install Update" });
    const ext = loadExtensionWithMock(mock);
    const { createUpdater } = ext._internals;
    const origFetch = global.fetch;
    global.fetch = async (url) => {
      if (String(url).includes("/releases/latest")) {
        return {
          ok: true,
          status: 200,
          async json() {
            return {
              tag_name: "v2.4.35",
              html_url: "https://github.com/N2FlowJS/nflow/releases/tag/v2.4.35",
              assets: [
                { name: "nflow-copilot-2.4.35.vsix", browser_download_url: "https://example.com/nflow.vsix" },
                { name: "SHA256SUMS.txt", browser_download_url: "https://example.com/SHA256SUMS.txt" },
              ],
            };
          },
        };
      }
      if (String(url).includes("SHA256SUMS.txt")) {
        return { ok: true, status: 200, async text() { return `${"0".repeat(64)}  nflow-copilot-2.4.35.vsix\n`; } };
      }
      return { ok: true, status: 200, async arrayBuffer() { return Buffer.from("bad"); } };
    };

    try {
      const updater = createUpdater("N2FlowJS/nflow", "nflow-copilot");
      await updater.checkAndPromptUpdate({ extension: { packageJSON: { version: "2.4.34" } } }, true);
      assert.strictEqual(updater.state.status, "error");
      const st = mock._state();
      assert.ok(st.events.some((e) => e.includes("SHA-256 verification failed")));
    } finally {
      global.fetch = origFetch;
    }
  }

  console.log("nflow vscode extension updater test passed");
})();
