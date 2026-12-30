if(NOT DEFINED PROG)
  message(FATAL_ERROR "PROG is required")
endif()

execute_process(
  COMMAND "${PROG}" --version
  OUTPUT_VARIABLE VER_OUT
  RESULT_VARIABLE VER_RC
  OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(NOT VER_RC EQUAL 0)
  message(FATAL_ERROR "nflow-mcp --version failed with exit code ${VER_RC}")
endif()
if(NOT VER_OUT MATCHES "^nflow-mcp ")
  message(FATAL_ERROR "Unexpected --version output: ${VER_OUT}")
endif()

set(REQ_FILE "${CMAKE_CURRENT_BINARY_DIR}/nflow_mcp_smoke_req.jsonl")
file(WRITE "${REQ_FILE}"
  "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{}}\n"
  "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\"}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/list\"}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_nonexistent\",\"arguments\":{}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_get_prompt\",\"arguments\":{}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_save_prompt\",\"arguments\":{\"name\":\"\",\"system\":\"ok\"}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_memory_recall\",\"arguments\":{\"query\":\"\"}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_add_provider\",\"arguments\":{\"name\":\"bad\",\"url\":\"ftp://invalid\"}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_delete_provider\",\"arguments\":{}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_eval_batch\",\"arguments\":{}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_eval_batch\",\"arguments\":{\"cases\":[]}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_reset_circuit\",\"arguments\":{\"name\":\"\"}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_reset_circuit\",\"arguments\":{}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_search_traces\",\"arguments\":{\"query\":\"\"}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_search_traces\",\"arguments\":{}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_run_eval\",\"arguments\":{\"input\":\"\"}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_run_eval\",\"arguments\":{}}}\n"
  "{\"jsonrpc\":\"2.0\",\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_nonexistent\",\"arguments\":{\"id\":999}}}\n"
  "{\"jsonrpc\":\"2.0\",\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_nonexistent\",\"arguments\":{\"id\":888,\"note\":\"\\\"id\\\":777\"}},\"id\":42}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":\"req-\\\"quoted\\\"\",\"method\":\"ping\"}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":43,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_nonexistent\",\"arguments\":\"bad\"}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":44,\"method\":\"tools/call\",\"params\":\"bad\"}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":45,\"params\":{\"method\":\"ping\"}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"unknown/method\"}\n"
)

execute_process(
  COMMAND "${PROG}"
  INPUT_FILE "${REQ_FILE}"
  OUTPUT_VARIABLE MCP_OUT
  RESULT_VARIABLE MCP_RC
)
file(REMOVE "${REQ_FILE}")

if(NOT MCP_RC EQUAL 0)
  message(FATAL_ERROR "nflow-mcp exited with code ${MCP_RC}")
endif()

# Expect protocolVersion, ping result, 25 tools, unknown tool error, and -32601 error
if(NOT MCP_OUT MATCHES "\"protocolVersion\":\"2024-11-05\"")
  message(FATAL_ERROR "Missing protocolVersion in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":2,\"result\":\\{\\}")
  message(FATAL_ERROR "Missing ping response in output:\n${MCP_OUT}")
endif()
string(REGEX MATCHALL "\"name\":\"nflow_[^\"]+\"" TOOL_MATCHES "${MCP_OUT}")
list(LENGTH TOOL_MATCHES TOOL_COUNT)
if(NOT TOOL_COUNT EQUAL 25)
  message(FATAL_ERROR "Expected 25 MCP tools, got ${TOOL_COUNT}:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"name\":\"nflow_eval_batch\"")
  message(FATAL_ERROR "Missing nflow_eval_batch in tools/list:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"name\":\"nflow_export_traces\"")
  message(FATAL_ERROR "Missing nflow_export_traces in tools/list:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"name\":\"nflow_providers_health\"")
  message(FATAL_ERROR "Missing nflow_providers_health in tools/list:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"name\":\"nflow_add_provider\"")
  message(FATAL_ERROR "Missing nflow_add_provider in tools/list:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"name\":\"nflow_delete_provider\"")
  message(FATAL_ERROR "Missing nflow_delete_provider in tools/list:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"name\":\"nflow_save_providers\"")
  message(FATAL_ERROR "Missing nflow_save_providers in tools/list:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"name\":\"nflow_set_config\"")
  message(FATAL_ERROR "Missing nflow_set_config in tools/list:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":4,\"result\":\\{\"content\":\\[\\{\"type\":\"text\",\"text\":\"Unknown tool\"\\}\\],\"isError\":true\\}")
  message(FATAL_ERROR "Missing unknown tool error response in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":5,\"error\":\\{\"code\":-32601")
  message(FATAL_ERROR "Missing -32601 method-not-found response in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":6,.*Invalid or missing prompt name")
  message(FATAL_ERROR "Missing empty prompt name rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":7,.*Invalid or too-large prompt payload")
  message(FATAL_ERROR "Missing invalid prompt payload rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":8,.*Invalid or too-large recall query")
  message(FATAL_ERROR "Missing empty recall query rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":9,.*Invalid or missing provider URL")
  message(FATAL_ERROR "Missing invalid provider URL rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":10,.*Invalid or missing provider name")
  message(FATAL_ERROR "Missing empty provider name rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":11,.*Provide a non-empty cases array or suite_json string")
  message(FATAL_ERROR "Missing empty nflow_eval_batch rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":12,.*Invalid or empty eval batch payload")
  message(FATAL_ERROR "Missing empty cases array rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":13,.*Invalid or missing provider name")
  message(FATAL_ERROR "Missing empty nflow_reset_circuit name rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":14,.*Invalid or missing provider name")
  message(FATAL_ERROR "Missing missing nflow_reset_circuit name rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":15,.*Invalid or missing search query")
  message(FATAL_ERROR "Missing empty nflow_search_traces query rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":16,.*Invalid or missing search query")
  message(FATAL_ERROR "Missing missing nflow_search_traces query rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":17,.*Invalid or too-large eval payload")
  message(FATAL_ERROR "Missing empty nflow_run_eval input rejection in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":18,.*Invalid or too-large eval payload")
  message(FATAL_ERROR "Missing missing nflow_run_eval input rejection in output:\n${MCP_OUT}")
endif()
if(MCP_OUT MATCHES "\"id\":999" OR MCP_OUT MATCHES "\"id\":888" OR MCP_OUT MATCHES "\"id\":777")
  message(FATAL_ERROR "Nested id leaked into JSON-RPC response:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":42,\"result\":\\{\"content\":\\[\\{\"type\":\"text\",\"text\":\"Unknown tool\"\\}\\],\"isError\":true\\}")
  message(FATAL_ERROR "Missing top-level id=42 response after nested id:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":\"req-\\\\\"quoted\\\\\"\",\"result\":\\{\\}")
  message(FATAL_ERROR "Missing escaped-quote string id ping response:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":43,.*Invalid arguments object")
  message(FATAL_ERROR "Missing non-object arguments rejection:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":44,.*Missing tool name")
  message(FATAL_ERROR "Missing non-object params rejection:\n${MCP_OUT}")
endif()
if(MCP_OUT MATCHES "\"id\":45")
  message(FATAL_ERROR "Nested method leaked into top-level dispatch:\n${MCP_OUT}")
endif()

# Verify oversized request line returns -32600 without corrupting the following request
string(REPEAT "a" 66000 LONG_PAD)
set(BIG_FILE "${CMAKE_CURRENT_BINARY_DIR}/nflow_mcp_big_req.jsonl")
file(WRITE "${BIG_FILE}"
  "{\"jsonrpc\":\"2.0\",\"id\":100,\"method\":\"tools/call\",\"params\":{\"name\":\"nflow_save_prompt\",\"arguments\":{\"name\":\"big\",\"system\":\"${LONG_PAD}\"}}}\n"
  "{\"jsonrpc\":\"2.0\",\"id\":101,\"method\":\"ping\"}\n"
)
execute_process(
  COMMAND "${PROG}"
  INPUT_FILE "${BIG_FILE}"
  OUTPUT_VARIABLE BIG_OUT
  RESULT_VARIABLE BIG_RC
)
file(REMOVE "${BIG_FILE}")
if(NOT BIG_RC EQUAL 0)
  message(FATAL_ERROR "nflow-mcp exited with code ${BIG_RC} on oversized line")
endif()
if(NOT BIG_OUT MATCHES "\"id\":null,\"error\":\\{\"code\":-32600,\"message\":\"Request too large\"\\}")
  message(FATAL_ERROR "Missing -32600 oversized-line error:\n${BIG_OUT}")
endif()
if(NOT BIG_OUT MATCHES "\"id\":101,\"result\":\\{\\}")
  message(FATAL_ERROR "Missing recovery ping after oversized line:\n${BIG_OUT}")
endif()

execute_process(COMMAND "${PROG}" --url "http://" RESULT_VARIABLE BAD_URL_RC ERROR_VARIABLE BAD_URL_ERR)
if(BAD_URL_RC EQUAL 0 OR NOT BAD_URL_ERR MATCHES "Invalid --url")
  message(FATAL_ERROR "Expected invalid --url rejection: ${BAD_URL_RC} ${BAD_URL_ERR}")
endif()

execute_process(COMMAND "${PROG}" --url "http://127.0.0.1:70000" RESULT_VARIABLE BAD_PORT_RC ERROR_VARIABLE BAD_PORT_ERR)
if(BAD_PORT_RC EQUAL 0 OR NOT BAD_PORT_ERR MATCHES "Invalid --url")
  message(FATAL_ERROR "Expected out-of-range --url port rejection: ${BAD_PORT_RC} ${BAD_PORT_ERR}")
endif()

execute_process(COMMAND "${PROG}" --api-key RESULT_VARIABLE MISS_KEY_RC ERROR_VARIABLE MISS_KEY_ERR)
if(MISS_KEY_RC EQUAL 0 OR NOT MISS_KEY_ERR MATCHES "Missing value for --api-key")
  message(FATAL_ERROR "Expected missing --api-key value rejection: ${MISS_KEY_RC} ${MISS_KEY_ERR}")
endif()

message(STATUS "nflow-mcp smoke test passed (${VER_OUT}, ${TOOL_COUNT} tools)")
