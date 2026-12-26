# MCP Server (`nflow-mcp`)

`nflow-mcp` is a standalone, zero-dependency pure-C11 stdio JSON-RPC `2024-11-05` MCP server that lets AI agents (Cursor, Claude Code, Antigravity, etc.) monitor, evaluate, and operate **`nflowd`**.

## Installer Integration (Windows & Linux)

### Windows (`setup.exe` / ZIP + `install.cmd`)

Download **`nflow-<ver>-windows-x64-setup.exe`** (NSIS wizard) or **`nflow-<ver>-windows-x64.zip`** from GitHub Releases.

For the portable ZIP, extract it and run:

```powershell
# Interactive
.\windows\install.cmd

# Or PowerShell with auto-start on login
.\windows\install.ps1 -AutoStart
```

The installer:

1. Copies `nflowd.exe`, `nflow-cli.exe`, `nflow-mcp.exe` (and `nflow-studio.exe` if present) to `%LOCALAPPDATA%\nflow\bin\` and adds it to User `PATH`.
2. Creates a default `providers.conf` if missing.
3. Generates a ready-to-use **`%LOCALAPPDATA%\nflow\mcp.json`** config snippet pointing to the installed `nflow-mcp.exe`.

Verify in a **new PowerShell window**:

```powershell
nflow-mcp --version
Get-Content "$env:LOCALAPPDATA\nflow\mcp.json"
```

### Linux (`.deb` / `.rpm` / `.tar.gz`)

Install natively on Debian/Ubuntu or Fedora/RHEL (auto-creates `/etc/nflow/mcp.json` and enables `nflowd.service`):

```bash
# Debian / Ubuntu
sudo dpkg -i nflow_*_amd64.deb

# Fedora / RHEL
sudo rpm -i nflow-*.x86_64.rpm
```

Or download `nflow-v2.1.0-linux-x64.tar.gz`, extract it, and run:

```bash
# User install (~/.local/bin + ~/.config/nflow/mcp.json)
./linux/install.sh

# System install (/usr/local/bin + systemd nflowd.service + /etc/nflow/mcp.json)
./linux/install.sh --system
```

Verify:

```bash
nflow-mcp --version
cat ~/.config/nflow/mcp.json
```

## Build from Source

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target nflow-mcp -j
```

## Client Configuration

Merge the generated `mcp.json` into Cursor, Claude Code, or Antigravity:

```json
{
  "mcpServers": {
    "nflow": {
      "command": "nflow-mcp",
      "args": ["--url", "http://127.0.0.1:8787"]
    }
  }
}
```

Windows absolute path example:

```json
{
  "mcpServers": {
    "nflow": {
      "command": "C:\\Users\\<USER>\\AppData\\Local\\nflow\\bin\\nflow-mcp.exe",
      "args": ["--url", "http://127.0.0.1:8787"],
      "env": { "NFLOW_API_KEY": "" }
    }
  }
}
```

### Environment Variables & Flags

| Setting | Default | Description |
| --- | --- | --- |
| `NFLOW_URL` / `--url` | `http://127.0.0.1:8787` | Target `nflowd` HTTP endpoint |
| `NFLOW_API_KEY` / `--api-key` | *(empty)* | Optional Bearer / `X-API-Key` |
| `-v` / `--version` | — | Print `nflow-mcp <version>` |

## Available Tools (16)

| Tool | Required Args | Optional Args | Purpose |
| --- | --- | --- | --- |
| `nflow_health` | — | — | Deep readiness probe (`GET /api/health/full`): `open_circuits`, `nbase_reachable`, `sqlite_enabled`. |
| `nflow_stats` | — | — | KPIs: requests, cache hit rate, avg/min/max/p95 latency, daily spend. |
| `nflow_get_config` | — | — | Active gateway config (`GET /api/config`: budget, redaction, cache, rate limit). |
| `nflow_get_info` | — | — | Runtime info & compiled capabilities (`GET /api/info`: TLS, SQLite, version). |
| `nflow_providers` | — | — | List configured LLM providers (masked keys) and circuit breaker states. |
| `nflow_reset_circuit` | `name` | — | Reset an `OPEN` circuit breaker for a provider. |
| `nflow_list_traces` | — | `limit` | List recent in-memory traces (`GET /api/traces?limit=`, works when `nbase` is offline). |
| `nflow_search_traces` | `query` | `k` | BM25 full-text trace search via `nbase`. |
| `nflow_list_prompts` | — | — | List versioned prompts in the registry. |
| `nflow_get_prompt` | `name` | — | Fetch version history for a named prompt (`GET /api/prompts/<name>`). |
| `nflow_save_prompt` | `name`, `system` | `user_template` | Save a new incremented prompt version. |
| `nflow_delete_prompt` | `name` | — | Delete all versions of a named prompt. |
| `nflow_run_eval` | `input` | `model`, `expected_contains` | Run a single eval assertion against a model. |
| `nflow_compare_models` | `model_a`, `model_b`, `input` | `expected_contains` | A/B eval comparison (`winner`, `delta_ms`). |
| `nflow_clear_cache` | — | — | Clear in-memory exact response cache. |
| `nflow_clear_traces` | — | — | Clear in-memory trace buffer and reset counters. |

## Smoke Test

```bash
ctest --test-dir build -R nflow_mcp_smoke --output-on-failure
```
