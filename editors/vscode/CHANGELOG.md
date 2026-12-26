# Changelog — `nflow-copilot`

## 2.3.6
- Windows NSIS installer now terminates `nflow-mcp.exe` and `nflow-cli.exe` before upgrade/uninstall.

## 2.3.5
- Tracked `studio-web/dist/` so Linux/Windows installers bundle external web assets cleanly.

## 2.3.4
- Separated `studio-web` assets from `nflowd` binary (`716 KB -> 132 KB`) to reduce AV heuristic false positives.

## 2.3.3
- Added `memory_agent` recall hook and `X-NFlow-Memory-Hits` response header in `nflowd`.

## 2.3.2
- Added `nflow_memory_recall` MCP tool (**18 MCP tools**).

## 2.3.1
- Fixed MSVC `winsock2.h` header order in `agent_mcp_installer.h`.

## 2.3.0
- Added 1-click **Apply & Auto-Install** MCP config across Web, Win32, and Linux GTK3 Studios plus `POST /api/memory/recall` bridge to `nbase`.

## 2.2.16
- Added brand icons (`icon.png`, `icon.svg`) and Activity Bar sidebar webview panel (`nflow.panel`).

## 2.2.15
- Added SHA-256 verified GitHub Release self-updater (`nflow.checkUpdate`).
