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
"$CLI_BIN" info --url "$URL" | grep -q '"version"'
"$CLI_BIN" config --url "$URL" | grep -q '"listen_port"'
"$CLI_BIN" stats --url "$URL" | grep -q '"total_requests"'
"$CLI_BIN" metrics --url "$URL" | grep -q 'nflow_requests_total'
"$CLI_BIN" providers --url "$URL" | grep -q '"items"'
"$CLI_BIN" providers-health --url "$URL" | grep -q '"items"'
"$CLI_BIN" reset-circuit ollama --url "$URL" >/dev/null
"$CLI_BIN" search-traces "hello world&x=1#frag" --url "$URL" | grep -q '"results"'
"$CLI_BIN" clear-cache --url "$URL" >/dev/null
"$CLI_BIN" clear-traces --url "$URL" >/dev/null

echo "nflow-cli live integration test passed (10/10 commands)"
