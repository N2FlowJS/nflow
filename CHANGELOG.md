# Changelog

All notable changes to `nflow` will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Testing
- Expand C11 regression test coverage in `tests/test_nflow.c` (`test_redact_metrics_and_budget_guardrail`) for:
  - PII/secret redaction edge cases (`nflow_redact_pii`: `NULL`/empty/zero-capacity guards, clean passthrough, `AIza`/`ghp_`/`sk-` keys, `Bearer [REDACTED]`, tagged subdomain emails, and hyphenated/spaced phone and card numbers).
  - Full Prometheus `/metrics` exposition format (semantic cache hits, cache misses, upstream errors, token counters, cost counter, latency gauges, and cache entry count).
  - Daily budget guardrail (`402 Payment Required`) enforcement for paid providers while preserving free-provider routing and accurate `/api/stats` and `/metrics` reporting.
