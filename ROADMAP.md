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

## Milestone 2 — Live Production Hardening & `nbase` Integration 🚧 (NEXT)
- [ ] **Windows build & CI** (MSVC / MinGW-w64 Winsock2 portability so `nflowd.exe` runs identically to `nbase`)
- [ ] **Live E2E verification** with local `nbase` (`127.0.0.1:1307`) + Ollama (`qwen3-embedding:0.6b` + chat model) proving real `HIT-SEMANTIC` roundtrip
- [ ] **Bounded worker thread pool** (replace unbounded detached `pthread_create` with fixed queue + graceful drain on `SIGTERM`)
- [ ] **SSE Streaming proxy** (`"stream": true` pass-through for real-time chat tokens without buffering)
- [ ] **TLS upstream support** (optional OpenSSL link via CMake `NFLOW_ENABLE_TLS=ON` to call OpenAI/Gemini HTTPS directly)

## Milestone 3 — Enterprise Eval & Cost Control
- [ ] **Persistent SQLite/WAL storage** for traces, eval run history, and daily cost rollups
- [ ] **Prompt A/B comparison & regression diff** (run same eval dataset across prompt v1 vs v2 and compare pass-rate & latency)
- [ ] **Budget guardrails** (daily USD/token cap per API key/tenant, hard reject or downgrade to local Ollama model)
- [ ] **Structured PII/secret redaction** before writing traces or caching responses

## Milestone 4 — Ecosystem, Packaging & Releases
- [ ] **GitHub Release automation** (versioned Linux + Windows binaries + SHA256 checksums + systemd/Windows service installer)
- [ ] **Native Desktop Companion** (optional integration tab inside `nbase Studio` or lightweight tray daemon)
- [ ] **CLI client (`nflow-cli`)** for scripted eval suites in CI/CD (`nflow-cli eval suite.json --min-pass-rate 0.9`)
