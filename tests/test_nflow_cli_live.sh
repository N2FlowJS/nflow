#!/usr/bin/env bash
set -euo pipefail

NFLOWD_BIN="${1:?nflowd binary path required}"
CLI_BIN="${2:?nflow-cli binary path required}"

PORT=18788
TMP_DIR="$(mktemp -d /tmp/nflow-cli-live.XXXXXX)"
cleanup() {
  if [[ -n "${PID:-}" ]]; then
    kill "$PID" 2>/dev/null || true
    wait "$PID" 2>/dev/null || true
  fi
  rm -rf "$TMP_DIR"
}
trap cleanup EXIT

"$NFLOWD_BIN" --port "$PORT" --prompts-file "$TMP_DIR/prompts.tsv" --trace-log "$TMP_DIR/traces.jsonl" >/dev/null 2>&1 &
PID=$!

READY=0
for _ in $(seq 1 50); do
  if "$CLI_BIN" health --url "http://127.0.0.1:$PORT" >/dev/null 2>&1; then
    READY=1
    break
  fi
  sleep 0.1
done
if [[ "$READY" -ne 1 ]]; then
  echo "nflowd did not become ready on port $PORT" >&2
  exit 1
fi

URL="http://127.0.0.1:$PORT"
check_cmd() {
  local needle="$1"
  shift
  local out
  if ! out="$("$CLI_BIN" "$@" --url "$URL" 2>&1)"; then
    echo "FAIL: nflow-cli $* failed: $out" >&2
    exit 1
  fi
  if [[ "$out" != *"$needle"* ]]; then
    echo "FAIL: nflow-cli $* missing '$needle': $out" >&2
    exit 1
  fi
}

check_cmd '"status"' health-full
check_cmd '"version"' info
check_cmd '"listen_port"' config
check_cmd '"total_requests"' stats
check_cmd 'nflow_requests_total' metrics
check_cmd '"items"' providers
check_cmd '"items"' providers-health
check_cmd '"reset":true' reset-circuit ollama
check_cmd '"name":"cli_test"' prompt-set cli_test 'Be "concise" & helpful'
check_cmd '"cli_test"' prompts
check_cmd '"system":"Be \"concise\" & helpful"' prompt-get cli_test
check_cmd '"deleted":1' prompt-delete cli_test
check_cmd_fail() {
  local needle="$1"
  shift
  local out rc=0
  out="$("$CLI_BIN" "$@" --url "$URL" 2>&1)" || rc=$?
  if [[ "$rc" -eq 0 ]]; then
    echo "FAIL: nflow-cli $* unexpectedly succeeded: $out" >&2
    exit 1
  fi
  if [[ "$out" != *"$needle"* ]]; then
    echo "FAIL: nflow-cli $* missing '$needle': $out" >&2
    exit 1
  fi
}
check_cmd '"added":true' provider-add cli_gw "http://127.0.0.1:9999/v1" --prefix gw- --prompt-cost 0.5 --completion-cost 1.5 --default
check_cmd '"cli_gw"' providers
check_cmd '"saved":true' providers-save "$TMP_DIR/saved_providers.conf"
if ! grep -q "cli_gw" "$TMP_DIR/saved_providers.conf"; then
  echo "FAIL: saved_providers.conf missing cli_gw" >&2
  exit 1
fi
check_cmd '"deleted":true' provider-delete cli_gw
check_cmd_fail '"provider not found"' provider-delete cli_gw
check_cmd_fail 'provider' reset-circuit 'missing prov&x=1#frag'
check_cmd_fail '"prompt not found"' prompt-get cli_test
check_cmd_fail '"prompt not found"' prompt-delete 'missing prompt&x=1#frag'
check_cmd_fail 'Invalid or too-large prompt payload' prompt-set '' 'ok'
check_cmd '"items"' traces
"$CLI_BIN" export-traces --url "$URL" >/dev/null
cat >"$TMP_DIR/suite.json" <<'EOF'
{"cases":[{"model":"m1","input":"hi","expected_contains":"ok"}]}
EOF
check_cmd '"pass_rate"' eval "$TMP_DIR/suite.json"
check_cmd '"total":1' eval-batch "$TMP_DIR/suite.json"
cat >"$TMP_DIR/suite_fail.json" <<'EOF'
{"cases":[{"model":"m1","input":"hi","expected_contains":"__nope__"}]}
EOF
check_cmd_fail 'Eval gate failed' eval "$TMP_DIR/suite_fail.json" --min-pass-rate 0.9
check_cmd_fail 'Eval gate failed' eval-batch "$TMP_DIR/suite_fail.json" --min-pass-rate 0.9
check_cmd '"winner"' compare 'm"1' 'm\2' 'hi "there"' 'ok'
# search-traces requires a live nbase backend; accept either results or offline backend error cleanly
SEARCH_OUT="$("$CLI_BIN" search-traces "hello world&x=1#frag" --url "$URL" 2>&1 || true)"
if [[ "$SEARCH_OUT" != *'"results"'* && "$SEARCH_OUT" != *'nbase trace search unavailable'* ]]; then
  echo "FAIL: nflow-cli search-traces unexpected output: $SEARCH_OUT" >&2
  exit 1
fi
check_cmd '"cleared":true' clear-cache
check_cmd '"cleared":true' clear-traces

kill "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null || true
PID=""

# Verify --api-key enforcement (valid key succeeds, wrong/missing key exits non-zero with unauthorized)
PORT_AUTH=18790
"$NFLOWD_BIN" --port "$PORT_AUTH" --api-key "cli-secret" --prompts-file "$TMP_DIR/prompts.tsv" --trace-log "$TMP_DIR/traces.jsonl" >/dev/null 2>&1 &
PID=$!
AUTH_READY=0
for _ in $(seq 1 50); do
  if "$CLI_BIN" health --url "http://127.0.0.1:$PORT_AUTH" >/dev/null 2>&1; then
    AUTH_READY=1
    break
  fi
  sleep 0.1
done
if [[ "$AUTH_READY" -ne 1 ]]; then
  echo "Authenticated nflowd did not become ready on port $PORT_AUTH" >&2
  exit 1
fi

URL="http://127.0.0.1:$PORT_AUTH"
check_cmd '"cleared":true' clear-cache --api-key "cli-secret"
check_cmd_fail 'unauthorized' clear-cache --api-key "wrong-secret"
check_cmd_fail 'unauthorized' clear-cache
check_cmd '"rate_limit_rps":75' config-set --rate-limit 75 --api-key "cli-secret"
check_cmd_fail 'unauthorized' config-set --rate-limit 10 --api-key "wrong-secret"
check_cmd_fail 'unauthorized' provider-add x_unauth "http://127.0.0.1:9999/v1" --api-key "wrong-secret"
check_cmd_fail 'unauthorized' providers-save "$TMP_DIR/unauth.conf"
check_cmd_fail 'unauthorized' provider-delete ollama
check_cmd_fail 'unauthorized' memory-recall "hi"
check_cmd_fail 'unauthorized' eval-batch "$TMP_DIR/suite.json"
check_cmd_fail 'unauthorized' clear-traces
check_cmd_fail 'unauthorized' reset-circuit ollama
check_cmd_fail 'unauthorized' prompt-set p s
check_cmd '"cleared":true' clear-traces --api-key "cli-secret"

kill "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null || true
PID=""

# Verify cache/rate-limit/timeout/budget flags and bracketed IPv6 --nbase-url via config
PORT_CFG=18791
"$NFLOWD_BIN" --port "$PORT_CFG" --cache-max 64 --cache-ttl 120 --rate-limit 50 \
  --timeout-ms 15000 --daily-budget-usd 2.5 --no-exact-cache \
  --nbase-url "http://[::1]:1307" \
  --prompts-file "$TMP_DIR/prompts.tsv" --trace-log "$TMP_DIR/traces.jsonl" >/dev/null 2>&1 &
PID=$!
CFG_READY=0
for _ in $(seq 1 50); do
  if "$CLI_BIN" health --url "http://127.0.0.1:$PORT_CFG" >/dev/null 2>&1; then
    CFG_READY=1
    break
  fi
  sleep 0.1
done
if [[ "$CFG_READY" -ne 1 ]]; then
  echo "Configured nflowd did not become ready on port $PORT_CFG" >&2
  exit 1
fi
URL="http://127.0.0.1:$PORT_CFG"
check_cmd '"cache_max_entries":64' config
check_cmd '"cache_ttl_sec":120' config
check_cmd '"enable_exact_cache":false' config
check_cmd '"enable_semantic_cache":true' config
check_cmd '"nbase_host":"::1"' config
check_cmd '"rate_limit_rps":50' config
check_cmd '"upstream_timeout_ms":15000' config
check_cmd '"daily_budget_usd":2.5000' config

# Live runtime update via nflow-cli config-set
check_cmd '"enable_exact_cache":true' config-set \
  --exact-cache true --semantic-cache false --semantic-threshold 0.91 \
  --cache-ttl 300 --rate-limit 120 --timeout-ms 8000 \
  --daily-budget-usd 9.25 --embed-model "text-embedding-3-large"
check_cmd '"enable_semantic_cache":false' config
check_cmd '"cache_ttl_sec":300' config
check_cmd '"rate_limit_rps":120' config
check_cmd '"upstream_timeout_ms":8000' config
check_cmd '"daily_budget_usd":9.2500' config
check_cmd '"embed_model":"text-embedding-3-large"' config

# Verify provider config round-trip: reload saved_providers.conf on a fresh nflowd instance
kill "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null || true
PID=""

PORT_RELOAD=18792
"$NFLOWD_BIN" --port "$PORT_RELOAD" --config "$TMP_DIR/saved_providers.conf" \
  --prompts-file "$TMP_DIR/prompts.tsv" --trace-log "$TMP_DIR/traces.jsonl" >/dev/null 2>&1 &
PID=$!
RELOAD_READY=0
for _ in $(seq 1 50); do
  if "$CLI_BIN" health --url "http://127.0.0.1:$PORT_RELOAD" >/dev/null 2>&1; then
    RELOAD_READY=1
    break
  fi
  sleep 0.1
done
if [[ "$RELOAD_READY" -ne 1 ]]; then
  echo "Reloaded nflowd did not become ready on port $PORT_RELOAD" >&2
  exit 1
fi
URL="http://127.0.0.1:$PORT_RELOAD"
check_cmd '"name":"cli_gw"' providers
check_cmd '"model_prefix":"gw-"' providers
check_cmd '"is_default":true' providers
check_cmd '"cost_per_1k_prompt":0.500000' providers
check_cmd '"cost_per_1k_completion":1.500000' providers
check_cmd 'nflow_cache_hits_total{tier="exact"}' metrics
check_cmd 'nflow_cache_hits_total{tier="semantic"}' metrics
check_cmd 'nflow_cache_misses_total' metrics
check_cmd 'nflow_upstream_errors_total' metrics
check_cmd 'nflow_rate_limited_total' metrics
check_cmd 'nflow_tokens_total{type="prompt"}' metrics
check_cmd 'nflow_tokens_total{type="completion"}' metrics
check_cmd '"reachable"' nbase-status
RECALL_OUT="$("$CLI_BIN" memory-recall 'hello "mcp"' --k 3 --url "$URL" 2>&1 || true)"
if [[ "$RECALL_OUT" != *'"results"'* && "$RECALL_OUT" != *'nbase'* ]]; then
  echo "FAIL: nflow-cli memory-recall unexpected output: $RECALL_OUT" >&2
  exit 1
fi

echo "nflow-cli live integration test passed (70/70 checks)"
