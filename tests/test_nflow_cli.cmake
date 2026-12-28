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
foreach(CMD health health-full info config config-set stats metrics providers providers-health provider-add provider-delete providers-save reset-circuit prompts prompt-set prompt-get prompt-delete traces search-traces export-traces clear-traces clear-cache eval eval-batch compare nbase-status check-update memory-recall)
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

execute_process(COMMAND "${PROG}" prompt-set "" "ok" RESULT_VARIABLE EMPTY_SET_RC ERROR_VARIABLE EMPTY_SET_ERR)
if(EMPTY_SET_RC EQUAL 0 OR NOT EMPTY_SET_ERR MATCHES "Invalid or too-large prompt payload")
  message(FATAL_ERROR "Expected prompt-set empty name rejection: ${EMPTY_SET_RC} ${EMPTY_SET_ERR}")
endif()

string(REPEAT "a" 1100 LONG_SYS)
execute_process(COMMAND "${PROG}" prompt-set "too_long" "${LONG_SYS}" RESULT_VARIABLE LONG_SET_RC ERROR_VARIABLE LONG_SET_ERR)
if(LONG_SET_RC EQUAL 0 OR NOT LONG_SET_ERR MATCHES "Invalid or too-large prompt payload")
  message(FATAL_ERROR "Expected prompt-set oversized system rejection: ${LONG_SET_RC} ${LONG_SET_ERR}")
endif()

execute_process(COMMAND "${PROG}" prompt-get "" RESULT_VARIABLE EMPTY_GET_RC ERROR_VARIABLE EMPTY_GET_ERR)
if(EMPTY_GET_RC EQUAL 0 OR NOT EMPTY_GET_ERR MATCHES "Invalid or too-long prompt name")
  message(FATAL_ERROR "Expected prompt-get empty name rejection: ${EMPTY_GET_RC} ${EMPTY_GET_ERR}")
endif()

execute_process(COMMAND "${PROG}" prompt-delete "" RESULT_VARIABLE EMPTY_DEL_RC ERROR_VARIABLE EMPTY_DEL_ERR)
if(EMPTY_DEL_RC EQUAL 0 OR NOT EMPTY_DEL_ERR MATCHES "Invalid or too-long prompt name")
  message(FATAL_ERROR "Expected prompt-delete empty name rejection: ${EMPTY_DEL_RC} ${EMPTY_DEL_ERR}")
endif()

execute_process(COMMAND "${PROG}" compare "" "m2" "hi" "ok" RESULT_VARIABLE EMPTY_CMP_RC ERROR_VARIABLE EMPTY_CMP_ERR)
if(EMPTY_CMP_RC EQUAL 0 OR NOT EMPTY_CMP_ERR MATCHES "Compare payload invalid or too large")
  message(FATAL_ERROR "Expected compare empty model rejection: ${EMPTY_CMP_RC} ${EMPTY_CMP_ERR}")
endif()

string(REPEAT "\"" 140 QUOTES_MOD)
execute_process(COMMAND "${PROG}" compare "${QUOTES_MOD}" "m2" "hi" "ok" RESULT_VARIABLE ESC_CMP_RC ERROR_VARIABLE ESC_CMP_ERR)
if(ESC_CMP_RC EQUAL 0 OR NOT ESC_CMP_ERR MATCHES "Compare payload invalid or too large")
  message(FATAL_ERROR "Expected compare escaped-buffer truncation rejection: ${ESC_CMP_RC} ${ESC_CMP_ERR}")
endif()

execute_process(COMMAND "${PROG}" reset-circuit "" RESULT_VARIABLE EMPTY_RST_RC ERROR_VARIABLE EMPTY_RST_ERR)
if(EMPTY_RST_RC EQUAL 0 OR NOT EMPTY_RST_ERR MATCHES "Invalid or too-long provider name")
  message(FATAL_ERROR "Expected reset-circuit empty provider rejection: ${EMPTY_RST_RC} ${EMPTY_RST_ERR}")
endif()

string(REPEAT " " 180 SPACES_Q)
execute_process(COMMAND "${PROG}" search-traces "${SPACES_Q}" RESULT_VARIABLE LONG_SRCH_RC ERROR_VARIABLE LONG_SRCH_ERR)
if(LONG_SRCH_RC EQUAL 0 OR NOT LONG_SRCH_ERR MATCHES "Search query too long")
  message(FATAL_ERROR "Expected search-traces encoded overflow rejection: ${LONG_SRCH_RC} ${LONG_SRCH_ERR}")
endif()

execute_process(COMMAND "${PROG}" eval "nonexistent_suite_xyz.json" RESULT_VARIABLE MISS_EVAL_RC ERROR_VARIABLE MISS_EVAL_ERR)
if(MISS_EVAL_RC EQUAL 0 OR NOT MISS_EVAL_ERR MATCHES "Cannot read eval suite")
  message(FATAL_ERROR "Expected eval missing file rejection: ${MISS_EVAL_RC} ${MISS_EVAL_ERR}")
endif()

execute_process(COMMAND "${PROG}" eval-batch "nonexistent_suite_xyz.json" RESULT_VARIABLE MISS_EB_RC ERROR_VARIABLE MISS_EB_ERR)
if(MISS_EB_RC EQUAL 0 OR NOT MISS_EB_ERR MATCHES "Cannot read eval suite")
  message(FATAL_ERROR "Expected eval-batch missing file rejection: ${MISS_EB_RC} ${MISS_EB_ERR}")
endif()

execute_process(COMMAND "${PROG}" health --url "http://" RESULT_VARIABLE BAD_URL_RC ERROR_VARIABLE BAD_URL_ERR)
if(BAD_URL_RC EQUAL 0 OR NOT BAD_URL_ERR MATCHES "Invalid --url")
  message(FATAL_ERROR "Expected invalid --url rejection: ${BAD_URL_RC} ${BAD_URL_ERR}")
endif()

execute_process(COMMAND "${PROG}" health --url "http://127.0.0.1:70000" RESULT_VARIABLE BAD_PORT_RC ERROR_VARIABLE BAD_PORT_ERR)
if(BAD_PORT_RC EQUAL 0 OR NOT BAD_PORT_ERR MATCHES "Invalid --url")
  message(FATAL_ERROR "Expected out-of-range port --url rejection: ${BAD_PORT_RC} ${BAD_PORT_ERR}")
endif()

execute_process(COMMAND "${PROG}" health --url "http://[::1" RESULT_VARIABLE BAD_V6_RC ERROR_VARIABLE BAD_V6_ERR)
if(BAD_V6_RC EQUAL 0 OR NOT BAD_V6_ERR MATCHES "Invalid --url")
  message(FATAL_ERROR "Expected malformed IPv6 --url rejection: ${BAD_V6_RC} ${BAD_V6_ERR}")
endif()

execute_process(COMMAND "${PROG}" health --url RESULT_VARIABLE MISS_URL_RC ERROR_VARIABLE MISS_URL_ERR)
if(MISS_URL_RC EQUAL 0 OR NOT MISS_URL_ERR MATCHES "Missing value for --url")
  message(FATAL_ERROR "Expected missing --url value rejection: ${MISS_URL_RC} ${MISS_URL_ERR}")
endif()

execute_process(COMMAND "${PROG}" health --api-key RESULT_VARIABLE MISS_KEY_RC ERROR_VARIABLE MISS_KEY_ERR)
if(MISS_KEY_RC EQUAL 0 OR NOT MISS_KEY_ERR MATCHES "Missing value for --api-key")
  message(FATAL_ERROR "Expected missing --api-key value rejection: ${MISS_KEY_RC} ${MISS_KEY_ERR}")
endif()

execute_process(COMMAND "${PROG}" eval x.json --min-pass-rate 1.5 RESULT_VARIABLE BAD_RATE_RC ERROR_VARIABLE BAD_RATE_ERR)
if(BAD_RATE_RC EQUAL 0 OR NOT BAD_RATE_ERR MATCHES "Invalid --min-pass-rate")
  message(FATAL_ERROR "Expected out-of-range --min-pass-rate rejection: ${BAD_RATE_RC} ${BAD_RATE_ERR}")
endif()

execute_process(COMMAND "${PROG}" eval-batch x.json --min-pass-rate nan RESULT_VARIABLE NAN_RATE_RC ERROR_VARIABLE NAN_RATE_ERR)
if(NAN_RATE_RC EQUAL 0 OR NOT NAN_RATE_ERR MATCHES "Invalid --min-pass-rate")
  message(FATAL_ERROR "Expected NaN --min-pass-rate rejection: ${NAN_RATE_RC} ${NAN_RATE_ERR}")
endif()

execute_process(COMMAND "${PROG}" eval-batch x.json --min-pass-rate -0.1 RESULT_VARIABLE NEG_RATE_RC ERROR_VARIABLE NEG_RATE_ERR)
if(NEG_RATE_RC EQUAL 0 OR NOT NEG_RATE_ERR MATCHES "Invalid --min-pass-rate")
  message(FATAL_ERROR "Expected negative --min-pass-rate rejection: ${NEG_RATE_RC} ${NEG_RATE_ERR}")
endif()

execute_process(COMMAND "${PROG}" config-set RESULT_VARIABLE CFG_EMPTY_RC ERROR_VARIABLE CFG_EMPTY_ERR)
if(CFG_EMPTY_RC EQUAL 0 OR NOT CFG_EMPTY_ERR MATCHES "at least one setting flag")
  message(FATAL_ERROR "Expected empty config-set rejection: ${CFG_EMPTY_RC} ${CFG_EMPTY_ERR}")
endif()

execute_process(COMMAND "${PROG}" config-set --rate-limit RESULT_VARIABLE CFG_MISS_RC ERROR_VARIABLE CFG_MISS_ERR)
if(CFG_MISS_RC EQUAL 0 OR NOT CFG_MISS_ERR MATCHES "Missing value for --rate-limit")
  message(FATAL_ERROR "Expected missing value config-set rejection: ${CFG_MISS_RC} ${CFG_MISS_ERR}")
endif()

execute_process(COMMAND "${PROG}" config-set --exact-cache maybe RESULT_VARIABLE CFG_BOOL_RC ERROR_VARIABLE CFG_BOOL_ERR)
if(CFG_BOOL_RC EQUAL 0 OR NOT CFG_BOOL_ERR MATCHES "Invalid boolean")
  message(FATAL_ERROR "Expected invalid bool config-set rejection: ${CFG_BOOL_RC} ${CFG_BOOL_ERR}")
endif()

execute_process(COMMAND "${PROG}" config-set --semantic-threshold 1.5 RESULT_VARIABLE CFG_THR_RC ERROR_VARIABLE CFG_THR_ERR)
if(CFG_THR_RC EQUAL 0 OR NOT CFG_THR_ERR MATCHES "Invalid --semantic-threshold")
  message(FATAL_ERROR "Expected invalid threshold config-set rejection: ${CFG_THR_RC} ${CFG_THR_ERR}")
endif()

execute_process(COMMAND "${PROG}" config-set --timeout-ms 0 RESULT_VARIABLE CFG_TO_RC ERROR_VARIABLE CFG_TO_ERR)
if(CFG_TO_RC EQUAL 0 OR NOT CFG_TO_ERR MATCHES "Invalid --timeout-ms")
  message(FATAL_ERROR "Expected zero timeout config-set rejection: ${CFG_TO_RC} ${CFG_TO_ERR}")
endif()

execute_process(COMMAND "${PROG}" config-set --daily-budget-usd -1 RESULT_VARIABLE CFG_BUD_RC ERROR_VARIABLE CFG_BUD_ERR)
if(CFG_BUD_RC EQUAL 0 OR NOT CFG_BUD_ERR MATCHES "Invalid --daily-budget-usd")
  message(FATAL_ERROR "Expected negative budget config-set rejection: ${CFG_BUD_RC} ${CFG_BUD_ERR}")
endif()

execute_process(COMMAND "${PROG}" config-set --embed-model "" RESULT_VARIABLE CFG_EMB_RC ERROR_VARIABLE CFG_EMB_ERR)
if(CFG_EMB_RC EQUAL 0 OR NOT CFG_EMB_ERR MATCHES "Invalid or too-long --embed-model")
  message(FATAL_ERROR "Expected empty embed-model config-set rejection: ${CFG_EMB_RC} ${CFG_EMB_ERR}")
endif()

execute_process(COMMAND "${PROG}" config-set --bogus 1 RESULT_VARIABLE CFG_UNK_RC ERROR_VARIABLE CFG_UNK_ERR)
if(CFG_UNK_RC EQUAL 0 OR NOT CFG_UNK_ERR MATCHES "Unknown config-set flag")
  message(FATAL_ERROR "Expected unknown config-set flag rejection: ${CFG_UNK_RC} ${CFG_UNK_ERR}")
endif()

execute_process(COMMAND "${PROG}" provider-add "" "http://127.0.0.1:9999/v1" RESULT_VARIABLE PA_NAME_RC ERROR_VARIABLE PA_NAME_ERR)
if(PA_NAME_RC EQUAL 0 OR NOT PA_NAME_ERR MATCHES "Invalid provider name")
  message(FATAL_ERROR "Expected empty provider-add name rejection: ${PA_NAME_RC} ${PA_NAME_ERR}")
endif()

execute_process(COMMAND "${PROG}" provider-add p1 "not-a-url" RESULT_VARIABLE PA_URL_RC ERROR_VARIABLE PA_URL_ERR)
if(PA_URL_RC EQUAL 0 OR NOT PA_URL_ERR MATCHES "Invalid provider URL")
  message(FATAL_ERROR "Expected bad provider-add URL rejection: ${PA_URL_RC} ${PA_URL_ERR}")
endif()

execute_process(COMMAND "${PROG}" provider-add p1 "http://127.0.0.1:9999/v1" --prompt-cost -1 RESULT_VARIABLE PA_COST_RC ERROR_VARIABLE PA_COST_ERR)
if(PA_COST_RC EQUAL 0 OR NOT PA_COST_ERR MATCHES "Invalid --prompt-cost")
  message(FATAL_ERROR "Expected negative prompt cost rejection: ${PA_COST_RC} ${PA_COST_ERR}")
endif()

execute_process(COMMAND "${PROG}" provider-add p1 "http://127.0.0.1:9999/v1" --bogus x RESULT_VARIABLE PA_UNK_RC ERROR_VARIABLE PA_UNK_ERR)
if(PA_UNK_RC EQUAL 0 OR NOT PA_UNK_ERR MATCHES "Unknown provider-add flag")
  message(FATAL_ERROR "Expected unknown provider-add flag rejection: ${PA_UNK_RC} ${PA_UNK_ERR}")
endif()

execute_process(COMMAND "${PROG}" provider-delete "" RESULT_VARIABLE PD_RC ERROR_VARIABLE PD_ERR)
if(PD_RC EQUAL 0 OR NOT PD_ERR MATCHES "Invalid or too-long provider name")
  message(FATAL_ERROR "Expected empty provider-delete rejection: ${PD_RC} ${PD_ERR}")
endif()

execute_process(COMMAND "${PROG}" providers-save "" RESULT_VARIABLE PS_RC ERROR_VARIABLE PS_ERR)
if(PS_RC EQUAL 0 OR NOT PS_ERR MATCHES "Invalid or too-long providers file path")
  message(FATAL_ERROR "Expected empty providers-save path rejection: ${PS_RC} ${PS_ERR}")
endif()

execute_process(COMMAND "${PROG}" memory-recall "" RESULT_VARIABLE MR_EMPTY_RC ERROR_VARIABLE MR_EMPTY_ERR)
if(MR_EMPTY_RC EQUAL 0 OR NOT MR_EMPTY_ERR MATCHES "Invalid or too-large memory-recall query")
  message(FATAL_ERROR "Expected empty memory-recall rejection: ${MR_EMPTY_RC} ${MR_EMPTY_ERR}")
endif()

execute_process(COMMAND "${PROG}" memory-recall "hi" --k 0 RESULT_VARIABLE MR_K_RC ERROR_VARIABLE MR_K_ERR)
if(MR_K_RC EQUAL 0 OR NOT MR_K_ERR MATCHES "Invalid --k")
  message(FATAL_ERROR "Expected out-of-range --k rejection: ${MR_K_RC} ${MR_K_ERR}")
endif()

execute_process(COMMAND "${PROG}" memory-recall "hi" --bogus 1 RESULT_VARIABLE MR_UNK_RC ERROR_VARIABLE MR_UNK_ERR)
if(MR_UNK_RC EQUAL 0 OR NOT MR_UNK_ERR MATCHES "Unknown memory-recall flag")
  message(FATAL_ERROR "Expected unknown memory-recall flag rejection: ${MR_UNK_RC} ${MR_UNK_ERR}")
endif()

execute_process(COMMAND "${PROG}" memory-recall "hi" --k 51 RESULT_VARIABLE MR_K51_RC ERROR_VARIABLE MR_K51_ERR)
if(MR_K51_RC EQUAL 0 OR NOT MR_K51_ERR MATCHES "Invalid --k")
  message(FATAL_ERROR "Expected --k 51 rejection: ${MR_K51_RC} ${MR_K51_ERR}")
endif()

execute_process(COMMAND "${PROG}" memory-recall "hi" --k RESULT_VARIABLE MR_KMISS_RC ERROR_VARIABLE MR_KMISS_ERR)
if(MR_KMISS_RC EQUAL 0 OR NOT MR_KMISS_ERR MATCHES "Invalid --k")
  message(FATAL_ERROR "Expected missing --k value rejection: ${MR_KMISS_RC} ${MR_KMISS_ERR}")
endif()

execute_process(COMMAND "${PROG}" check-update --url not-a-url RESULT_VARIABLE CU_URL_RC ERROR_VARIABLE CU_URL_ERR)
if(CU_URL_RC EQUAL 0 OR NOT CU_URL_ERR MATCHES "Invalid --url")
  message(FATAL_ERROR "Expected invalid check-update --url rejection: ${CU_URL_RC} ${CU_URL_ERR}")
endif()

message(STATUS "nflow-cli smoke test passed (${VER_OUT})")
