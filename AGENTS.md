# Repository Rules — `nflow`

## Language & Architecture
- Core AI Gateway (`nflowd`), CLI (`nflow-cli`), MCP server (`nflow-mcp`), tests, and native desktop Studios (`win-studio`, `linux-studio`) are pure **C11 / C++17** with zero runtime dependencies.
- Web Studio (`studio-web/`) uses Vite + React + TypeScript + Tailwind CSS and compiles into tracked `studio-web/dist/` (installed to `share/nflow/studio/` and served from disk by `nflowd`).

## Windows AV / Heuristic Safety Rules (Permanent)
To prevent false-positive heuristic detections (e.g. Symantec `Heur.AdvML.B`) on unsigned open-source Windows binaries:
1. **Never embed large static asset blobs** (JS/CSS/TTF/PNG arrays or `RCDATA` fonts) into `.exe` binaries. Always install them under `share/nflow/studio/` and load from disk.
2. **Never combine `WinHttp*` + writing an `.exe` to `%TEMP%` + `ShellExecuteA(..., "/S", ...)`** inside `nflowd.exe`, `nflow-studio.exe`, or any daemon/GUI binary. Download & verify SHA-256 only, then let the user launch the installer manually.
3. **Always keep `VERSIONINFO`** attached to every Windows `.exe` target.
4. **Always `taskkill` all shipped binaries** (`nflow-studio.exe`, `nflow-mcp.exe`, `nflow-cli.exe`, `nflowd.exe`) in `packaging/windows/nflow.nsi` before overwriting or uninstalling.
