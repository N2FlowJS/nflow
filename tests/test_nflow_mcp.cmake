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

# Expect protocolVersion, ping result, 15 tools, unknown tool error, and -32601 error
if(NOT MCP_OUT MATCHES "\"protocolVersion\":\"2024-11-05\"")
  message(FATAL_ERROR "Missing protocolVersion in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":2,\"result\":\\{\\}")
  message(FATAL_ERROR "Missing ping response in output:\n${MCP_OUT}")
endif()
string(REGEX MATCHALL "\"name\":\"nflow_[^\"]+\"" TOOL_MATCHES "${MCP_OUT}")
list(LENGTH TOOL_MATCHES TOOL_COUNT)
if(NOT TOOL_COUNT EQUAL 15)
  message(FATAL_ERROR "Expected 15 MCP tools, got ${TOOL_COUNT}:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":4,\"result\":\\{\"content\":\\[\\{\"type\":\"text\",\"text\":\"Unknown tool\"\\}\\],\"isError\":true\\}")
  message(FATAL_ERROR "Missing unknown tool error response in output:\n${MCP_OUT}")
endif()
if(NOT MCP_OUT MATCHES "\"id\":5,\"error\":\\{\"code\":-32601")
  message(FATAL_ERROR "Missing -32601 method-not-found response in output:\n${MCP_OUT}")
endif()

message(STATUS "nflow-mcp smoke test passed (${VER_OUT}, ${TOOL_COUNT} tools)")
