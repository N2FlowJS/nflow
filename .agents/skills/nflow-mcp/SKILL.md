---
name: nflow-mcp
description: Operate, monitor, evaluate, and troubleshoot the nflow v2.0 C11 AI Gateway via nflow-mcp (health, stats, providers, circuit breaker reset, BM25 trace search via nbase, prompts, evals, cache clear) or nflow-cli. Use when an agent needs to control nflow.
---

# nflow v2.0 MCP Control Guide

Use this skill whenever operating **`nflowd`** (pure C11 AI Gateway, Semantic Cache & Eval Control Plane) via **`nflow-mcp`** (stdio JSON-RPC `2024-11-05`).

## 1. Binary & Configuration

Build (if missing):

```bash
cmake -S . -B /tmp/nflow-release -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/nflow-release --target nflow-mcp -j
```

MCP client configuration:

```json
{
  "mcpServers": {
    "nflow": {
      "command": "/tmp/nflow-release/nflow-mcp",
      "args": ["--url", "http://127.0.0.1:8787"]
    }
  }
}
```

Environment variables: `NFLOW_URL` (default `http://127.0.0.1:8787`), `NFLOW_API_KEY` (optional Bearer/`X-API-Key`).

## 2. Available MCP Tools

| Tool | Required Args | Optional Args | Purpose |
| --- | --- | --- | --- |
| `nflow_health` | — | — | Deep readiness probe (`GET /api/health/full`): status, provider count, `open_circuits`, `nbase_reachable`, `sqlite_enabled`. |
| `nflow_stats` | — | — | KPIs: `total_requests`, `cache_hit_rate`, `avg`/`min`/`max`/`p95` latency, `rate_limited`, `daily_spend_usd`, `daily_budget_usd`. |
| `nflow_providers` | — | — | List providers with masked API keys, `req_count`/`err_count`, and `circuit_open`. |
| `nflow_reset_circuit` | `name` (string) | — | Manually close an `OPEN` circuit breaker immediately after fixing an upstream. |
| `nflow_search_traces` | `query` (string) | `k` (int, default `20`) | BM25 full-text search across redacted traces stored in `nbase`. |
| `nflow_list_prompts` | — | — | List versioned prompts in the registry. |
| `nflow_get_prompt` | `name` (string) | — | Fetch version history for a named prompt (`GET /api/prompts/<name>`). |
| `nflow_save_prompt` | `name`, `system` | `user_template` | Save a new incremented prompt version (persisted if `--prompts-file` is set). |
| `nflow_delete_prompt` | `name` (string) | — | Delete all versions of a named prompt (`DELETE /api/prompts/<name>`). |
| `nflow_run_eval` | `input` | `model`, `expected_contains` | Run a single eval assertion against the gateway/upstream. |
| `nflow_compare_models` | `model_a`, `model_b`, `input` | `expected_contains` | Side-by-side A/B eval comparison (`winner`, `delta_ms`). |
| `nflow_clear_cache` | — | — | Clear the in-memory exact response cache (does not delete `nbase` semantic entries). |
| `nflow_clear_traces` | — | — | Clear in-memory trace ring buffer and reset counters (`POST /api/traces/clear`). |
| `nflow_get_config` | — | — | Read active gateway configuration (`GET /api/config`: budget, PII redaction, cache, rate limit). |
| `nflow_get_info` | — | — | Read `nflowd` runtime info and compiled capabilities (`GET /api/info`: TLS, SQLite, version). |
| `nflow_list_traces` | — | `limit` (int, default `20`) | List recent in-memory traces (`GET /api/traces?limit=`, works when `nbase` is offline). |

## 3. Common Agent Workflows

### Diagnostics & Recovery
1. Call `nflow_health` — verify `nbase_reachable` and check `open_circuits`.
2. If `open_circuits > 0`, call `nflow_providers` to identify the tripped provider.
3. Once upstream is healthy again, call `nflow_reset_circuit(name)` and confirm with `nflow_health`.

### Cost & Latency Audit
1. Call `nflow_stats` to inspect `cache_hit_rate`, `p95_latency_ms`, `rate_limited`, and `daily_spend_usd / daily_budget_usd`.
2. Use `nflow_search_traces(query)` to investigate errors, slow models, or cache misses.

### Prompt Iteration & CI Eval Gate
1. Call `nflow_list_prompts` to check existing versions.
2. Save updates with `nflow_save_prompt` (auto-increments version).
3. Validate with `nflow_run_eval`, or run a batch gate via CLI:
   ```bash
   nflow-cli eval suite.json --url http://127.0.0.1:8787 --min-pass-rate 0.9
   ```

## 4. Safety Rules

- Never print or expose `NFLOW_API_KEY`.
- `nflow` automatically redacts emails, `sk-`/`AIza`/`ghp_` keys, `Bearer` tokens, and long digit runs from traces when `enable_pii_redact` is on (default `true`).
- Only call `nflow_clear_cache` when stale cached responses are confirmed, since clearing increases upstream latency/cost.
