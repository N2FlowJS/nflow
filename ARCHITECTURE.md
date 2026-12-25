# nflow v2.0 — Architecture

`nflow` is a pure C11 **AI Gateway, Semantic Cache & Eval Control Plane** designed as a single lightweight binary (`nflowd`, <100 KB) with zero external runtime dependencies, built to pair natively with [`nbase`](https://github.com/N2FlowJS/nbase) (Vector + BM25 hybrid database).

## Design Principles
1. **Pure C11, zero runtime deps** — compiles cleanly with `-Wall -Wextra -Wpedantic -Wshadow` on Linux (GCC/Clang) and Windows (MSVC/MinGW).
2. **Thread-safe & non-blocking** — each accepted HTTP connection runs in a detached worker thread; shared state is protected by dedicated mutexes (`cfg_mu`, `rl_mu`, `cache.mu`, `tracer.mu`, `prompts.mu`).
3. **Composable with `nbase`** — semantic caching and vector memory delegate to `nbase` over its REST API (`/api/search`, `/api/vectors`, `/health`) instead of reimplementing ANN indexes inside the gateway.
4. **Fail-safe defaults** — optional API key auth, automatic upstream fallback on `5xx`/network errors, per-provider circuit breaker, fixed-window rate limiter, and strict secret masking on inspection endpoints.

## Module Structure

```text
nflow/
├── CMakeLists.txt           # Build matrix (Release, ASan+UBSan, TSan, CTest)
├── ARCHITECTURE.md          # System structure & invariants (this file)
├── ROADMAP.md               # Major milestones & strict execution order
├── providers.conf.example   # Multi-provider routing config template
├── include/
│   └── nflow.h              # Public C11 library API & shared structs
├── src/
│   ├── json.{h,c}           # Minimal UTF-8 JSON parser, escaper & float arrays
│   ├── http.{h,c}           # POSIX/Winsock HTTP/1.1 client, server & CORS
│   ├── config.c             # Provider routing, env loader & file persistence
│   ├── cache.{h,c}          # Tier-1 exact TTL cache + Tier-2 nbase semantic cache
│   ├── trace.{h,c}          # Ring-buffer traces, avg/p95 stats, Prometheus & JSONL
│   ├── eval.{h,c}           # Versioned prompt store (TSV persist) & eval grader
│   ├── dashboard.h          # Embedded dark/light Control Plane web UI (<4KB chunks)
│   └── gateway.c            # Concurrent router, auth, rate limit, CB & REST APIs
├── apps/
│   └── nflowd.c             # Single-binary daemon CLI entrypoint
└── tests/
    └── test_nflow.c         # Unit & loopback HTTP integration suite
```

## Request Lifecycle (`POST /v1/chat/completions`)

```text
Client
  │
  ├─► 1. Auth guard (Bearer / X-API-Key if --api-key configured)
  ├─► 2. Rate limiter (fixed-window RPS -> 429 Retry-After: 1)
  ├─► 3. Exact cache (FNV-1a hash + TTL -> 200 HIT-EXACT)
  ├─► 4. Semantic cache (auto-embed -> nbase /api/search -> 200 HIT-SEMANTIC)
  ├─► 5. Router + Circuit Breaker (prefix match -> skip OPEN providers)
  ├─► 6. Upstream forward + fallback (retry secondary on network error / 5xx)
  ├─► 7. Cache store (exact + nbase semantic on 200 OK)
  └─► 8. Trace record (ring buffer, cost, Prometheus, optional JSONL sink)
```
