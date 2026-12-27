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
  message(FATAL_ERROR "nflow-cli --version failed with exit code ${VER_RC}")
endif()
if(NOT VER_OUT MATCHES "^nflow-cli ")
  message(FATAL_ERROR "Unexpected --version output: ${VER_OUT}")
endif()

execute_process(
  COMMAND "${PROG}" --help
  OUTPUT_VARIABLE HELP_OUT
  RESULT_VARIABLE HELP_RC
)
if(NOT HELP_RC EQUAL 0)
  message(FATAL_ERROR "nflow-cli --help failed with exit code ${HELP_RC}")
endif()
foreach(CMD health health-full info config stats metrics providers providers-health reset-circuit prompts traces search-traces export-traces clear-traces clear-cache eval compare)
  if(NOT HELP_OUT MATCHES "${CMD}")
    message(FATAL_ERROR "Missing command '${CMD}' in --help output:\n${HELP_OUT}")
  endif()
endforeach()

execute_process(
  COMMAND "${PROG}"
  OUTPUT_VARIABLE NOARG_OUT
  ERROR_VARIABLE NOARG_ERR
  RESULT_VARIABLE NOARG_RC
)
if(NOARG_RC EQUAL 0)
  message(FATAL_ERROR "Expected non-zero exit code when invoked without arguments")
endif()

message(STATUS "nflow-cli smoke test passed (${VER_OUT})")
