if(NOT DEFINED PROG)
  message(FATAL_ERROR "PROG not defined")
endif()

execute_process(COMMAND "${PROG}" --help TIMEOUT 5 RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0 OR NOT out MATCHES "Usage:")
  message(FATAL_ERROR "nflowd --help failed: rc=${rc} out=${out} err=${err}")
endif()

foreach(case_args IN ITEMS
    "--port;70000"
    "--port;0"
    "--port"
    "--host"
    "--port;19124;--upstream;not-a-url"
    "--nbase-url;ftp://bad"
    "--semantic-threshold;1.5"
    "--semantic-threshold;nan"
    "--timeout-ms;0"
    "--daily-budget-usd;-1"
    "--unknown-flag")
  string(REPLACE ";" " " case_label "${case_args}")
  separate_arguments(arg_list NATIVE_COMMAND "${case_label}")
  execute_process(
    COMMAND "${PROG}" ${arg_list}
    TIMEOUT 5
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
  )
  if(NOT rc MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "nflowd did not fail cleanly (${case_label}): rc=${rc} out=${out} err=${err}")
  endif()
endforeach()

message(STATUS "nflowd CLI flag smoke test passed")
