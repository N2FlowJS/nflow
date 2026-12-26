<p align="center">
  <img src="assets/n2flowjs.svg" alt="N2FlowJS" width="96" height="96" />
</p>

# nflow v2.0

**Pure C11 AI Gateway, Semantic Cache & Eval Control Plane** — zero runtime dependencies, single binary, built to pair natively with [`nbase`](https://github.com/N2FlowJS/nbase).

> The previous Node.js/React visual workflow editor is preserved intact on branch [`legacy/node-v1`](https://github.com/N2FlowJS/nflow/tree/legacy/node-v1) (tag `legacy-node-v1`).

## Features

- **OpenAI-compatible AI Gateway**: `/v1/chat/completions`, `/v1/embeddings` proxy with model-prefix routing (Ollama, Gemini, OpenAI, vLLM, or any OpenAI-compatible server).
- **2-Tier Cache**:
  - **Exact Cache** in memory (FNV-1a hash + TTL + eviction).
  - **Semantic Cache** powered by **`nbase`** (`--nbase-url http://127.0.0.1:1307`).
  - Returns `X-NFlow-Cache: HIT-EXACT | HIT-SEMANTIC | MISS | BYPASS`.
- **Observability & Metrics**: rolling ring-buffer traces (`GET /api/traces`), latency avg/p95 & cost stats (`GET /api/stats`), Prometheus export (`GET /metrics`), and optional JSONL trace log (`--trace-log`).
- **Prompt Versioning & Eval Control Plane**: versioned prompt registry (`GET/POST /api/prompts`) and automated eval runner (`POST /api/evals/run`) with `contains`, `not_contains`, `exact`, and `max_latency_ms` assertions.
- **Built-in Web Dashboard**: lightweight zero-dependency control plane served directly from `nflowd` at `http://127.0.0.1:8787/`.

## Build & Test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build -V --output-on-failure
```

With sanitizers:

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DNFLOW_ENABLE_SANITIZERS=ON
cmake --build build-asan -j
ctest --test-dir build-asan -V --output-on-failure
```

## Quick Start

```bash
./build/nflowd \
  --port 8787 \
  --config providers.conf.example \
  --nbase-url http://127.0.0.1:1307 \
  --api-key change-me \
  --trace-log nflow-traces.jsonl
```

### 3-Platform Studio & MCP Server

- **Web Studio**: served directly at `http://127.0.0.1:8787` (5 tabs: Overview, Providers, Traces & `nbase`, Prompts & Evals, Settings & Agent).
- **Desktop Studio** (`nflow-studio`): Linux GTK3 (`apps/linux-studio/`) and Windows Win32 Native (`apps/win-studio/`), reusing `nbase` UI components & offline `Prompt` font. Build with `-DNFLOW_BUILD_STUDIO=ON`.
- **MCP Server** (`nflow-mcp`): pure C11 stdio JSON-RPC `2024-11-05` server exposing 14 tools (see [`docs/mcp.md`](docs/mcp.md) and `.agents/skills/nflow-mcp/SKILL.md`). Both Windows and Linux installers auto-generate a ready-to-use `mcp.json`.

```json
{
  "mcpServers": {
    "nflow": { "command": "nflow-mcp", "args": ["--url", "http://127.0.0.1:8787"] },
    "nbase": { "command": "nbase-mcp", "args": ["--url", "http://127.0.0.1:1307"] }
  }
}
```

### API Endpoints

| Method | Path | Purpose |
| --- | --- | --- |
| `GET` | `/` | Embedded Control Plane dashboard |
| `GET` | `/health`, `/api/health/full` | Public liveness & deep readiness probe |
| `GET` | `/metrics` | Prometheus metrics |
| `POST` | `/v1/chat/completions` | OpenAI-compatible proxy + 2-tier cache + fallback |
| `POST` | `/v1/embeddings` | Embeddings proxy + exact cache |
| `GET` | `/v1/models` | Aggregated model prefixes |
| `GET/POST` | `/api/providers` | List (masked keys) / add provider dynamically |
| `POST` | `/api/providers/<name>/reset-circuit` | Manually close an OPEN circuit breaker |
| `DELETE` | `/api/providers/<name>` | Remove provider at runtime |
| `GET/POST` | `/api/config` | View / live-toggle cache & semantic threshold |
| `GET` | `/api/nbase/status` | Probe `nbase` semantic cache backend health |
| `GET` | `/api/traces?cache=&model=&limit=` | Filter recent request traces |
| `GET` | `/api/traces/search?q=&k=` | BM25 full-text trace search via `nbase` |
| `POST` | `/api/traces/clear` | Reset trace buffer & counters |
| `POST` | `/api/cache/clear` | Clear exact cache |
| `GET/POST` | `/api/prompts`, `/api/prompts/<name>` | Prompt versioning registry |
| `POST` | `/api/evals/run`, `/api/evals/batch` | Automated eval runner & pass-rate report |

Environment variables: `NFLOW_PORT`, `NFLOW_HOST`, `NFLOW_API_KEY`, `NFLOW_UPSTREAM_URL`, `NFLOW_NBASE_URL`, `NFLOW_NBASE_API_KEY`, `NFLOW_TRACE_LOG`.

## Layout

```text
include/nflow.h    Public C11 library API
src/json.{h,c}     Minimal UTF-8 JSON parser/escaper
src/http.{h,c}     Zero-dependency POSIX/Winsock HTTP/1.1 client & server
src/config.c       Provider routing & environment config
src/cache.{h,c}    Exact in-memory cache + nbase HTTP semantic cache
src/trace.{h,c}    Trace ring buffer, p95 stats & Prometheus exporter
src/eval.{h,c}     Prompt versioning & eval assertion grader
src/gateway.c      OpenAI-compatible proxy, Control Plane API & embedded UI
apps/nflowd.c      Single-binary daemon entrypoint
tests/test_nflow.c Pure C11 unit & loopback proxy integration tests
```
