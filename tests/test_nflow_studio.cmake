if(NOT DEFINED PROG)
  message(FATAL_ERROR "PROG must be defined")
endif()

execute_process(COMMAND "${PROG}" --version RESULT_VARIABLE RC_VER OUTPUT_VARIABLE OUT_VER OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT RC_VER EQUAL 0 OR NOT OUT_VER MATCHES "^nflow-studio ")
  message(FATAL_ERROR "nflow-studio --version failed (${RC_VER}): ${OUT_VER}")
endif()

execute_process(COMMAND "${PROG}" --help RESULT_VARIABLE RC_HELP OUTPUT_VARIABLE OUT_HELP)
if(NOT RC_HELP EQUAL 0 OR NOT OUT_HELP MATCHES "Usage:")
  message(FATAL_ERROR "nflow-studio --help failed (${RC_HELP}): ${OUT_HELP}")
endif()

# Offline --dump-status default endpoint
execute_process(COMMAND "${PROG}" --url "http://127.0.0.1:18799" --dump-status RESULT_VARIABLE RC_OFF OUTPUT_VARIABLE OUT_OFF)
if(NOT RC_OFF EQUAL 0)
  message(FATAL_ERROR "nflow-studio offline --dump-status failed (${RC_OFF}): ${OUT_OFF}")
endif()
string(JSON OFF_NAME GET "${OUT_OFF}" "name")
string(JSON OFF_NUI_TYPE TYPE "${OUT_OFF}" "nui")
string(JSON OFF_HOST GET "${OUT_OFF}" "host")
string(JSON OFF_PORT GET "${OUT_OFF}" "port")
string(JSON OFF_ONLINE GET "${OUT_OFF}" "online")
string(JSON OFF_AUTH GET "${OUT_OFF}" "auth_configured")
if(NOT OFF_NAME STREQUAL "nflow-studio" OR NOT OFF_NUI_TYPE STREQUAL "BOOLEAN" OR NOT OFF_HOST STREQUAL "127.0.0.1" OR NOT OFF_PORT EQUAL 18799 OR NOT OFF_ONLINE STREQUAL "OFF" OR NOT OFF_AUTH STREQUAL "OFF")
  message(FATAL_ERROR "Unexpected offline status JSON: ${OUT_OFF}")
endif()

# IPv6 + --api-key offline --dump-status
execute_process(COMMAND "${PROG}" --url "http://[::1]:18798" --api-key "studio-secret" --dump-status RESULT_VARIABLE RC_V6 OUTPUT_VARIABLE OUT_V6)
if(NOT RC_V6 EQUAL 0)
  message(FATAL_ERROR "nflow-studio IPv6 --dump-status failed (${RC_V6}): ${OUT_V6}")
endif()
string(JSON V6_HOST GET "${OUT_V6}" "host")
string(JSON V6_PORT GET "${OUT_V6}" "port")
string(JSON V6_AUTH GET "${OUT_V6}" "auth_configured")
if(NOT V6_HOST STREQUAL "::1" OR NOT V6_PORT EQUAL 18798 OR NOT V6_AUTH STREQUAL "ON")
  message(FATAL_ERROR "Unexpected IPv6 status JSON: ${OUT_V6}")
endif()

# Strict validation rejections
foreach(bad_url "not-a-url" "http://127.0.0.1:70000" "")
  execute_process(COMMAND "${PROG}" --url "${bad_url}" RESULT_VARIABLE RC_BU ERROR_VARIABLE ERR_BU)
  if(RC_BU EQUAL 0 OR NOT ERR_BU MATCHES "Invalid --url")
    message(FATAL_ERROR "Expected invalid --url rejection for '${bad_url}': ${RC_BU} ${ERR_BU}")
  endif()
endforeach()

execute_process(COMMAND "${PROG}" --url RESULT_VARIABLE RC_MU ERROR_VARIABLE ERR_MU)
if(RC_MU EQUAL 0 OR NOT ERR_MU MATCHES "Missing value for --url")
  message(FATAL_ERROR "Expected missing --url rejection: ${RC_MU} ${ERR_MU}")
endif()

execute_process(COMMAND "${PROG}" --api-key RESULT_VARIABLE RC_MK ERROR_VARIABLE ERR_MK)
if(RC_MK EQUAL 0 OR NOT ERR_MK MATCHES "Missing value for --api-key")
  message(FATAL_ERROR "Expected missing --api-key rejection: ${RC_MK} ${ERR_MK}")
endif()

execute_process(COMMAND "${PROG}" --api-key "" RESULT_VARIABLE RC_EK ERROR_VARIABLE ERR_EK)
if(RC_EK EQUAL 0 OR NOT ERR_EK MATCHES "Empty --api-key")
  message(FATAL_ERROR "Expected empty --api-key rejection: ${RC_EK} ${ERR_EK}")
endif()

execute_process(COMMAND "${PROG}" --unknown-flag RESULT_VARIABLE RC_UF ERROR_VARIABLE ERR_UF)
if(RC_UF EQUAL 0 OR NOT ERR_UF MATCHES "Unknown option")
  message(FATAL_ERROR "Expected unknown option rejection: ${RC_UF} ${ERR_UF}")
endif()

execute_process(COMMAND "${PROG}" "extra-arg" RESULT_VARIABLE RC_EA ERROR_VARIABLE ERR_EA)
if(RC_EA EQUAL 0 OR NOT ERR_EA MATCHES "Unexpected argument")
  message(FATAL_ERROR "Expected unexpected argument rejection: ${RC_EA} ${ERR_EA}")
endif()

execute_process(
  COMMAND ${CMAKE_COMMAND} -E env "NFLOW_URL=bad://host" "${PROG}" --dump-status
  RESULT_VARIABLE RC_EURL ERROR_VARIABLE ERR_EURL
)
if(RC_EURL EQUAL 0 OR NOT ERR_EURL MATCHES "Invalid NFLOW_URL")
  message(FATAL_ERROR "Expected invalid NFLOW_URL rejection: ${RC_EURL} ${ERR_EURL}")
endif()

message(STATUS "nflow-studio smoke test passed (${OUT_VER})")
