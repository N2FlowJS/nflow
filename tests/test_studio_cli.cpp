#include "studio_cli.hpp"

#include <cmath>
#include <cstdio>
#include <string>

static int g_failures = 0;

#define CHECK(cond)                                                               \
  do {                                                                            \
    if (!(cond)) {                                                                \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
      g_failures++;                                                               \
      return;                                                                     \
    }                                                                             \
  } while (0)

static void test_parse_studio_args() {
  using nflow_studio_cli::StudioCliOptions;
  using nflow_studio_cli::parse_studio_args;

  StudioCliOptions opts;
  char arg0[] = "nflow-studio";
  char f_url[] = "--url";
  char v_url[] = "http://[::1]:18888";
  char f_key[] = "--api-key";
  char v_key[] = "studio-secret";
  char f_dump[] = "--dump-status";
  char *argv_ok[] = {arg0, f_url, v_url, f_key, v_key, f_dump};
  CHECK(parse_studio_args(6, argv_ok, &opts));
  CHECK(opts.host == "::1");
  CHECK(opts.port == 18888);
  CHECK(opts.api_key == "studio-secret");
  CHECK(opts.dump_status);

  StudioCliOptions opts_bad;
  char v_bad[] = "http://127.0.0.1:70000";
  char *argv_bad[] = {arg0, f_url, v_bad};
  CHECK(!parse_studio_args(3, argv_bad, &opts_bad));

  StudioCliOptions opts_miss;
  char *argv_miss[] = {arg0, f_key};
  CHECK(!parse_studio_args(2, argv_miss, &opts_miss));

  StudioCliOptions opts_empty_key;
  char empty[] = "";
  char *argv_ek[] = {arg0, f_key, empty};
  CHECK(!parse_studio_args(3, argv_ek, &opts_empty_key));

  StudioCliOptions opts_unk;
  char f_unk[] = "--unknown";
  char *argv_unk[] = {arg0, f_unk};
  CHECK(!parse_studio_args(2, argv_unk, &opts_unk));
}

static void test_build_config_patch_json() {
  using nflow_studio_cli::build_config_patch_json;

  std::string body, err;
  CHECK(build_config_patch_json(true, false, 0.92, "120", "15000", "25.5", &body, &err));
  CHECK(err.empty());
  CHECK(body.find("\"enable_exact_cache\":true") != std::string::npos);
  CHECK(body.find("\"enable_semantic_cache\":false") != std::string::npos);
  CHECK(body.find("\"semantic_threshold\":0.92") != std::string::npos);
  CHECK(body.find("\"rate_limit_rps\":120") != std::string::npos);
  CHECK(body.find("\"upstream_timeout_ms\":15000") != std::string::npos);
  CHECK(body.find("\"daily_budget_usd\":25.5000") != std::string::npos);

  /* Boundary valid values */
  CHECK(build_config_patch_json(false, true, 0.0, " 0 ", "3600000", "0", &body, &err));
  CHECK(build_config_patch_json(true, true, 1.0, "1000000", "1", "1000000000", &body, &err));

  /* Threshold validation */
  CHECK(!build_config_patch_json(true, true, -0.01, "0", "30000", "0", &body, &err) && !err.empty());
  CHECK(!build_config_patch_json(true, true, 1.01, "0", "30000", "0", &body, &err) && !err.empty());
  CHECK(!build_config_patch_json(true, true, std::nan(""), "0", "30000", "0", &body, &err) && !err.empty());

  /* Rate limit validation */
  CHECK(!build_config_patch_json(true, true, 0.92, "", "30000", "0", &body, &err));
  CHECK(!build_config_patch_json(true, true, 0.92, "-1", "30000", "0", &body, &err));
  CHECK(!build_config_patch_json(true, true, 0.92, "1000001", "30000", "0", &body, &err));
  CHECK(!build_config_patch_json(true, true, 0.92, "10x", "30000", "0", &body, &err));

  /* Timeout validation */
  CHECK(!build_config_patch_json(true, true, 0.92, "0", "0", "0", &body, &err));
  CHECK(!build_config_patch_json(true, true, 0.92, "0", "3600001", "0", &body, &err));
  CHECK(!build_config_patch_json(true, true, 0.92, "0", "abc", "0", &body, &err));

  /* Daily budget validation */
  CHECK(!build_config_patch_json(true, true, 0.92, "0", "30000", "-0.1", &body, &err));
  CHECK(!build_config_patch_json(true, true, 0.92, "0", "30000", "nan", &body, &err));
  CHECK(!build_config_patch_json(true, true, 0.92, "0", "30000", "inf", &body, &err));
  CHECK(!build_config_patch_json(true, true, 0.92, "0", "30000", "2e9", &body, &err));
}

static void test_parse_double_range() {
  using nflow_studio_cli::parse_double_range;

  double val = -1.0;
  CHECK(parse_double_range("0.00", 0.0, 1.0, &val) && std::fabs(val - 0.0) < 1e-9);
  CHECK(parse_double_range(" 0.92 ", 0.0, 1.0, &val) && std::fabs(val - 0.92) < 1e-9);
  CHECK(parse_double_range("1.0", 0.0, 1.0, &val) && std::fabs(val - 1.0) < 1e-9);

  CHECK(!parse_double_range("", 0.0, 1.0, &val));
  CHECK(!parse_double_range("   ", 0.0, 1.0, &val));
  CHECK(!parse_double_range("-0.01", 0.0, 1.0, &val));
  CHECK(!parse_double_range("1.01", 0.0, 1.0, &val));
  CHECK(!parse_double_range("nan", 0.0, 1.0, &val));
  CHECK(!parse_double_range("inf", 0.0, 1.0, &val));
  CHECK(!parse_double_range("0.92abc", 0.0, 1.0, &val));
}

static void test_prompt_and_eval_builders() {
  using nflow_studio_cli::build_eval_run_json;
  using nflow_studio_cli::build_prompt_upsert_json;
  using nflow_studio_cli::url_encode_segment;

  std::string body, err;
  CHECK(build_prompt_upsert_json("rag-qa", "Answer \"concisely\"\nonly.", &body, &err));
  CHECK(err.empty());
  CHECK(body == "{\"name\":\"rag-qa\",\"system\":\"Answer \\\"concisely\\\"\\nonly.\"}");

  CHECK(!build_prompt_upsert_json("", "sys", &body, &err) && !err.empty());
  CHECK(!build_prompt_upsert_json("   ", "sys", &body, &err) && !err.empty());
  CHECK(!build_prompt_upsert_json("bad/name", "sys", &body, &err) && !err.empty());
  std::string long_name(129U, 'a');
  CHECK(!build_prompt_upsert_json(long_name.c_str(), "sys", &body, &err) && !err.empty());

  CHECK(build_eval_run_json("", "", "hello \"world\"", "ok", &body, &err));
  CHECK(err.empty());
  CHECK(body == "{\"case_id\":\"studio\",\"model\":\"default\",\"input\":\"hello \\\"world\\\"\",\"expected_contains\":\"ok\"}");

  CHECK(!build_eval_run_json("win-studio", "gpt-4o", "", "ok", &body, &err) && !err.empty());
  CHECK(url_encode_segment("rag qa/1") == "rag%20qa%2F1");

  /* A/B model compare payload builder */
  using nflow_studio_cli::build_eval_compare_json;
  CHECK(build_eval_compare_json("gpt-\"a\"", "claude\\b", "compare\nhello", "ok", &body, &err) && err.empty());
  CHECK(body ==
        "{\"model_a\":\"gpt-\\\"a\\\"\",\"model_b\":\"claude\\\\b\","
        "\"input\":\"compare\\nhello\",\"expected_contains\":\"ok\"}");
  CHECK(!build_eval_compare_json("", "gpt-4o-mini", "hi", "ok", &body, &err) && !err.empty());
  CHECK(!build_eval_compare_json("gpt-4o", "   ", "hi", "ok", &body, &err) && !err.empty());
  CHECK(!build_eval_compare_json("bad\nmodel", "gpt-4o", "hi", "ok", &body, &err) && !err.empty());
  std::string long_mdl(64U, 'm');
  CHECK(!build_eval_compare_json(long_mdl.c_str(), "gpt-4o", "hi", "ok", &body, &err) && !err.empty());
  CHECK(!build_eval_compare_json("gpt-4o", long_mdl.c_str(), "hi", "ok", &body, &err) && !err.empty());
  CHECK(!build_eval_compare_json("gpt-4o", "gpt-4o-mini", "", "ok", &body, &err) && !err.empty());
  CHECK(!build_eval_compare_json("gpt-4o", "gpt-4o-mini", "  \n ", "ok", &body, &err) && !err.empty());
  std::string long_in(1024U, 'i');
  CHECK(!build_eval_compare_json("gpt-4o", "gpt-4o-mini", long_in.c_str(), "ok", &body, &err) && !err.empty());
  std::string long_exp(256U, 'e');
  CHECK(!build_eval_compare_json("gpt-4o", "gpt-4o-mini", "hi", long_exp.c_str(), &body, &err) && !err.empty());
}

static void test_provider_and_path_builders() {
  using nflow_studio_cli::build_provider_action_path;
  using nflow_studio_cli::build_provider_upsert_json;
  using nflow_studio_cli::build_trace_search_path;

  std::string body, err;
  CHECK(build_provider_upsert_json(
      "openai-main", "gpt-", "https://api.openai.com/v1", "sk-\"secret\"\\1", &body, &err));
  CHECK(err.empty());
  CHECK(body ==
        "{\"name\":\"openai-main\",\"model_prefix\":\"gpt-\",\"url\":\"https://api.openai.com/v1\","
        "\"api_key\":\"sk-\\\"secret\\\"\\\\1\"}");

  /* Optional prefix and api_key */
  CHECK(build_provider_upsert_json("local", nullptr, "http://[::1]:11434/v1", nullptr, &body, &err));
  CHECK(body ==
        "{\"name\":\"local\",\"model_prefix\":\"\",\"url\":\"http://[::1]:11434/v1\",\"api_key\":\"\"}");

  /* Name validation */
  CHECK(!build_provider_upsert_json("", "*", "http://127.0.0.1:11434/v1", "", &body, &err) && !err.empty());
  CHECK(!build_provider_upsert_json("   ", "*", "http://127.0.0.1:11434/v1", "", &body, &err) && !err.empty());
  CHECK(!build_provider_upsert_json("bad/name", "*", "http://127.0.0.1:11434/v1", "", &body, &err) && !err.empty());
  CHECK(!build_provider_upsert_json("bad\nname", "*", "http://127.0.0.1:11434/v1", "", &body, &err) && !err.empty());
  std::string long_name(64U, 'p');
  CHECK(!build_provider_upsert_json(long_name.c_str(), "*", "http://127.0.0.1:11434/v1", "", &body, &err) && !err.empty());

  /* Prefix / URL / key validation */
  std::string long_prefix(64U, 'x');
  CHECK(!build_provider_upsert_json("p1", long_prefix.c_str(), "http://127.0.0.1:11434/v1", "", &body, &err) && !err.empty());
  CHECK(!build_provider_upsert_json("p1", "*", "", "", &body, &err) && !err.empty());
  CHECK(!build_provider_upsert_json("p1", "*", "not-a-url", "", &body, &err) && !err.empty());
  CHECK(!build_provider_upsert_json("p1", "*", "ftp://127.0.0.1/v1", "", &body, &err) && !err.empty());
  CHECK(!build_provider_upsert_json("p1", "*", "http://127.0.0.1:70000/v1", "", &body, &err) && !err.empty());
  std::string long_url = "http://127.0.0.1:11434/" + std::string(240U, 'a');
  CHECK(!build_provider_upsert_json("p1", "*", long_url.c_str(), "", &body, &err) && !err.empty());
  std::string long_key(256U, 'k');
  CHECK(!build_provider_upsert_json("p1", "*", "http://127.0.0.1:11434/v1", long_key.c_str(), &body, &err) && !err.empty());

  /* Shared URL-encoded path builders */
  using nflow_studio_cli::build_trace_search_path_checked;
  CHECK(build_provider_action_path("edge node #1", nullptr) == "/api/providers/edge%20node%20%231");
  CHECK(build_provider_action_path("edge node/1", "/reset-circuit") == "/api/providers/edge%20node%2F1/reset-circuit");
  CHECK(build_trace_search_path("timeout & retry?") == "/api/traces/search?q=timeout%20%26%20retry%3F");

  std::string tpath;
  CHECK(build_trace_search_path_checked("timeout & retry?", &tpath, &err) &&
        tpath == "/api/traces/search?q=timeout%20%26%20retry%3F" && err.empty());
  CHECK(!build_trace_search_path_checked("", &tpath, &err) && !err.empty());
  CHECK(!build_trace_search_path_checked("   \t ", &tpath, &err) && !err.empty());
  CHECK(!build_trace_search_path_checked("bad\nquery", &tpath, &err) && !err.empty());
  std::string long_q(256U, 'q');
  CHECK(!build_trace_search_path_checked(long_q.c_str(), &tpath, &err) && !err.empty());

  /* Providers save payload builder */
  using nflow_studio_cli::build_providers_save_json;
  CHECK(build_providers_save_json(nullptr, &body, &err) && body == "{}" && err.empty());
  CHECK(build_providers_save_json("", &body, &err) && body == "{}" && err.empty());
  CHECK(build_providers_save_json("C:\\nflow\\providers \"main\".conf", &body, &err) && err.empty());
  CHECK(body == "{\"path\":\"C:\\\\nflow\\\\providers \\\"main\\\".conf\"}");
  CHECK(!build_providers_save_json("   ", &body, &err) && !err.empty());
  CHECK(!build_providers_save_json("bad\npath", &body, &err) && !err.empty());
  std::string long_path(256U, 'a');
  CHECK(!build_providers_save_json(long_path.c_str(), &body, &err) && !err.empty());

  /* Eval batch suite extractor & file reader */
  using nflow_studio_cli::extract_eval_batch_payload;
  using nflow_studio_cli::read_eval_batch_suite_file;
  std::string batch_json;
  CHECK(extract_eval_batch_payload(
      "  [{\"case_id\":\"c1\",\"input\":\"hello {world}\"},{\"case_id\":\"c2\",\"input\":\"[ok]\"}] ",
      &batch_json, &err) && err.empty());
  CHECK(batch_json == "[{\"case_id\":\"c1\",\"input\":\"hello {world}\"},{\"case_id\":\"c2\",\"input\":\"[ok]\"}]");
  CHECK(extract_eval_batch_payload(
      "{\"name\":\"smoke\",\"cases\":[{\"input\":\"ping\"}]}", &batch_json, &err) && err.empty());
  CHECK(batch_json == "[{\"input\":\"ping\"}]");

  CHECK(!extract_eval_batch_payload("", &batch_json, &err) && !err.empty());
  CHECK(!extract_eval_batch_payload("[]", &batch_json, &err) && !err.empty());
  CHECK(!extract_eval_batch_payload("{}", &batch_json, &err) && !err.empty());
  CHECK(!extract_eval_batch_payload("[\"bad\"]", &batch_json, &err) && !err.empty());
  CHECK(!extract_eval_batch_payload("[{\"input\":\"x\"}", &batch_json, &err) && !err.empty());
  CHECK(!extract_eval_batch_payload("[{\"input\":\"x\"}] trailing", &batch_json, &err) && !err.empty());
  std::string too_many = "[";
  for (int i = 0; i < 33; i++) {
    if (i > 0) too_many += ",";
    too_many += "{\"input\":\"x\"}";
  }
  too_many += "]";
  CHECK(!extract_eval_batch_payload(too_many, &batch_json, &err) && !err.empty());

#ifdef _WIN32
  const char *suite_path = "nflow_studio_test_suite.json";
  const char *dir_path = ".";
#else
  const char *suite_path = "/tmp/nflow_studio_test_suite.json";
  const char *dir_path = "/tmp";
#endif
  FILE *fp = std::fopen(suite_path, "wb");
  CHECK(fp != nullptr);
  const char *file_payload = "{\"cases\":[{\"case_id\":\"f1\",\"input\":\"hi\"}]}\n";
  CHECK(std::fwrite(file_payload, 1U, std::strlen(file_payload), fp) == std::strlen(file_payload));
  std::fclose(fp);
  CHECK(read_eval_batch_suite_file(suite_path, &batch_json, &err) && batch_json == "[{\"case_id\":\"f1\",\"input\":\"hi\"}]");
  std::remove(suite_path);
  CHECK(!read_eval_batch_suite_file(suite_path, &batch_json, &err) && !err.empty());
  CHECK(!read_eval_batch_suite_file(dir_path, &batch_json, &err) && !err.empty());

  /* Memory recall payload builder */
  using nflow_studio_cli::build_memory_recall_json;
  CHECK(build_memory_recall_json("deploy \"staging\"\\notes", nullptr, &body, &err) && err.empty());
  CHECK(body == "{\"query\":\"deploy \\\"staging\\\"\\\\notes\",\"k\":5}");
  CHECK(build_memory_recall_json("latency spike", "1", &body, &err) &&
        body == "{\"query\":\"latency spike\",\"k\":1}" && err.empty());
  CHECK(build_memory_recall_json("latency spike", " 50 ", &body, &err) &&
        body == "{\"query\":\"latency spike\",\"k\":50}" && err.empty());

  CHECK(!build_memory_recall_json("", nullptr, &body, &err) && !err.empty());
  CHECK(!build_memory_recall_json("   \t ", nullptr, &body, &err) && !err.empty());
  CHECK(!build_memory_recall_json("bad\nquery", nullptr, &body, &err) && !err.empty());
  CHECK(!build_memory_recall_json("bad\x01query", nullptr, &body, &err) && !err.empty());
  std::string long_mem(2048U, 'm');
  CHECK(!build_memory_recall_json(long_mem.c_str(), nullptr, &body, &err) && !err.empty());
  CHECK(!build_memory_recall_json("valid", "0", &body, &err) && !err.empty());
  CHECK(!build_memory_recall_json("valid", "51", &body, &err) && !err.empty());
  CHECK(!build_memory_recall_json("valid", "abc", &body, &err) && !err.empty());

  /* JSONL trace export writer */
  using nflow_studio_cli::write_traces_jsonl_file;
#ifdef _WIN32
  const char *trace_out = "nflow_studio_test_traces.jsonl";
#else
  const char *trace_out = "/tmp/nflow_studio_test_traces.jsonl";
#endif
  size_t trace_lines = 0U;
  CHECK(write_traces_jsonl_file(trace_out, "{\"id\":1}\n\n{\"id\":2}\r\n{\"id\":3}", &trace_lines, &err) &&
        trace_lines == 3U && err.empty());
  FILE *tfp = std::fopen(trace_out, "rb");
  CHECK(tfp != nullptr);
  char tbuf[256] = {0};
  size_t tn = tfp ? std::fread(tbuf, 1U, sizeof(tbuf) - 1U, tfp) : 0U;
  if (tfp) std::fclose(tfp);
  CHECK(std::string(tbuf, tn) == "{\"id\":1}\n\n{\"id\":2}\r\n{\"id\":3}\n");
  std::remove(trace_out);

  CHECK(!write_traces_jsonl_file(nullptr, "{\"id\":1}\n", &trace_lines, &err) && trace_lines == 0U && !err.empty());
  CHECK(!write_traces_jsonl_file("", "{\"id\":1}\n", &trace_lines, &err) && trace_lines == 0U && !err.empty());
  CHECK(!write_traces_jsonl_file(trace_out, "", &trace_lines, &err) && trace_lines == 0U && !err.empty());
  CHECK(!write_traces_jsonl_file(trace_out, "  \r\n \t\n", &trace_lines, &err) && trace_lines == 0U && !err.empty());
  CHECK(!write_traces_jsonl_file(dir_path, "{\"id\":1}\n", &trace_lines, &err) && trace_lines == 0U && !err.empty());

  /* Local trace filter (status, cache mode, provider/model/endpoint/preview) */
  using nflow_studio_cli::filter_traces_json;
  using nflow_studio_cli::TraceFilterMode;
  const std::string raw_tr =
      "{\"traces\":["
      "{\"id\":1,\"endpoint\":\"/v1/chat/completions\",\"model\":\"gpt-4o\",\"provider\":\"openai\","
      "\"cache\":\"HIT-EXACT\",\"status\":200,\"preview\":\"hello {world}\"},"
      "{\"id\":2,\"endpoint\":\"/v1/embeddings\",\"model\":\"nomic\",\"provider\":\"ollama\","
      "\"cache\":\"HIT-SEMANTIC\",\"status\":200,\"preview\":\"docs [vec]\"},"
      "{\"id\":3,\"endpoint\":\"/v1/chat/completions\",\"model\":\"claude-3\",\"provider\":\"anthropic\","
      "\"cache\":\"MISS\",\"status\":502,\"preview\":\"upstream timeout\"}"
      "]}";

  auto r_all = filter_traces_json(raw_tr, TraceFilterMode::ALL, "");
  CHECK(r_all.total == 3U && r_all.matched == 3U);

  auto r_cached = filter_traces_json(raw_tr, TraceFilterMode::CACHED, nullptr);
  CHECK(r_cached.total == 3U && r_cached.matched == 2U);
  CHECK(r_cached.filtered_json.find("\"id\":1") != std::string::npos);
  CHECK(r_cached.filtered_json.find("\"id\":2") != std::string::npos);
  CHECK(r_cached.filtered_json.find("\"id\":3") == std::string::npos);

  auto r_err = filter_traces_json(raw_tr, TraceFilterMode::ERRORS, "");
  CHECK(r_err.total == 3U && r_err.matched == 1U);
  CHECK(r_err.filtered_json.find("\"id\":3") != std::string::npos);

  auto r_ok = filter_traces_json(raw_tr, TraceFilterMode::OK_2XX, "  OPENAI ");
  CHECK(r_ok.total == 3U && r_ok.matched == 1U);
  CHECK(r_ok.filtered_json.find("\"id\":1") != std::string::npos);

  auto r_prev = filter_traces_json(raw_tr, TraceFilterMode::ALL, "TIMEOUT");
  CHECK(r_prev.total == 3U && r_prev.matched == 1U && r_prev.filtered_json.find("\"id\":3") != std::string::npos);

  auto r_none = filter_traces_json(raw_tr, TraceFilterMode::CACHED, "anthropic");
  CHECK(r_none.total == 3U && r_none.matched == 0U && r_none.filtered_json == "{\"traces\":[]}");

  auto r_bad = filter_traces_json("", TraceFilterMode::ALL, "x");
  CHECK(r_bad.total == 0U && r_bad.matched == 0U && r_bad.filtered_json == "{\"traces\":[]}");

  /* Live /v1/chat/completions payload builder */
  using nflow_studio_cli::build_chat_completions_json;
  CHECK(build_chat_completions_json("gpt-4o", "", "hello \"world\"\nline2", &body, &err) && err.empty());
  CHECK(body == "{\"model\":\"gpt-4o\",\"messages\":[{\"role\":\"user\",\"content\":\"hello \\\"world\\\"\\nline2\"}]}");
  CHECK(build_chat_completions_json("gpt-4o", "be concise\\clear", "ping", &body, &err) && err.empty());
  CHECK(body == "{\"model\":\"gpt-4o\",\"messages\":[{\"role\":\"system\",\"content\":\"be concise\\\\clear\"},{\"role\":\"user\",\"content\":\"ping\"}]}");
  CHECK(!build_chat_completions_json("", "", "ping", &body, &err) && !err.empty());
  CHECK(!build_chat_completions_json("   ", "", "ping", &body, &err) && !err.empty());
  CHECK(!build_chat_completions_json("bad\nmodel", "", "ping", &body, &err) && !err.empty());
  std::string long_m(64U, 'm');
  CHECK(!build_chat_completions_json(long_m.c_str(), "", "ping", &body, &err) && !err.empty());
  CHECK(!build_chat_completions_json("gpt-4o", "", "", &body, &err) && !err.empty());
  CHECK(!build_chat_completions_json("gpt-4o", "", "  \t\n ", &body, &err) && !err.empty());
  CHECK(!build_chat_completions_json("gpt-4o", "bad\x01sys", "ping", &body, &err) && !err.empty());
  CHECK(!build_chat_completions_json("gpt-4o", "", "bad\x01in", &body, &err) && !err.empty());

  /* Chat completion response summarizer */
  using nflow_studio_cli::summarize_chat_completion_response;
  const std::string chat_ok =
      "{\"id\":\"chatcmpl-1\",\"model\":\"gpt-4o-mini\","
      "\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Hello from nflow!\"}}],"
      "\"usage\":{\"prompt_tokens\":12,\"completion_tokens\":5,\"total_tokens\":17}}";
  auto s_ok = summarize_chat_completion_response(chat_ok, "gpt-4o", 42.34);
  CHECK(s_ok.parsed);
  CHECK(s_ok.model == "gpt-4o-mini");
  CHECK(s_ok.prompt_tokens == 12 && s_ok.completion_tokens == 5 && s_ok.total_tokens == 17);
  CHECK(s_ok.content == "Hello from nflow!");
  CHECK(s_ok.status_line == "Chat OK (gpt-4o-mini, 42.3 ms, 17 tok [12+5])");
  CHECK(s_ok.detail_header.find("Assistant: Hello from nflow!") != std::string::npos);
  CHECK(s_ok.detail_header.find("tokens=17 (12 in / 5 out)") != std::string::npos);

  const std::string chat_no_total =
      "{\"choices\":[{\"message\":{\"content\":\"Pong\"}}],\"usage\":{\"prompt_tokens\":3,\"completion_tokens\":2}}";
  auto s_notot = summarize_chat_completion_response(chat_no_total, "custom-llm", -1.0);
  CHECK(s_notot.model == "custom-llm" && s_notot.total_tokens == 5);
  CHECK(s_notot.status_line == "Chat OK (custom-llm, 5 tok [3+2])");

  auto s_empty = summarize_chat_completion_response("", "gpt-4o", 10.0);
  CHECK(!s_empty.parsed && s_empty.status_line == "Chat completion succeeded (gpt-4o).");

  /* Gateway overview telemetry & clamping */
  using nflow_studio_cli::summarize_gateway_overview;
  const std::string stats_full =
      "{\"total_requests\":42,\"cache_hits_exact\":18,\"cache_hits_semantic\":3,"
      "\"rate_limited\":2,\"tokens_saved\":900,\"cache_hit_rate\":0.5,"
      "\"avg_latency_ms\":12.4,\"p95_latency_ms\":48.9,"
      "\"daily_spend_usd\":2.5,\"daily_budget_usd\":10.0}";
  auto ov = summarize_gateway_overview(stats_full, 3U);
  CHECK(ov.online && ov.requests == 42 && ov.rate_limited == 2);
  CHECK(ov.reqs_text == "42" && ov.providers_text == "3" && ov.tokens_text == "900");
  CHECK(ov.cache_hit_pct > 49.9 && ov.cache_hit_pct < 50.1);
  CHECK(ov.budget_pct > 24.9 && ov.budget_pct < 25.1);
  CHECK(ov.hit_kpi_text == "50.0% (18/3)");
  CHECK(ov.budget_bar_label.find("$2.500 / $10.00") != std::string::npos);
  CHECK(ov.kv_cache_split == "18 / 3");
  CHECK(ov.kv_rate_limited == "2");
  CHECK(ov.kv_tokens_saved == "900");
  CHECK(ov.kv_latency == "12.4 / 48.9 ms");

  auto ov_over = summarize_gateway_overview(
      "{\"requests_total\":5,\"prompt_tokens\":120,\"cache_hit_rate\":1.5,"
      "\"daily_spend_usd\":15.0,\"daily_budget_usd\":10.0}",
      1U);
  CHECK(ov_over.reqs_text == "5" && ov_over.tokens_text == "120");
  CHECK(ov_over.cache_hit_pct == 100.0 && ov_over.budget_pct == 100.0);

  auto ov_uncapped = summarize_gateway_overview(
      "{\"total_requests\":1,\"daily_spend_usd\":0.1,\"daily_budget_usd\":0.0}", 0U);
  CHECK(ov_uncapped.budget_pct == 0.0);
  CHECK(ov_uncapped.budget_bar_label.find("uncapped") != std::string::npos);

  auto ov_empty = summarize_gateway_overview("", 2U);
  CHECK(!ov_empty.online && ov_empty.reqs_text == "-" && ov_empty.budget_pct == 0.0);
}

static void test_status_and_badge_tone_helpers() {
  CHECK(std::string(nflow_studio_cli::gateway_badge_tone(false, false)) == "neutral");
  CHECK(std::string(nflow_studio_cli::gateway_badge_tone(false, true)) == "neutral");
  CHECK(std::string(nflow_studio_cli::gateway_badge_tone(true, true)) == "ok");
  CHECK(std::string(nflow_studio_cli::gateway_badge_tone(true, false)) == "err");

  CHECK(std::string(nflow_studio_cli::infer_status_tone("Ready.")) == "neutral");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("Connecting to nflowd...")) == "neutral");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("Connected to http://127.0.0.1:8787")) == "ok");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("Saved providers configuration to disk.")) == "ok");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("Unauthorized (401): provide valid --api-key")) == "err");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("Gateway offline at http://127.0.0.1:8787")) == "err");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("Trace search failed (HTTP 500).")) == "err");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("No matching traces.")) == "warn");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("No exported traces to save.")) == "warn");
  CHECK(std::string(nflow_studio_cli::infer_status_tone("Rate limit observed on provider.")) == "warn");

  const nflow_studio_cli::EmptyStateCopy off = nflow_studio_cli::tab_empty_state_copy(1, false);
  const nflow_studio_cli::EmptyStateCopy p_emp = nflow_studio_cli::tab_empty_state_copy(1, true);
  const nflow_studio_cli::EmptyStateCopy t_emp = nflow_studio_cli::tab_empty_state_copy(2, true);
  const nflow_studio_cli::EmptyStateCopy pr_emp = nflow_studio_cli::tab_empty_state_copy(3, true);
  const nflow_studio_cli::EmptyStateCopy def_emp = nflow_studio_cli::tab_empty_state_copy(99, true);
  CHECK(std::string(off.title) == "Gateway Offline");
  CHECK(off.description != nullptr && off.description[0] != '\0');
  CHECK(std::string(p_emp.title) == "No Providers Configured");
  CHECK(std::string(t_emp.title) == "No Traces Captured");
  CHECK(std::string(pr_emp.title) == "No Prompts Saved");
  CHECK(std::string(def_emp.title) == "No Items Available");

  const std::string mcp_lin = nflow_studio_cli::build_mcp_config_snippet("http://127.0.0.1:8787", false);
  CHECK(mcp_lin.find("\"mcpServers\"") != std::string::npos);
  CHECK(mcp_lin.find("\"nflow-mcp\"") != std::string::npos);
  CHECK(mcp_lin.find("\"http://127.0.0.1:8787\"") != std::string::npos);

  const std::string mcp_win = nflow_studio_cli::build_mcp_config_snippet("http://127.0.0.1:8787", true);
  CHECK(mcp_win.find("\"servers\"") != std::string::npos);
  CHECK(mcp_win.find("\"nflow-mcp.exe\"") != std::string::npos);

  const std::string mcp_esc = nflow_studio_cli::build_mcp_config_snippet("http://host/\"q\"\\p", false);
  CHECK(mcp_esc.find("\\\"q\\\"\\\\p") != std::string::npos);

  const std::string mcp_def = nflow_studio_cli::build_mcp_config_snippet("", false);
  CHECK(mcp_def.find("\"http://127.0.0.1:8787\"") != std::string::npos);

  size_t n_flt = 0U;
  const char *const *flt_opts = nflow_studio_cli::trace_filter_options(&n_flt);
  CHECK(n_flt == 4U && flt_opts != nullptr);
  CHECK(std::string(flt_opts[0]) == "All Statuses");
  CHECK(std::string(flt_opts[2]) == "Errors (4xx/5xx)");
  CHECK(nflow_studio_cli::parse_trace_filter_index(-1) == nflow_studio_cli::TraceFilterMode::ALL);
  CHECK(nflow_studio_cli::parse_trace_filter_index(1) == nflow_studio_cli::TraceFilterMode::CACHED);
  CHECK(nflow_studio_cli::parse_trace_filter_index(2) == nflow_studio_cli::TraceFilterMode::ERRORS);
  CHECK(nflow_studio_cli::parse_trace_filter_index(3) == nflow_studio_cli::TraceFilterMode::OK_2XX);
  CHECK(nflow_studio_cli::parse_trace_filter_index(99) == nflow_studio_cli::TraceFilterMode::ALL);

  /* Gateway overview alert helpers */
  nflow_studio_cli::GatewayOverviewSummary g_off;
  auto al_off = nflow_studio_cli::summarize_gateway_alert(g_off);
  CHECK(al_off.tone == "err" && al_off.title == "Gateway Disconnected");

  nflow_studio_cli::GatewayOverviewSummary g_idle;
  g_idle.online = true;
  auto al_idle = nflow_studio_cli::summarize_gateway_alert(g_idle);
  CHECK(al_idle.tone == "neutral" && al_idle.title == "Gateway Ready (Idle)");

  nflow_studio_cli::GatewayOverviewSummary g_ok;
  g_ok.online = true;
  g_ok.requests = 12;
  g_ok.reqs_text = "12";
  g_ok.hit_kpi_text = "50.0% (4/2)";
  g_ok.lat_text = "8.0 / 19.0 ms";
  auto al_ok = nflow_studio_cli::summarize_gateway_alert(g_ok);
  CHECK(al_ok.tone == "ok" && al_ok.title == "Gateway Healthy");
  CHECK(al_ok.description.find("12 requests") != std::string::npos);

  nflow_studio_cli::GatewayOverviewSummary g_rl = g_ok;
  g_rl.rate_limited = 3;
  auto al_rl = nflow_studio_cli::summarize_gateway_alert(g_rl);
  CHECK(al_rl.tone == "warn" && al_rl.title == "Rate Limiting Observed");

  nflow_studio_cli::GatewayOverviewSummary g_bdg = g_rl;
  g_bdg.daily_budget_usd = 10.0;
  g_bdg.budget_pct = 95.0;
  auto al_near = nflow_studio_cli::summarize_gateway_alert(g_bdg);
  CHECK(al_near.tone == "warn" && al_near.title == "Daily Budget Near Cap");

  g_bdg.budget_pct = 100.0;
  auto al_cap = nflow_studio_cli::summarize_gateway_alert(g_bdg);
  CHECK(al_cap.tone == "err" && al_cap.title == "Daily Budget Cap Reached");
}

static void test_studio_tab_meta() {
  CHECK(nflow_studio_cli::studio_tab_count() == 5U);
  const auto &t0 = nflow_studio_cli::studio_tab_meta(0);
  CHECK(std::strcmp(t0.id, "overview") == 0);
  CHECK(std::strcmp(t0.short_label, "Overview") == 0);
  CHECK(std::strcmp(t0.gtk_label, "Overview") == 0);
  CHECK(std::strcmp(t0.title, "Gateway Overview & Administration") == 0);
  CHECK(t0.subtitle && t0.subtitle[0] != '\0');

  const auto &t2 = nflow_studio_cli::studio_tab_meta(2);
  CHECK(std::strcmp(t2.id, "traces") == 0);
  CHECK(std::strcmp(t2.short_label, "Traces") == 0);
  CHECK(std::strcmp(t2.gtk_label, "Traces & nbase") == 0);

  const auto &t4 = nflow_studio_cli::studio_tab_meta(4);
  CHECK(std::strcmp(t4.id, "config") == 0);
  CHECK(std::strcmp(t4.short_label, "Config") == 0);
  CHECK(std::strcmp(t4.gtk_label, "Configuration") == 0);

  /* Out-of-range indices clamp cleanly to Overview */
  CHECK(std::strcmp(nflow_studio_cli::studio_tab_meta(-1).id, "overview") == 0);
  CHECK(std::strcmp(nflow_studio_cli::studio_tab_meta(99).id, "overview") == 0);
}

static void test_studio_button_variant() {
  using nflow_studio_cli::StudioButtonVariant;
  CHECK(nflow_studio_cli::classify_studio_button_variant(false, false) == StudioButtonVariant::SECONDARY);
  CHECK(nflow_studio_cli::classify_studio_button_variant(true, false) == StudioButtonVariant::PRIMARY);
  CHECK(nflow_studio_cli::classify_studio_button_variant(false, true) == StudioButtonVariant::DANGER);
  CHECK(nflow_studio_cli::classify_studio_button_variant(true, true) == StudioButtonVariant::DANGER);
  CHECK(std::strcmp(nflow_studio_cli::studio_button_variant_name(StudioButtonVariant::SECONDARY), "secondary") == 0);
  CHECK(std::strcmp(nflow_studio_cli::studio_button_variant_name(StudioButtonVariant::PRIMARY), "primary") == 0);
  CHECK(std::strcmp(nflow_studio_cli::studio_button_variant_name(StudioButtonVariant::DANGER), "danger") == 0);
}

static void test_tab_detail_output_meta() {
  for (int i = 0; i < 5; i++) {
    const auto m = nflow_studio_cli::tab_detail_output_meta(i);
    CHECK(m.title != nullptr && m.title[0] != '\0');
    CHECK(m.empty_hint != nullptr && m.empty_hint[0] != '\0');
  }
  const auto m0 = nflow_studio_cli::tab_detail_output_meta(0);
  const auto m_neg = nflow_studio_cli::tab_detail_output_meta(-1);
  const auto m_oob = nflow_studio_cli::tab_detail_output_meta(99);
  CHECK(std::strcmp(m_neg.title, m0.title) == 0);
  CHECK(std::strcmp(m_oob.title, m0.title) == 0);
}

static void test_studio_section_copy() {
  const auto s = nflow_studio_cli::studio_section_copy();
  CHECK(s.mcp_divider != nullptr && s.mcp_divider[0] != '\0');
  CHECK(s.providers_toolbar != nullptr && s.providers_toolbar[0] != '\0');
  CHECK(s.traces_toolbar != nullptr && s.traces_toolbar[0] != '\0');
  CHECK(s.prompts_toolbar != nullptr && s.prompts_toolbar[0] != '\0');
}

static void test_format_provider_list_item() {
  const auto ok_item = nflow_studio_cli::format_provider_list_item(
      "openai", "gpt-", "127.0.0.1", 11434, "/v1", 42, 1, true, false);
  CHECK(ok_item.title == "openai [DEFAULT]  (gpt-)");
  CHECK(ok_item.subtitle.find("127.0.0.1:11434/v1") != std::string::npos);
  CHECK(ok_item.subtitle.find("reqs=42") != std::string::npos);
  CHECK(ok_item.subtitle.find("errs=1") != std::string::npos);
  CHECK(ok_item.badge == "CLOSED");
  CHECK(std::strcmp(ok_item.tone, "ok") == 0);

  const auto err_item = nflow_studio_cli::format_provider_list_item(
      "", nullptr, "", 0, nullptr, 0, 5, false, true);
  CHECK(err_item.title == "provider");
  CHECK(err_item.badge == "CIRCUIT OPEN");
  CHECK(std::strcmp(err_item.tone, "err") == 0);
}

static void test_paginate_traces_json() {
  const auto empty = nflow_studio_cli::paginate_traces_json("{\"traces\":[]}", 2U, 10U);
  CHECK(empty.total_items == 0U);
  CHECK(empty.page == 0U);
  CHECK(!empty.can_prev && !empty.can_next);
  CHECK(empty.info == "Page 0 of 0  (0 traces)");
  CHECK(empty.page_json == "{\"traces\":[]}");

  std::string raw = "{\"traces\":[";
  for (int i = 1; i <= 25; ++i) {
    if (i > 1) raw.push_back(',');
    raw += "{\"id\":" + std::to_string(i) + ",\"model\":\"m\"}";
  }
  raw += "]}";

  const auto p0 = nflow_studio_cli::paginate_traces_json(raw, 0U, 10U);
  CHECK(p0.total_items == 25U);
  CHECK(p0.total_pages == 3U);
  CHECK(p0.page == 0U);
  CHECK(p0.shown_from == 1U);
  CHECK(p0.shown_to == 10U);
  CHECK(!p0.can_prev && p0.can_next);
  CHECK(p0.info == "Page 1 of 3  (1-10 of 25)");
  CHECK(p0.page_json.find("\"id\":1,") != std::string::npos);
  CHECK(p0.page_json.find("\"id\":11,") == std::string::npos);

  const auto p1 = nflow_studio_cli::paginate_traces_json(raw, 1U, 10U);
  CHECK(p1.page == 1U);
  CHECK(p1.shown_from == 11U);
  CHECK(p1.shown_to == 20U);
  CHECK(p1.can_prev && p1.can_next);
  CHECK(p1.info == "Page 2 of 3  (11-20 of 25)");
  CHECK(p1.page_json.find("\"id\":11,") != std::string::npos);
  CHECK(p1.page_json.find("\"id\":20,") != std::string::npos);

  const auto p_clamped = nflow_studio_cli::paginate_traces_json(raw, 99U, 0U);
  CHECK(p_clamped.page_size == 10U);
  CHECK(p_clamped.page == 2U);
  CHECK(p_clamped.shown_from == 21U);
  CHECK(p_clamped.shown_to == 25U);
  CHECK(p_clamped.can_prev && !p_clamped.can_next);
  CHECK(p_clamped.info == "Page 3 of 3  (21-25 of 25)");
  CHECK(p_clamped.page_json.find("\"id\":25,") != std::string::npos);
}

static void test_confirm_copy_helpers() {
  const auto dp = nflow_studio_cli::confirm_delete_provider_copy("openai");
  CHECK(dp.title == "Delete Provider");
  CHECK(dp.message == "Delete provider 'openai' from gateway routing?");
  CHECK(std::strcmp(dp.confirm_label, "Delete") == 0);

  const auto dp_empty = nflow_studio_cli::confirm_delete_provider_copy("");
  CHECK(dp_empty.message.find("'provider'") != std::string::npos);

  const auto dpr = nflow_studio_cli::confirm_delete_prompt_copy("sys-v1");
  CHECK(dpr.title == "Delete Prompt");
  CHECK(dpr.message == "Delete prompt 'sys-v1' and its stored versions?");
  CHECK(std::strcmp(dpr.confirm_label, "Delete") == 0);

  const auto cc = nflow_studio_cli::confirm_clear_cache_copy();
  CHECK(cc.title == "Clear Exact Cache");
  CHECK(std::strcmp(cc.confirm_label, "Clear") == 0);

  const auto ct = nflow_studio_cli::confirm_clear_traces_copy();
  CHECK(ct.title == "Clear Gateway Traces");
  CHECK(std::strcmp(ct.confirm_label, "Clear") == 0);
}

static void test_format_trace_list_item() {
  const auto ok = nflow_studio_cli::format_trace_list_item(
      3, "gpt-4o-mini", "200", "42", "HIT-EXACT", "openai");
  CHECK(ok.title == "#3  gpt-4o-mini");
  CHECK(ok.label == "#3  gpt-4o-mini  (200, 42ms)");
  CHECK(ok.subtitle.find("status=200") != std::string::npos);
  CHECK(ok.subtitle.find("latency=42ms") != std::string::npos);
  CHECK(ok.subtitle.find("cache=HIT-EXACT") != std::string::npos);
  CHECK(ok.subtitle.find("openai") != std::string::npos);
  CHECK(ok.badge == "200");
  CHECK(!ok.badge_danger && !ok.badge_neutral);

  const auto err = nflow_studio_cli::format_trace_list_item(
      7, "claude-3-5", "502", "180");
  CHECK(err.badge == "502");
  CHECK(err.badge_danger && !err.badge_neutral);

  const auto empty = nflow_studio_cli::format_trace_list_item(1, "", "", "");
  CHECK(empty.title == "#1  trace");
  CHECK(empty.label == "#1  trace  (-, 0ms)");
  CHECK(empty.badge == "-");
  CHECK(!empty.badge_danger && empty.badge_neutral);
}

static void test_count_trace_filter_matches() {
  CHECK(std::strcmp(nflow_studio_cli::trace_filter_chip_short_label(0), "All") == 0);
  CHECK(std::strcmp(nflow_studio_cli::trace_filter_chip_short_label(1), "Cached") == 0);
  CHECK(std::strcmp(nflow_studio_cli::trace_filter_chip_short_label(2), "Errors") == 0);
  CHECK(std::strcmp(nflow_studio_cli::trace_filter_chip_short_label(3), "2xx OK") == 0);
  CHECK(std::strcmp(nflow_studio_cli::trace_filter_chip_short_label(99), "All") == 0);

  const auto empty = nflow_studio_cli::count_trace_filter_matches("{\"traces\":[]}");
  CHECK(empty.all == 0U && empty.cached == 0U && empty.errors == 0U && empty.ok_2xx == 0U);

  const std::string raw =
      "{\"traces\":["
      "{\"id\":1,\"provider\":\"openai\",\"model\":\"gpt-4o\",\"status\":200,\"cache\":\"HIT-EXACT\"},"
      "{\"id\":2,\"provider\":\"openai\",\"model\":\"gpt-4o-mini\",\"status\":502,\"cache\":\"MISS\"},"
      "{\"id\":3,\"provider\":\"anthropic\",\"model\":\"claude-3-5\",\"status\":200,\"cache\":\"HIT-SEMANTIC\"},"
      "{\"id\":4,\"provider\":\"anthropic\",\"model\":\"claude-3-5\",\"status\":201,\"cache\":\"MISS\"}"
      "]}";
  const auto all_cnt = nflow_studio_cli::count_trace_filter_matches(raw);
  CHECK(all_cnt.all == 4U);
  CHECK(all_cnt.cached == 2U);
  CHECK(all_cnt.errors == 1U);
  CHECK(all_cnt.ok_2xx == 3U);

  const auto openai_cnt = nflow_studio_cli::count_trace_filter_matches(raw, "  OpenAI ");
  CHECK(openai_cnt.all == 2U);
  CHECK(openai_cnt.cached == 1U);
  CHECK(openai_cnt.errors == 1U);
  CHECK(openai_cnt.ok_2xx == 1U);
}

static void test_config_toggle_status_helpers() {
  CHECK(nflow_studio_cli::format_config_toggle_status(true, false) ==
        "Cache policy: Exact ON | Semantic OFF (click Apply/Save to persist)");
  CHECK(nflow_studio_cli::format_config_toggle_status(false, false) ==
        "Cache policy: Exact OFF | Semantic OFF (click Apply/Save to persist)");
  CHECK(std::strcmp(nflow_studio_cli::config_toggle_status_tone(true, false), "ok") == 0);
  CHECK(std::strcmp(nflow_studio_cli::config_toggle_status_tone(false, true), "ok") == 0);
  CHECK(std::strcmp(nflow_studio_cli::config_toggle_status_tone(false, false), "warn") == 0);
}

static void test_health_status_indicators() {
  using nflow_studio_cli::summarize_health_indicators;

  const auto init_st = summarize_health_indicators(false, false, "");
  CHECK(init_st.gateway_label == "CHECKING...");
  CHECK(std::strcmp(init_st.gateway_tone, "neutral") == 0);
  CHECK(init_st.nbase_label == "nbase: ...");
  CHECK(std::strcmp(init_st.nbase_tone, "neutral") == 0);

  const auto off_st = summarize_health_indicators(true, false, "");
  CHECK(off_st.gateway_label == "OFFLINE");
  CHECK(std::strcmp(off_st.gateway_tone, "err") == 0);
  CHECK(off_st.nbase_label == "nbase: OFFLINE");
  CHECK(std::strcmp(off_st.nbase_tone, "neutral") == 0);

  const auto ok_st = summarize_health_indicators(
      true, true,
      "{\"status\":\"ok\",\"open_circuits\":0,\"semantic_cache\":true,\"nbase_reachable\":true}");
  CHECK(ok_st.gateway_label == "GATEWAY RUNNING");
  CHECK(std::strcmp(ok_st.gateway_tone, "ok") == 0);
  CHECK(ok_st.nbase_label == "nbase: ONLINE");
  CHECK(std::strcmp(ok_st.nbase_tone, "ok") == 0);
  CHECK(ok_st.nbase_reachable && ok_st.semantic_cache && ok_st.open_circuits == 0);

  const auto warn_st = summarize_health_indicators(
      true, true,
      "{\"status\":\"ok\",\"open_circuits\":2,\"semantic_cache\":true,\"nbase_reachable\":false}");
  CHECK(warn_st.gateway_label == "DEGRADED (2 open)");
  CHECK(std::strcmp(warn_st.gateway_tone, "warn") == 0);
  CHECK(warn_st.nbase_label == "nbase: UNREACHABLE");
  CHECK(std::strcmp(warn_st.nbase_tone, "warn") == 0);
  CHECK(!warn_st.nbase_reachable && warn_st.semantic_cache && warn_st.open_circuits == 2);

  const auto standby_st = summarize_health_indicators(
      true, true,
      "{\"status\":\"ok\",\"open_circuits\":0,\"semantic_cache\":false,\"nbase_reachable\":false}");
  CHECK(standby_st.gateway_label == "GATEWAY RUNNING");
  CHECK(std::strcmp(standby_st.gateway_tone, "ok") == 0);
  CHECK(standby_st.nbase_label == "nbase: STANDBY");
  CHECK(std::strcmp(standby_st.nbase_tone, "neutral") == 0);
}

static void test_mcp_accordion_copy() {
  const auto open_ac = nflow_studio_cli::format_mcp_accordion_copy(true);
  CHECK(std::strcmp(open_ac.title, "VS Code / Copilot .mcp.json") == 0);
  CHECK(std::strcmp(open_ac.gtk_title, "VS Code / Copilot .mcp.json  (25 MCP tools)") == 0);
  CHECK(std::strcmp(open_ac.summary, "25 tools  |  Open") == 0);

  const auto closed_ac = nflow_studio_cli::format_mcp_accordion_copy(false);
  CHECK(std::strcmp(closed_ac.title, open_ac.title) == 0);
  CHECK(std::strcmp(closed_ac.summary, "25 tools  |  Closed") == 0);
}

static void test_studio_breadcrumbs() {
  const auto bc0 = nflow_studio_cli::format_studio_breadcrumbs(0);
  CHECK(std::strcmp(bc0.root, "nflow-studio") == 0);
  CHECK(std::strcmp(bc0.section, "Overview") == 0);

  const auto bc3 = nflow_studio_cli::format_studio_breadcrumbs(3);
  CHECK(std::strcmp(bc3.root, "nflow-studio") == 0);
  CHECK(std::strcmp(bc3.section, "Prompts & Evals") == 0);

  const auto bc_oob = nflow_studio_cli::format_studio_breadcrumbs(99);
  CHECK(std::strcmp(bc_oob.section, "Overview") == 0);
}

static void test_format_update_stepper() {
  using nflow_studio_cli::format_update_stepper;

  const auto idle = format_update_stepper("Not checked yet.", false);
  CHECK(std::strcmp(idle.labels[0], "Check") == 0);
  CHECK(std::strcmp(idle.labels[1], "Verify SHA-256") == 0);
  CHECK(std::strcmp(idle.labels[2], "Install") == 0);
  CHECK(idle.states[0] == 0 && idle.states[1] == 0 && idle.states[2] == 0);

  const auto checking = format_update_stepper("Checking GitHub Releases...", true);
  CHECK(checking.states[0] == 1 && checking.states[1] == 0 && checking.states[2] == 0);

  const auto verifying = format_update_stepper("Downloading v2.4.36 & verifying SHA-256...", true);
  CHECK(verifying.states[0] == 2 && verifying.states[1] == 1 && verifying.states[2] == 0);

  const auto installing = format_update_stepper("Installing update package...", true);
  CHECK(installing.states[0] == 2 && installing.states[1] == 2 && installing.states[2] == 1);

  const auto done = format_update_stepper("Verified & launched: nflow-2.4.36-setup.exe", false);
  CHECK(done.states[0] == 2 && done.states[1] == 2 && done.states[2] == 2);

  const auto up_to_date = format_update_stepper("Up to date: v2.4.35 (latest: v2.4.35)", false);
  CHECK(up_to_date.states[0] == 2 && up_to_date.states[1] == 0 && up_to_date.states[2] == 0);

  const auto available = format_update_stepper("Update available: v2.4.36", false);
  CHECK(available.states[0] == 2 && available.states[1] == 1 && available.states[2] == 0);

  const auto err_chk = format_update_stepper("Update check failed (cannot reach GitHub Releases).", false);
  CHECK(err_chk.states[0] == 1 && err_chk.states[1] == 0 && err_chk.states[2] == 0);

  const auto err_sha = format_update_stepper("Update failed: SHA-256 mismatch", false);
  CHECK(err_sha.states[0] == 2 && err_sha.states[1] == 1 && err_sha.states[2] == 0);
}

static void test_format_activity_spinner() {
  using nflow_studio_cli::format_activity_spinner;

  const auto loading = format_activity_spinner(false, false, "");
  CHECK(loading.active);
  CHECK(loading.size_px == 16);
  CHECK(loading.label == "Connecting to nflowd AI Gateway...");

  const auto checking = format_activity_spinner(true, true, "Downloading v2.4.36 & verifying SHA-256...");
  CHECK(checking.active);
  CHECK(checking.label == "Downloading v2.4.36 & verifying SHA-256...");

  const auto busy_empty = format_activity_spinner(true, true, "");
  CHECK(busy_empty.active);
  CHECK(busy_empty.label == "Checking GitHub Releases...");

  const auto idle = format_activity_spinner(true, false, "Up to date");
  CHECK(!idle.active);
  CHECK(idle.label.empty());
}

static void test_studio_shortcuts() {
  using nflow_studio_cli::StudioShortcutAction;
  using nflow_studio_cli::resolve_studio_shortcut;
  using nflow_studio_cli::shortcut_target_tab;

  const auto *hints = nflow_studio_cli::studio_shortcut_hints();
  CHECK(nflow_studio_cli::studio_shortcut_hint_count() == 4U);
  CHECK(hints != nullptr);
  CHECK(std::strcmp(hints[0].keys[0], "Ctrl") == 0 && std::strcmp(hints[0].keys[1], "1-5") == 0);
  CHECK(std::strcmp(hints[1].label, "Refresh") == 0);
  CHECK(std::strcmp(hints[2].label, "Search") == 0);
  CHECK(std::strcmp(hints[3].label, "Theme") == 0);

  CHECK(resolve_studio_shortcut(false, 'r', false) == StudioShortcutAction::NONE);
  CHECK(resolve_studio_shortcut(false, 0U, true) == StudioShortcutAction::REFRESH);
  CHECK(resolve_studio_shortcut(true, 'r', false) == StudioShortcutAction::REFRESH);
  CHECK(resolve_studio_shortcut(true, 'R', false) == StudioShortcutAction::REFRESH);
  CHECK(resolve_studio_shortcut(true, 'd', false) == StudioShortcutAction::TOGGLE_THEME);
  CHECK(resolve_studio_shortcut(true, 'F', false) == StudioShortcutAction::FOCUS_TRACE_SEARCH);
  CHECK(resolve_studio_shortcut(true, '1', false) == StudioShortcutAction::TAB_OVERVIEW);
  CHECK(resolve_studio_shortcut(true, '5', false) == StudioShortcutAction::TAB_CONFIG);
  CHECK(resolve_studio_shortcut(true, 'z', false) == StudioShortcutAction::NONE);

  CHECK(shortcut_target_tab(StudioShortcutAction::TAB_OVERVIEW) == 0);
  CHECK(shortcut_target_tab(StudioShortcutAction::TAB_PROVIDERS) == 1);
  CHECK(shortcut_target_tab(StudioShortcutAction::TAB_TRACES) == 2);
  CHECK(shortcut_target_tab(StudioShortcutAction::TAB_PROMPTS) == 3);
  CHECK(shortcut_target_tab(StudioShortcutAction::TAB_CONFIG) == 4);
  CHECK(shortcut_target_tab(StudioShortcutAction::FOCUS_TRACE_SEARCH) == 2);
  CHECK(shortcut_target_tab(StudioShortcutAction::REFRESH) == -1);
}

static void test_format_copy_button_label() {
  using nflow_studio_cli::format_copy_button_label;

  CHECK(std::strcmp(format_copy_button_label("Copy MCP", false), "Copy MCP") == 0);
  CHECK(std::strcmp(format_copy_button_label("Copy MCP", true), "Copied!") == 0);
  CHECK(std::strcmp(format_copy_button_label("Copy", false), "Copy") == 0);
  CHECK(std::strcmp(format_copy_button_label(nullptr, false), "Copy") == 0);
  CHECK(std::strcmp(format_copy_button_label("", false), "Copy") == 0);
  CHECK(std::strcmp(format_copy_button_label(nullptr, true), "Copied!") == 0);
}

static void test_format_cache_mode_tag() {
  using nflow_studio_cli::format_cache_mode_tag;

  const auto both = format_cache_mode_tag(true, true);
  CHECK(std::strcmp(both.label, "Exact + Semantic") == 0 && std::strcmp(both.tone, "ok") == 0);

  const auto exact = format_cache_mode_tag(true, false);
  CHECK(std::strcmp(exact.label, "Exact Only") == 0 && std::strcmp(exact.tone, "ok") == 0);

  const auto sem = format_cache_mode_tag(false, true);
  CHECK(std::strcmp(sem.label, "Semantic Only") == 0 && std::strcmp(sem.tone, "warn") == 0);

  const auto off = format_cache_mode_tag(false, false);
  CHECK(std::strcmp(off.label, "Cache Off") == 0 && std::strcmp(off.tone, "neutral") == 0);
}

static void test_format_gateway_avatar() {
  using nflow_studio_cli::format_gateway_avatar;

  const auto on = format_gateway_avatar(true);
  CHECK(std::strcmp(on.label, "N Flow") == 0);
  CHECK(std::strcmp(on.tooltip, "nflow Gateway Online") == 0);
  CHECK(std::strcmp(on.tone, "ok") == 0);

  const auto off = format_gateway_avatar(false);
  CHECK(std::strcmp(off.label, "N Flow") == 0);
  CHECK(std::strcmp(off.tooltip, "nflow Gateway Offline") == 0);
  CHECK(std::strcmp(off.tone, "neutral") == 0);
}

static void test_build_gateway_timeline() {
  using nflow_studio_cli::build_gateway_timeline;

  const auto on_both = build_gateway_timeline(true, true, true, 2U, "Up to date (v2.4.35)");
  CHECK(on_both[0].title == "Gateway" && on_both[0].meta == "Online" && on_both[0].tone == "ok");
  CHECK(on_both[0].desc == "2 providers active");
  CHECK(on_both[1].title == "Cache" && on_both[1].meta == "Exact + Semantic" && on_both[1].tone == "ok");
  CHECK(on_both[2].title == "Updates" && on_both[2].meta == "Up to date (v2.4.35)");

  const auto on_one = build_gateway_timeline(true, false, true, 1U, "");
  CHECK(on_one[0].desc == "1 provider active");
  CHECK(on_one[1].meta == "Semantic Only" && on_one[1].tone == "warn");
  CHECK(on_one[2].meta == "Not checked yet." && on_one[2].tone == "neutral");

  const auto off = build_gateway_timeline(false, false, false, 0U, "Update check failed: timeout");
  CHECK(off[0].meta == "Offline" && off[0].tone == "err");
  CHECK(off[1].meta == "Cache Off" && off[1].tone == "neutral");
  CHECK(off[2].title == "Updates" && off[2].tone == "err");
}

static void test_format_mcp_callout() {
  using nflow_studio_cli::format_mcp_callout;

  const auto local_ip = format_mcp_callout("http://127.0.0.1:8787");
  CHECK(std::strcmp(local_ip.tone, "neutral") == 0);
  CHECK(local_ip.title != nullptr && local_ip.title[0] != '\0');
  CHECK(std::string(local_ip.body).find(".mcp.json") != std::string::npos);

  const auto local_name = format_mcp_callout("http://localhost:8787");
  CHECK(std::strcmp(local_name.tone, "neutral") == 0);

  const auto local_v6 = format_mcp_callout("http://[::1]:8787");
  CHECK(std::strcmp(local_v6.tone, "neutral") == 0);

  const auto empty_url = format_mcp_callout("");
  CHECK(std::strcmp(empty_url.tone, "neutral") == 0);

  const auto remote_https = format_mcp_callout("https://gateway.example.com:8787");
  CHECK(std::strcmp(remote_https.tone, "warn") == 0);
  CHECK(std::string(remote_https.body).find("NFLOW_API_KEY") != std::string::npos);

  const auto remote_lan = format_mcp_callout("http://192.168.1.10:8787");
  CHECK(std::strcmp(remote_lan.tone, "warn") == 0);
}

static void test_trace_filter_segmented_labels() {
  using nflow_studio_cli::trace_filter_chip_short_label;
  using nflow_studio_cli::trace_filter_segmented_labels;

  size_t count = 0U;
  const char *const *labels = trace_filter_segmented_labels(&count);
  CHECK(labels != nullptr);
  CHECK(count == 4U);
  for (size_t i = 0U; i < count; ++i) {
    CHECK(labels[i] != nullptr);
    CHECK(std::strcmp(labels[i], trace_filter_chip_short_label(static_cast<int>(i))) == 0);
  }
  CHECK(trace_filter_segmented_labels(nullptr) == labels);
}

int main() {
  test_parse_studio_args();
  test_build_config_patch_json();
  test_parse_double_range();
  test_prompt_and_eval_builders();
  test_provider_and_path_builders();
  test_status_and_badge_tone_helpers();
  test_studio_tab_meta();
  test_studio_button_variant();
  test_tab_detail_output_meta();
  test_studio_section_copy();
  test_format_provider_list_item();
  test_paginate_traces_json();
  test_confirm_copy_helpers();
  test_format_trace_list_item();
  test_count_trace_filter_matches();
  test_config_toggle_status_helpers();
  test_health_status_indicators();
  test_mcp_accordion_copy();
  test_studio_breadcrumbs();
  test_format_update_stepper();
  test_format_activity_spinner();
  test_studio_shortcuts();
  test_format_copy_button_label();
  test_format_cache_mode_tag();
  test_format_gateway_avatar();
  test_build_gateway_timeline();
  test_format_mcp_callout();
  test_trace_filter_segmented_labels();
  if (g_failures > 0) {
    std::fprintf(stderr, "test_studio_cli: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("test_studio_cli: ALL PASSED\n");
  return 0;
}
