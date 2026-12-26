# nflow for GitHub Copilot (VS Code Extension)

Zero-dependency VS Code extension that integrates **`nflow`** directly into **GitHub Copilot**:

- **Copilot Agent Mode (MCP)**: Auto-registers the pure C11 `nflow-mcp` stdio server (16 tools for gateway stats, providers, circuit breakers, traces, prompts, and evals).
- **Copilot Chat (`@nflow`)**: Inspect directly with:
  - `@nflow /health`
  - `@nflow /stats`
  - `@nflow /providers`
  - `@nflow /traces`
- **Commands**: `nflow: Open Control Plane in Browser`, `nflow: Check Gateway Health`, `nflow: Copy mcp.json Snippet`.

## Settings

| Setting | Default | Description |
| --- | --- | --- |
| `nflow.url` | `http://127.0.0.1:8787` | Base URL of your running `nflowd` gateway |
| `nflow.apiKey` | `""` | Optional Bearer API key |
| `nflow.mcpCommand` | `nflow-mcp` | Path/command name of `nflow-mcp` |

## Package & Install

```bash
cd editors/vscode
npx @vscode/vsce package
code --install-extension nflow-copilot-2.2.3.vsix
```
