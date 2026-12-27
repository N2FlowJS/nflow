# Changelog

All notable changes to `nflow` will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- **`nflow-cli` `prompt-set`, `prompt-get` & `prompt-delete` commands (`apps/nflow_cli.c`, `tests/test_nflow_cli_live.sh`)**: Added prompt lifecycle CLI subcommands using `nflow_json_escape()` with truncation checking for `POST /api/prompts` and RFC 3986 `url_encode_component()` for `GET`/`DELETE /api/prompts/<name>`, verified end-to-end in `nflow_cli_live` (20/20 checks including `health-full`, `export-traces`, `reset-circuit` 200/404, `eval --min-pass-rate` gate failure, and `clear-cache`/`clear-traces`).
- **Shared `nui` Design System Integration (`CMakeLists.txt`, `apps/linux-studio/components/ui.hpp`, `apps/win-studio/components/ui.hpp`)**: Auto-detect sibling `../nui/include` (or `NFLOW_NUI_INCLUDE_DIR`) when building `nflow-studio`; reuse `nui::gtk3::register_disk_fonts("nflow")` on Linux GTK3 and `nui_tokens.h` (`nui_palette_light()` / `nui_palette_dark()`) on Win32 while keeping standalone fallbacks intact for isolated CI builds.
- **`nflow-cli` `metrics` & `providers-health` commands (`apps/nflow_cli.c`, `tests/test_nflow_cli.cmake`, `tests/test_nflow_cli_live.sh`)**: Added Prometheus scrape (`GET /metrics`) and live provider health probe (`GET /api/providers/health`) CLI commands, plus live loopback CTest (`nflow_cli_live`, 10/10 commands).

### Fixed
- **Strict `--url` & `--api-key` Validation in `nflow-mcp` (`apps/nflow_mcp.c`, `tests/test_nflow_mcp.cmake`, `tests/test_nflow_mcp_live.sh`)**: Validate `NFLOW_URL` and `--url` via `nflow_parse_http_url()` (and reject dangling `--url` / `--api-key` arguments) instead of silently falling back to `127.0.0.1:8787`, and verify authenticated vs unauthorized `nflow_clear_cache` calls and trailing-slash `--url` in `nflow_mcp_live`.
- **Bracketed IPv6 & Strict Port URL Parsing (`src/http.c`, `tests/test_nflow.c`, `tests/test_nflow_cli.cmake`)**: Fixed `nflow_parse_http_url()` to strip `[` `]` brackets for RFC 3986 IPv6 literals (e.g. `http://[::1]:8787/health`, `https://[::1]/v1` defaulting to `443`, `https://[2001:db8::1]:8443`) and added `parse_strict_port()` to reject explicit invalid/empty/out-of-range ports (`:0`, `:65536`, `:70000`, `:abc`, `:`), with expanded `test_parse_http_url_ipv6` and `nflow_cli_smoke` (`--url` port/IPv6 rejections).
- **IPv6 & Strict `bind_host` Validation (`src/gateway.c`, `tests/test_nflow.c`)**: Updated `nflow_gateway_serve()` to support binding IPv6 literals (e.g. `::1`, `::`) via `AF_INET6`/`sockaddr_storage` and return `NFLOW_ERR_INVALID` for invalid non-IP `bind_host` strings instead of silently falling back to `127.0.0.1` (empty `bind_host` still defaults to `127.0.0.1`), with `test_gateway_bind_host_ipv6_and_invalid`.
- **Android NDK CMake Guard (`CMakeLists.txt`)**: Skip desktop GTK3/Win32 `nflow_studio` cleanly when `ANDROID` is defined (`NFLOW_BUILD_STUDIO AND NOT ANDROID`) with a status message.
- **`nflow-cli` `prompt-set` & `compare` truncation/validation (`apps/nflow_cli.c`, `tests/test_nflow_cli.cmake`, `tests/test_nflow_cli_live.sh`)**: Added shared `json_escape_exact()` guard accounting for `nflow_json_escape()`'s `j + 6 < dst_cap` bound so neither `prompt-set` nor `compare` silently truncates expanded JSON strings or accepts empty `name`/`model_a`/`model_b`; expanded `nflow_cli_smoke` (including `reset-circuit ""`, URL-encoded `search-traces` overflow, missing `eval` suite file, and invalid `--url`) and `nflow_cli_live`.
- **Win32 Studio `primary` Token Sync (`apps/win-studio/components/ui.hpp`, `apps/win-studio/main.hpp`)**: Added `Theme::primary` sourced from `nui_tokens.h` (`#0369a1` dark / `#0b3c78` light, with matching standalone fallback) while keeping the brand stripe `Theme::navy` (`#0b3c78`), and updated the dark `DEFAULT` provider badge border to use `t.primary`.
- **Linux Studio dark primary WCAG AA color (`apps/linux-studio/components/ui.hpp`)**: Synced `window.nb-dark .nb-btn-primary` from `#0284c7` to `#0369a1` (`5.93:1` against `#ffffff`) to match `nui` WCAG 2.1 AA 14/14 contrast.
- **`nflow-cli compare` JSON escaping & truncation guard (`apps/nflow_cli.c`, `tests/test_nflow.c`, `tests/test_nflow_cli_live.sh`)**: Escaped `model_a` and `model_b` via `nflow_json_escape()`, expanded the request buffer with truncation checking, and added `test_eval_batch_and_compare_json` covering `/api/evals/batch` and escaped `/api/evals/compare`.
- **`nflow-cli` URL percent-encoding (`apps/nflow_cli.c`)**: Added RFC 3986 `url_encode_component()` for `search-traces <query>` and `reset-circuit <name>` so spaces, `&`, `#`, `+`, and special characters are safely encoded with bounds checking.

### Testing
- Expand C11 regression test coverage in `tests/test_nflow.c` (`test_redact_metrics_and_budget_guardrail`) for:
  - PII/secret redaction edge cases (`nflow_redact_pii`: `NULL`/empty/zero-capacity guards, clean passthrough, `AIza`/`ghp_`/`sk-` keys, `Bearer [REDACTED]`, tagged subdomain emails, and hyphenated/spaced phone and card numbers).
  - Full Prometheus `/metrics` exposition format (semantic cache hits, cache misses, upstream errors, token counters, cost counter, latency gauges, and cache entry count).
  - Daily budget guardrail (`402 Payment Required`) enforcement for paid providers while preserving free-provider routing and accurate `/api/stats` and `/metrics` reporting.
