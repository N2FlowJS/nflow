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
cat >"$TMP_DIR/suite_fail.json" <<'EOF'
{"cases":[{"model":"m1","input":"hi","expected_contains":"__nope__"}]}
EOF
check_cmd_fail 'Eval gate failed' eval "$TMP_DIR/suite_fail.json" --min-pass-rate 0.9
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

# Verify nflowd rejects invalid/out-of-range CLI arguments cleanly
for bad_args in "--port 70000" "--port 0" "--port" "--upstream not-a-url" "--semantic-threshold 1.5"; do
  # shellcheck disable=SC2086
  if "$NFLOWD_BIN" $bad_args >/dev/null 2>&1; then
    echo "FAIL: nflowd unexpectedly accepted: $bad_args" >&2
    exit 1
  fi
done

echo "nflow-cli live integration test passed (28/28 checks)"
