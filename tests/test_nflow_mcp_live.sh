#!/usr/bin/env bash
set -euo pipefail

NFLOWD_BIN="${1:?nflowd binary path required}"
MCP_BIN="${2:?nflow-mcp binary path required}"

PORT=18787
TMP_DIR="$(mktemp -d /tmp/nflow-mcp-live.XXXXXX)"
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
  if printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"nflow_health","arguments":{}}}\n' \
    | "$MCP_BIN" --url "http://127.0.0.1:$PORT" | grep -q '"isError":false'; then
    READY=1
    break
  fi
  sleep 0.1
done
if [[ "$READY" -ne 1 ]]; then
  echo "nflowd did not become ready on port $PORT" >&2
  exit 1
fi

OUT="$(printf '%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"nflow_health","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"nflow_stats","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"nflow_get_config","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"nflow_providers","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"nflow_list_prompts","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"nflow_save_prompt","arguments":{"name":"ci_prompt","system":"Be concise","user_template":"Hi"}}}' \
  '{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"nflow_list_prompts","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":13,"method":"tools/call","params":{"name":"nflow_get_prompt","arguments":{"name":"ci_prompt"}}}' \
  '{"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"nflow_delete_prompt","arguments":{"name":"ci_prompt"}}}' \
  '{"jsonrpc":"2.0","id":14,"method":"tools/call","params":{"name":"nflow_save_prompt","arguments":{"name":"mcp & prompt","system":"Quote \"ok\" & keep"}}}' \
  '{"jsonrpc":"2.0","id":15,"method":"tools/call","params":{"name":"nflow_get_prompt","arguments":{"name":"mcp & prompt"}}}' \
  '{"jsonrpc":"2.0","id":16,"method":"tools/call","params":{"name":"nflow_delete_prompt","arguments":{"name":"mcp & prompt"}}}' \
  '{"jsonrpc":"2.0","id":17,"method":"tools/call","params":{"name":"nflow_compare_models","arguments":{"model_a":"m\"a","model_b":"m\\b","input":"hi \"mcp\"","expected_contains":"ok"}}}' \
  '{"jsonrpc":"2.0","id":30,"method":"tools/call","params":{"name":"nflow_eval_batch","arguments":{"cases":[{"case_id":"c1","model":"default","input":"hi","expected_contains":"ok"},{"case_id":"c2","model":"default","input":"ping","expected_contains":"pong"}]}}}' \
  '{"jsonrpc":"2.0","id":31,"method":"tools/call","params":{"name":"nflow_eval_batch","arguments":{"suite_json":"{\"cases\":[{\"case_id\":\"s1\",\"model\":\"default\",\"input\":\"hello\",\"expected_contains\":\"world\"}]}"}}}' \
  '{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"nflow_list_traces","arguments":{"limit":5}}}' \
  '{"jsonrpc":"2.0","id":29,"method":"tools/call","params":{"name":"nflow_export_traces","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"nflow_clear_traces","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"nflow_clear_cache","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"nflow_get_info","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":18,"method":"tools/call","params":{"name":"nflow_set_config","arguments":{"enable_semantic_cache":false,"cache_ttl_sec":240,"rate_limit_rps":90,"daily_budget_usd":4.5}}}' \
  '{"jsonrpc":"2.0","id":19,"method":"tools/call","params":{"name":"nflow_add_provider","arguments":{"name":"mcp_gw","url":"http://127.0.0.1:19999/v1","model_prefix":"mcp-","cost_per_1k_prompt":0.25,"cost_per_1k_completion":0.75,"is_default":false}}}' \
  '{"jsonrpc":"2.0","id":22,"method":"tools/call","params":{"name":"nflow_providers","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":27,"method":"tools/call","params":{"name":"nflow_providers_health","arguments":{}}}' \
  "{\"jsonrpc\":\"2.0\",\"id\":28,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_save_providers\",\"arguments\":{\"path\":\"$TMP_DIR/saved_providers.conf\"}}}" \
  '{"jsonrpc":"2.0","id":23,"method":"tools/call","params":{"name":"nflow_delete_provider","arguments":{"name":"mcp_gw"}}}' \
  | "$MCP_BIN" --url "http://127.0.0.1:$PORT")"

ERR_COUNT="$(printf '%s\n' "$OUT" | grep -c '"isError":true' || true)"
OK_COUNT="$(printf '%s\n' "$OUT" | grep -c '"isError":false' || true)"
if [[ "$ERR_COUNT" -ne 0 || "$OK_COUNT" -ne 26 ]]; then
  echo "Expected 26 successful MCP calls, got ok=$OK_COUNT err=$ERR_COUNT" >&2
  echo "$OUT" >&2
  exit 1
fi
if ! printf '%s\n' "$OUT" | grep -q 'id":30.*total.*2'; then
  echo "Expected nflow_eval_batch cases call to report total 2: $OUT" >&2
  exit 1
fi
if ! printf '%s\n' "$OUT" | grep -q 'id":31.*total.*1'; then
  echo "Expected nflow_eval_batch suite_json call to report total 1: $OUT" >&2
  exit 1
fi
if ! printf '%s\n' "$OUT" | grep -q 'rate_limit_rps.*90'; then
  echo "Expected nflow_set_config to update rate_limit_rps to 90: $OUT" >&2
  exit 1
fi
if ! printf '%s\n' "$OUT" | grep -q 'mcp_gw'; then
  echo "Expected nflow_add_provider + nflow_providers to include mcp_gw: $OUT" >&2
  exit 1
fi
if ! printf '%s\n' "$OUT" | grep -q 'saved.*true' || [[ ! -f "$TMP_DIR/saved_providers.conf" ]]; then
  echo "Expected nflow_save_providers to write $TMP_DIR/saved_providers.conf: $OUT" >&2
  exit 1
fi

BAD_CFG_OUT="$(printf '%s\n' \
  '{"jsonrpc":"2.0","id":20,"method":"tools/call","params":{"name":"nflow_set_config","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":21,"method":"tools/call","params":{"name":"nflow_set_config","arguments":{"rate_limit_rps":-5}}}' \
  '{"jsonrpc":"2.0","id":24,"method":"tools/call","params":{"name":"nflow_delete_provider","arguments":{"name":"mcp_gw"}}}' \
  '{"jsonrpc":"2.0","id":25,"method":"tools/call","params":{"name":"nflow_add_provider","arguments":{"name":"bad_url","url":"ftp://example.com/v1"}}}' \
  '{"jsonrpc":"2.0","id":26,"method":"tools/call","params":{"name":"nflow_add_provider","arguments":{"name":"bad_cost","url":"http://127.0.0.1:19999/v1","cost_per_1k_prompt":-1}}}' \
  '{"jsonrpc":"2.0","id":32,"method":"tools/call","params":{"name":"nflow_eval_batch","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":33,"method":"tools/call","params":{"name":"nflow_eval_batch","arguments":{"cases":[]}}}' \
  '{"jsonrpc":"2.0","id":34,"method":"tools/call","params":{"name":"nflow_eval_batch","arguments":{"suite_json":"not-json"}}}' \
  '{"jsonrpc":"2.0","id":35,"method":"tools/call","params":{"name":"nflow_eval_batch","arguments":{"cases":"invalid"}}}' \
  | "$MCP_BIN" --url "http://127.0.0.1:$PORT")"
BAD_ERR_COUNT="$(printf '%s\n' "$BAD_CFG_OUT" | grep -c '"isError":true' || true)"
if [[ "$BAD_ERR_COUNT" -ne 9 ]]; then
  echo "Expected 9 validation/not-found errors from MCP calls, got $BAD_ERR_COUNT: $BAD_CFG_OUT" >&2
  exit 1
fi

kill "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null || true
PID=""

# Verify --api-key authentication and trailing-slash --url on protected nflowd
PORT_AUTH=18789
"$NFLOWD_BIN" --port "$PORT_AUTH" --api-key "mcp-secret" --prompts-file "$TMP_DIR/prompts.tsv" --trace-log "$TMP_DIR/traces.jsonl" >/dev/null 2>&1 &
PID=$!
AUTH_READY=0
for _ in $(seq 1 50); do
  if printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"nflow_clear_cache","arguments":{}}}\n' \
    | "$MCP_BIN" --url "http://127.0.0.1:$PORT_AUTH/" --api-key "mcp-secret" | grep -q '"isError":false'; then
    AUTH_READY=1
    break
  fi
  sleep 0.1
done
if [[ "$AUTH_READY" -ne 1 ]]; then
  echo "Authenticated nflowd did not become ready on port $PORT_AUTH" >&2
  exit 1
fi

UNAUTH_OUT="$(printf '%s\n' \
  '{"jsonrpc":"2.0","id":99,"method":"tools/call","params":{"name":"nflow_clear_cache","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":100,"method":"tools/call","params":{"name":"nflow_set_config","arguments":{"rate_limit_rps":50}}}' \
  '{"jsonrpc":"2.0","id":101,"method":"tools/call","params":{"name":"nflow_add_provider","arguments":{"name":"unauth_gw","url":"http://127.0.0.1:19999/v1"}}}' \
  '{"jsonrpc":"2.0","id":102,"method":"tools/call","params":{"name":"nflow_delete_provider","arguments":{"name":"unauth_gw"}}}' \
  "{\"jsonrpc\":\"2.0\",\"id\":103,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_save_providers\",\"arguments\":{\"path\":\"$TMP_DIR/unauth_providers.conf\"}}}" \
  '{"jsonrpc":"2.0","id":108,"method":"tools/call","params":{"name":"nflow_reset_circuit","arguments":{"name":"unauth_gw"}}}' \
  '{"jsonrpc":"2.0","id":109,"method":"tools/call","params":{"name":"nflow_eval_batch","arguments":{"cases":[{"case_id":"u1","model":"default","input":"hi","expected_contains":"ok"}]}}}' \
  '{"jsonrpc":"2.0","id":110,"method":"tools/call","params":{"name":"nflow_clear_traces","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":111,"method":"tools/call","params":{"name":"nflow_save_prompt","arguments":{"name":"unauth_prompt","system":"Be concise"}}}' \
  '{"jsonrpc":"2.0","id":112,"method":"tools/call","params":{"name":"nflow_delete_prompt","arguments":{"name":"unauth_prompt"}}}' \
  | "$MCP_BIN" --url "http://127.0.0.1:$PORT_AUTH/")"
UNAUTH_ERR_COUNT="$(printf '%s\n' "$UNAUTH_OUT" | grep -c '"isError":true' || true)"
UNAUTH_MSG_COUNT="$(printf '%s\n' "$UNAUTH_OUT" | grep -c 'unauthorized' || true)"
if [[ "$UNAUTH_ERR_COUNT" -ne 10 || "$UNAUTH_MSG_COUNT" -ne 10 ]]; then
  echo "Expected 10 missing --api-key unauthorized rejections, got err=$UNAUTH_ERR_COUNT msg=$UNAUTH_MSG_COUNT: $UNAUTH_OUT" >&2
  exit 1
fi

WRONG_KEY_OUT="$(printf '%s\n' \
  '{"jsonrpc":"2.0","id":104,"method":"tools/call","params":{"name":"nflow_set_config","arguments":{"rate_limit_rps":50}}}' \
  '{"jsonrpc":"2.0","id":105,"method":"tools/call","params":{"name":"nflow_add_provider","arguments":{"name":"wrong_gw","url":"http://127.0.0.1:19999/v1"}}}' \
  '{"jsonrpc":"2.0","id":106,"method":"tools/call","params":{"name":"nflow_delete_provider","arguments":{"name":"wrong_gw"}}}' \
  "{\"jsonrpc\":\"2.0\",\"id\":107,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_save_providers\",\"arguments\":{\"path\":\"$TMP_DIR/wrong_providers.conf\"}}}" \
  '{"jsonrpc":"2.0","id":113,"method":"tools/call","params":{"name":"nflow_reset_circuit","arguments":{"name":"wrong_gw"}}}' \
  '{"jsonrpc":"2.0","id":114,"method":"tools/call","params":{"name":"nflow_eval_batch","arguments":{"cases":[{"case_id":"w1","model":"default","input":"hi","expected_contains":"ok"}]}}}' \
  '{"jsonrpc":"2.0","id":115,"method":"tools/call","params":{"name":"nflow_clear_traces","arguments":{}}}' \
  '{"jsonrpc":"2.0","id":116,"method":"tools/call","params":{"name":"nflow_save_prompt","arguments":{"name":"wrong_prompt","system":"Be concise"}}}' \
  '{"jsonrpc":"2.0","id":117,"method":"tools/call","params":{"name":"nflow_delete_prompt","arguments":{"name":"wrong_prompt"}}}' \
  | "$MCP_BIN" --url "http://127.0.0.1:$PORT_AUTH/" --api-key "wrong-secret")"
WRONG_ERR_COUNT="$(printf '%s\n' "$WRONG_KEY_OUT" | grep -c '"isError":true' || true)"
WRONG_MSG_COUNT="$(printf '%s\n' "$WRONG_KEY_OUT" | grep -c 'unauthorized' || true)"
if [[ "$WRONG_ERR_COUNT" -ne 9 || "$WRONG_MSG_COUNT" -ne 9 ]]; then
  echo "Expected 9 wrong --api-key unauthorized rejections, got err=$WRONG_ERR_COUNT msg=$WRONG_MSG_COUNT: $WRONG_KEY_OUT" >&2
  exit 1
fi

echo "nflow-mcp live integration test passed (26/26 calls + 9 error checks + 19 auth checks)"
