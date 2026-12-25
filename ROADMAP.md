# nflow v2.0 — Roadmap & Milestones

This roadmap defines the **4 major milestones** for `nflow` (Pure C11 AI Gateway, Semantic Cache & Eval Control Plane). All upcoming work should strictly advance the current milestone in order rather than adding ad-hoc features.

## Milestone 1 — Core Gateway & Reliability ✅ (DONE)
- [x] Pure C11 zero-dependency CMake library (`nflow_static`) + daemon (`nflowd` ~80 KB)
- [x] OpenAI-compatible proxy (`/v1/chat/completions`, `/v1/completions`, `/v1/embeddings`, `/v1/models`)
- [x] Multi-provider routing (`model_prefix`), `providers.conf` load/save, automatic fallback on `5xx`/network failure
- [x] Per-provider circuit breaker (open/cooldown/auto-recover) & health probe (`/api/providers/health`)
- [x] Multithreaded HTTP server, optional Bearer/`X-API-Key` auth, fixed-window rate limiter (`429`), `X-Request-Id`
- [x] Tier-1 in-memory exact cache + Tier-2 `nbase` semantic cache client (`HIT-EXACT` / `HIT-SEMANTIC`)
- [x] Observability: ring-buffer traces, filter & JSONL export, `avg`/`p95` latency, Prometheus `/metrics`
- [x] Prompt versioning registry (TSV persistence, `GET/POST/DELETE`) & Eval runner (`/api/evals/run`, `/api/evals/batch`)
- [x] Embedded Light/Dark Control Plane dashboard (`GET /`)
- [x] CI (Release + ASan/UBSan + TSan), 10/10 C11 tests, 0 compiler warnings

## Milestone 2 — Live Production Hardening & `nbase` Integration ✅ (DONE)
- [x] **Windows build & CI** (Winsock2 + `compat_thread.h` portability, MinGW-w64 `nflowd.exe` verified, MSVC CI job added)
- [x] **Live E2E probe verified** with local `nbase` (`127.0.0.1:1307`, `reachable: true`) + Ollama (`127.0.0.1:11434`, `7.0 ms`)
- [x] **Bounded worker thread pool** (8-worker fixed queue + graceful drain on `SIGTERM`/`nflow_gateway_destroy`, `503` backpressure)
- [x] **SSE Streaming proxy** (`"stream": true` zero-buffer chunk pass-through + loopback test)
- [x] **TLS upstream support** (optional OpenSSL via `-DNFLOW_ENABLE_TLS=ON` for `https://` OpenAI/Gemini endpoints)

## Milestone 3 — Enterprise Eval & Cost Control ✅ (DONE)
- [x] **Persistent trace storage on `nbase` + optional SQLite/WAL** (`nflow_storage_save_trace_nbase` searchable in `nbase Studio`, plus `-DNFLOW_ENABLE_SQLITE=ON`)
- [x] **Prompt/Model A/B comparison** (`POST /api/evals/compare` side-by-side `winner`, `delta_ms`, `passed`)
- [x] **Budget guardrails** (`--daily-budget-usd` daily UTC spend cap returning `402 Payment Required` when exceeded)
- [x] **Structured PII/secret redaction** (`nflow_redact_pii` masking emails, `sk-`/`AIza`/`ghp_` keys, `Bearer` tokens, phone/card numbers before tracing)

## Milestone 4 — Ecosystem, Packaging & Releases ✅ (DONE)
- [x] **GitHub Release automation** (`.github/workflows/release.yml` — Linux x64 with TLS+SQLite & Windows x64 MSVC + `SHA256SUMS.txt`)
- [x] **Linux packaging** (`packaging/nflowd.service` systemd unit + `packaging/install-linux.sh`)
- [x] **CLI client (`nflow-cli`)** (`health`, `stats`, `providers`, `clear-cache`, `eval <suite.json> --min-pass-rate`, `compare`)
