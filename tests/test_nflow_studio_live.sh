#!/usr/bin/env bash
set -euo pipefail

NFLOWD_BIN="${1:?nflowd binary path required}"
STUDIO_BIN="${2:?nflow-studio binary path required}"

PORT=18796
"$NFLOWD_BIN" --host 127.0.0.1 --port "$PORT" --api-key "studio-live-secret" --no-exact-cache >/dev/null 2>&1 &
PID=$!
cleanup() {
  kill "$PID" 2>/dev/null || true
  wait "$PID" 2>/dev/null || true
}
trap cleanup EXIT

READY=0
for _ in $(seq 1 50); do
  if "$STUDIO_BIN" --url "http://127.0.0.1:$PORT" --api-key "studio-live-secret" --dump-status | grep -q '"online":true'; then
    READY=1
    break
  fi
  sleep 0.1
done
if [[ "$READY" -ne 1 ]]; then
  echo "nflowd did not respond cleanly to nflow-studio --dump-status" >&2
  exit 1
fi

AUTH_JSON="$("$STUDIO_BIN" --url "http://127.0.0.1:$PORT" --api-key "studio-live-secret" --dump-status)"
for pat in '"name":"nflow-studio"' '"auth_configured":true' '"online":true' '"providers":1' '"enable_exact_cache":false'; do
  if [[ "$AUTH_JSON" != *"$pat"* ]]; then
    echo "Expected $pat in authenticated nflow-studio status: $AUTH_JSON" >&2
    exit 1
  fi
done

ENV_JSON="$(NFLOW_URL="http://127.0.0.1:$PORT" NFLOW_API_KEY="studio-live-secret" "$STUDIO_BIN" --dump-status)"
for pat in '"auth_configured":true' '"online":true' '"enable_exact_cache":false'; do
  if [[ "$ENV_JSON" != *"$pat"* ]]; then
    echo "Expected $pat via NFLOW_URL/NFLOW_API_KEY env fallback: $ENV_JSON" >&2
    exit 1
  fi
done

echo "nflow-studio live integration test passed (2/2 calls)"
