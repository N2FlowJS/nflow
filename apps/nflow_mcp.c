#include "nflow.h"
#include "http.h"
#include "json.h"

#ifdef _WIN32
#include <winsock2.h>
#endif
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char g_host[128] = "127.0.0.1";
static uint16_t g_port = 8787;
static char g_api_key[256] = "";

static const char *skip_ws(const char *p) {
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  return p;
}

static const char *find_top_level_key(const char *obj, const char *key) {
  if (!obj || !key) return NULL;
  const char *p = skip_ws(obj);
  if (*p != '{') return NULL;
  size_t klen = strlen(key);
  p++;
  int depth = 1;
  bool in_str = false;
  while (*p != '\0' && depth > 0) {
    if (in_str) {
      if (*p == '\\') {
        if (p[1] == '\0') return NULL;
        p += 2;
        continue;
      }
      if (*p == '"') in_str = false;
      p++;
      continue;
    }
    p = skip_ws(p);
    if (*p == '\0') return NULL;
    if (depth == 1 && *p == '"') {
      const char *ks = p + 1;
      const char *ke = ks;
      while (*ke != '\0' && *ke != '"') {
        if (*ke == '\\') {
          if (ke[1] == '\0') return NULL;
          ke += 2;
        } else {
          ke++;
        }
      }
      if (*ke != '"') return NULL;
      bool match = ((size_t)(ke - ks) == klen && strncmp(ks, key, klen) == 0);
      const char *after = skip_ws(ke + 1);
      if (*after == ':') {
        const char *val = skip_ws(after + 1);
        if (match) return val;
        if (*val == '"') {
          p = val + 1;
          in_str = true;
        } else {
          p = val;
        }
        continue;
      }
      p = after;
      continue;
    }
    if (*p == '"') {
      in_str = true;
    } else if (*p == '{' || *p == '[') {
      depth++;
    } else if (*p == '}' || *p == ']') {
      depth--;
      if (depth == 0) return NULL;
    }
    p++;
  }
  return NULL;
}

static bool extract_top_level_string(const char *obj, const char *key, char *out, size_t cap) {
  if (!obj || !key || !out || cap == 0) return false;
  const char *p = find_top_level_key(obj, key);
  if (!p || *p != '"') return false;
  p++;
  size_t j = 0;
  while (*p != '\0' && *p != '"') {
    if (*p == '\\') {
      if (p[1] == '\0') return false;
      p++;
      char ch = *p;
      switch (ch) {
        case '"':  ch = '"';  break;
        case '\\': ch = '\\'; break;
        case '/':  ch = '/';  break;
        case 'b':  ch = '\b'; break;
        case 'f':  ch = '\f'; break;
        case 'n':  ch = '\n'; break;
        case 'r':  ch = '\r'; break;
        case 't':  ch = '\t'; break;
        default:   break;
      }
      if (j + 1 >= cap) return false;
      out[j++] = ch;
      p++;
    } else {
      if (j + 1 >= cap) return false;
      out[j++] = *p++;
    }
  }
  if (*p != '"') return false;
  out[j] = '\0';
  return true;
}

static void write_tool_result(const char *id_raw, const char *text, bool is_err) {
  const char *src = text ? text : "";
  size_t tlen = strlen(src);
  if (tlen > (SIZE_MAX - 16) / 6) {
    printf(
        "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"Response too large\"}],\"isError\":true}}\n",
        id_raw);
    fflush(stdout);
    return;
  }
  size_t ecap = tlen * 6 + 16;
  char *esc = (char *)malloc(ecap);
  if (!esc) return;
  nflow_json_escape(src, esc, ecap);
  printf(
      "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],\"isError\":%s}}\n",
      id_raw,
      esc,
      is_err ? "true" : "false");
  fflush(stdout);
  free(esc);
}

static bool extract_id_raw(const char *line, char *out, size_t cap) {
  if (!line || !out || cap < 2) return false;
  const char *p = find_top_level_key(line, "id");
  if (!p) return false;
  size_t j = 0;
  if (*p == '"') {
    out[j++] = *p++;
    while (*p != '\0' && *p != '"') {
      if (*p == '\\') {
        if (p[1] == '\0' || j + 3 >= cap) return false;
        out[j++] = *p++;
        out[j++] = *p++;
      } else {
        if (j + 2 >= cap) return false;
        out[j++] = *p++;
      }
    }
    if (*p != '"') return false;
    out[j++] = *p;
  } else {
    while (*p != '\0' && *p != ',' && *p != '}' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
      if (j + 1 >= cap) return false;
      out[j++] = *p++;
    }
  }
  out[j] = '\0';
  return j > 0;
}

static void handle_tools_list(const char *id_raw) {
  static const char *const k_tools[] = {
      "{\"name\":\"nflow_health\",\"description\":\"Check nflow gateway deep readiness and nbase reachability\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_stats\",\"description\":\"Get gateway KPIs: requests, cache hit rate, avg/min/max/p95 latency, daily spend\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_providers\",\"description\":\"List configured LLM providers and circuit breaker states\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_providers_health\",\"description\":\"Probe live health and reachability of configured LLM providers\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_add_provider\",\"description\":\"Register or update an LLM provider route at runtime\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"url\":{\"type\":\"string\"},\"model_prefix\":{\"type\":\"string\"},\"api_key\":{\"type\":\"string\"},\"cost_per_1k_prompt\":{\"type\":\"number\"},\"cost_per_1k_completion\":{\"type\":\"number\"},\"is_default\":{\"type\":\"boolean\"}},\"required\":[\"name\",\"url\"]}}",
      "{\"name\":\"nflow_delete_provider\",\"description\":\"Delete a configured LLM provider by name\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"}},\"required\":[\"name\"]}}",
      "{\"name\":\"nflow_save_providers\",\"description\":\"Persist active provider configuration to disk (optional target path)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"}}}}",
      "{\"name\":\"nflow_reset_circuit\",\"description\":\"Reset an OPEN circuit breaker for a provider\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"}},\"required\":[\"name\"]}}",
      "{\"name\":\"nflow_search_traces\",\"description\":\"BM25 search persisted traces stored in nbase\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"query\":{\"type\":\"string\"},\"k\":{\"type\":\"integer\"}},\"required\":[\"query\"]}}",
      "{\"name\":\"nflow_list_prompts\",\"description\":\"List versioned prompts in the nflow registry\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_get_prompt\",\"description\":\"Fetch version history for a named prompt\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"}},\"required\":[\"name\"]}}",
      "{\"name\":\"nflow_save_prompt\",\"description\":\"Save a new prompt version\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"system\":{\"type\":\"string\"},\"user_template\":{\"type\":\"string\"}},\"required\":[\"name\",\"system\"]}}",
      "{\"name\":\"nflow_delete_prompt\",\"description\":\"Delete all versions of a named prompt\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"}},\"required\":[\"name\"]}}",
      "{\"name\":\"nflow_run_eval\",\"description\":\"Run an automated eval assertion against a model\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"model\":{\"type\":\"string\"},\"input\":{\"type\":\"string\"},\"expected_contains\":{\"type\":\"string\"}},\"required\":[\"input\"]}}",
      "{\"name\":\"nflow_eval_batch\",\"description\":\"Run a batch eval suite against nflowd (up to 32 cases)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"cases\":{\"type\":\"array\",\"items\":{\"type\":\"object\"}},\"suite_json\":{\"type\":\"string\"}}}}",
      "{\"name\":\"nflow_compare_models\",\"description\":\"Compare two models A vs B on the same eval input\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"model_a\":{\"type\":\"string\"},\"model_b\":{\"type\":\"string\"},\"input\":{\"type\":\"string\"},\"expected_contains\":{\"type\":\"string\"}},\"required\":[\"model_a\",\"model_b\",\"input\"]}}",
      "{\"name\":\"nflow_clear_cache\",\"description\":\"Clear the exact in-memory response cache\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_clear_traces\",\"description\":\"Clear in-memory trace buffer and reset counters\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_get_config\",\"description\":\"Read active gateway configuration (budget, redaction, cache, rate limit)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_set_config\",\"description\":\"Update bounded runtime gateway settings (cache, rate limit, timeout, daily budget, embed model)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"enable_exact_cache\":{\"type\":\"boolean\"},\"enable_semantic_cache\":{\"type\":\"boolean\"},\"semantic_threshold\":{\"type\":\"number\"},\"cache_ttl_sec\":{\"type\":\"integer\"},\"rate_limit_rps\":{\"type\":\"integer\"},\"upstream_timeout_ms\":{\"type\":\"integer\"},\"daily_budget_usd\":{\"type\":\"number\"},\"embed_model\":{\"type\":\"string\"}}}}",
      "{\"name\":\"nflow_get_info\",\"description\":\"Read nflowd runtime info and compiled capabilities (TLS, SQLite, version)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_list_traces\",\"description\":\"List recent in-memory traces (works even when nbase is offline)\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"limit\":{\"type\":\"integer\"}}}}",
      "{\"name\":\"nflow_export_traces\",\"description\":\"Export recent in-memory traces as JSONL\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_check_update\",\"description\":\"Check GitHub Releases for a newer nflow version\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}",
      "{\"name\":\"nflow_memory_recall\",\"description\":\"Recall agent memories stored in connected nbase via nflowd\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"query\":{\"type\":\"string\"},\"k\":{\"type\":\"integer\"}},\"required\":[\"query\"]}}"
  };
  printf("{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"tools\":[", id_raw);
  for (size_t i = 0; i < sizeof(k_tools) / sizeof(k_tools[0]); i++) {
    if (i > 0) fputc(',', stdout);
    fputs(k_tools[i], stdout);
  }
  fputs("]}}\n", stdout);
  fflush(stdout);
}

static bool scan_json_array_span(const char *start, size_t *span_len, size_t *obj_count) {
  if (!start || *start != '[') return false;
  const char *p = start;
  int arr_depth = 0;
  int obj_depth = 0;
  bool in_str = false;
  size_t objects = 0;
  while (*p != '\0') {
    if (in_str) {
      if (*p == '\\') {
        if (p[1] == '\0') return false;
        p += 2;
        continue;
      }
      if (*p == '"') in_str = false;
      p++;
      continue;
    }
    if (*p == '"') {
      in_str = true;
    } else if (*p == '[') {
      arr_depth++;
    } else if (*p == ']') {
      arr_depth--;
      if (arr_depth == 0) {
        if (obj_depth != 0) return false;
        p++;
        if (span_len) *span_len = (size_t)(p - start);
        if (obj_count) *obj_count = objects;
        return true;
      }
    } else if (*p == '{') {
      obj_depth++;
    } else if (*p == '}') {
      if (obj_depth <= 0) return false;
      obj_depth--;
      if (obj_depth == 0 && arr_depth == 1) objects++;
    }
    p++;
  }
  return false;
}

static const char *args_object_start(const char *args) {
  if (!args) return NULL;
  const char *p = skip_ws(args);
  if (*p == '{') return p;
  if (strncmp(p, "\"arguments\"", 11) == 0) {
    p = skip_ws(p + 11);
    if (*p == ':') {
      p = skip_ws(p + 1);
      if (*p == '{') return p;
    }
  }
  return NULL;
}

/* Finds a top-level key in a JSON object and returns whether the key exists.
 * If the value is a balanced JSON array, sets *arr_start, *arr_len, *obj_count. */
static bool find_key_array_value(
    const char *obj,
    const char *key,
    bool *found_key,
    const char **arr_start,
    size_t *arr_len,
    size_t *obj_count) {
  if (found_key) *found_key = false;
  const char *val = find_top_level_key(obj, key);
  if (!val) return false;
  if (found_key) *found_key = true;
  if (*val != '[') return false;
  if (!scan_json_array_span(val, arr_len, obj_count)) return false;
  if (arr_start) *arr_start = val;
  return true;
}

static void call_http(const char *id_raw, const char *method, const char *path, const char *body) {
  nflow_http_response_t res;
  size_t blen = body ? strlen(body) : 0;
  nflow_status_t st = nflow_http_request(
      g_host, g_port, method, path, g_api_key, NULL, "application/json", body, blen, 15000, &res);
  if (st != NFLOW_OK) {
    write_tool_result(id_raw, "Failed to reach nflowd HTTP API", true);
    return;
  }
  write_tool_result(id_raw, res.body ? res.body : "{}", res.status_code >= 400);
  nflow_http_response_free(&res);
}

static void handle_tools_call(const char *id_raw, const char *line) {
  char name[64] = {0};
  const char *params = find_top_level_key(line, "params");
  if (!params || *params != '{' || !extract_top_level_string(params, "name", name, sizeof(name))) {
    write_tool_result(id_raw, "Missing tool name", true);
    return;
  }
  const char *args = find_top_level_key(params, "arguments");
  if (!args) {
    args = "{}";
  } else if (*args != '{') {
    write_tool_result(id_raw, "Invalid arguments object", true);
    return;
  }

  if (strcmp(name, "nflow_health") == 0) {
    call_http(id_raw, "GET", "/api/health/full", NULL);
  } else if (strcmp(name, "nflow_stats") == 0) {
    call_http(id_raw, "GET", "/api/stats", NULL);
  } else if (strcmp(name, "nflow_providers") == 0) {
    call_http(id_raw, "GET", "/api/providers", NULL);
  } else if (strcmp(name, "nflow_providers_health") == 0) {
    call_http(id_raw, "GET", "/api/providers/health", NULL);
  } else if (strcmp(name, "nflow_add_provider") == 0) {
    char pname[64] = {0}, purl[256] = {0}, prefix[64] = {0}, pkey[256] = {0};
    char phost[128];
    uint16_t pport = 0;
    double prompt_cost = 0.0, comp_cost = 0.0;
    bool is_default = false;
    (void)nflow_json_get_string(args, "name", pname, sizeof(pname));
    (void)nflow_json_get_string(args, "url", purl, sizeof(purl));
    (void)nflow_json_get_string(args, "model_prefix", prefix, sizeof(prefix));
    (void)nflow_json_get_string(args, "api_key", pkey, sizeof(pkey));
    (void)nflow_json_get_bool(args, "is_default", &is_default);
    if (pname[0] == '\0') {
      write_tool_result(id_raw, "Invalid or missing provider name", true);
      return;
    }
    if (purl[0] == '\0' || !nflow_parse_http_url(purl, phost, sizeof(phost), &pport, NULL, 0)) {
      write_tool_result(id_raw, "Invalid or missing provider URL", true);
      return;
    }
    if (nflow_json_get_double(args, "cost_per_1k_prompt", &prompt_cost)) {
      if (!isfinite(prompt_cost) || prompt_cost < 0.0 || prompt_cost > 1e6) {
        write_tool_result(id_raw, "cost_per_1k_prompt must be in [0, 1e6]", true);
        return;
      }
    }
    if (nflow_json_get_double(args, "cost_per_1k_completion", &comp_cost)) {
      if (!isfinite(comp_cost) || comp_cost < 0.0 || comp_cost > 1e6) {
        write_tool_result(id_raw, "cost_per_1k_completion must be in [0, 1e6]", true);
        return;
      }
    }
    char ename[256], eurl[512], epfx[256], ekey[512], body[1792];
    int n = -1;
    bool ok = (nflow_json_escape_exact(pname, ename, sizeof(ename)) &&
               nflow_json_escape_exact(purl, eurl, sizeof(eurl)) &&
               nflow_json_escape_exact(prefix, epfx, sizeof(epfx)) &&
               nflow_json_escape_exact(pkey, ekey, sizeof(ekey)));
    if (ok) {
      n = snprintf(
          body,
          sizeof(body),
          "{\"name\":\"%s\",\"url\":\"%s\",\"model_prefix\":\"%s\",\"api_key\":\"%s\","
          "\"cost_per_1k_prompt\":%.6f,\"cost_per_1k_completion\":%.6f,\"is_default\":%s}",
          ename,
          eurl,
          epfx,
          ekey,
          prompt_cost,
          comp_cost,
          is_default ? "true" : "false");
    }
    if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
      write_tool_result(id_raw, "Invalid or too-large provider payload", true);
      return;
    }
    call_http(id_raw, "POST", "/api/providers", body);
  } else if (strcmp(name, "nflow_delete_provider") == 0) {
    char pname[64] = {0}, enc[192], path[256];
    (void)nflow_json_get_string(args, "name", pname, sizeof(pname));
    if (pname[0] == '\0' || !nflow_url_encode_component(pname, enc, sizeof(enc))) {
      write_tool_result(id_raw, "Invalid or missing provider name", true);
      return;
    }
    snprintf(path, sizeof(path), "/api/providers/%s", enc);
    call_http(id_raw, "DELETE", path, NULL);
  } else if (strcmp(name, "nflow_save_providers") == 0) {
    char path_arg[256] = {0}, epath[512], body[576];
    if (nflow_json_get_string(args, "path", path_arg, sizeof(path_arg)) && path_arg[0] != '\0') {
      int n = -1;
      bool ok = nflow_json_escape_exact(path_arg, epath, sizeof(epath));
      if (ok) {
        n = snprintf(body, sizeof(body), "{\"path\":\"%s\"}", epath);
      }
      if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
        write_tool_result(id_raw, "Invalid or too-long providers file path", true);
        return;
      }
      call_http(id_raw, "POST", "/api/providers/save", body);
    } else {
      call_http(id_raw, "POST", "/api/providers/save", "{}");
    }
  } else if (strcmp(name, "nflow_reset_circuit") == 0) {
    char pname[64] = {0}, enc[192], path[256];
    (void)nflow_json_get_string(args, "name", pname, sizeof(pname));
    if (pname[0] == '\0' || !nflow_url_encode_component(pname, enc, sizeof(enc))) {
      write_tool_result(id_raw, "Invalid or missing provider name", true);
      return;
    }
    snprintf(path, sizeof(path), "/api/providers/%s/reset-circuit", enc);
    call_http(id_raw, "POST", path, "{}");
  } else if (strcmp(name, "nflow_search_traces") == 0) {
    char q[256] = {0}, enc[768], path[832];
    int64_t k = 20;
    (void)nflow_json_get_string(args, "query", q, sizeof(q));
    (void)nflow_json_get_i64(args, "k", &k);
    if (q[0] == '\0' || !nflow_url_encode_component(q, enc, sizeof(enc))) {
      write_tool_result(id_raw, "Invalid or missing search query", true);
      return;
    }
    snprintf(path, sizeof(path), "/api/traces/search?q=%s&k=%lld", enc, (long long)(k > 0 ? k : 20));
    call_http(id_raw, "GET", path, NULL);
  } else if (strcmp(name, "nflow_list_prompts") == 0) {
    call_http(id_raw, "GET", "/api/prompts", NULL);
  } else if (strcmp(name, "nflow_get_prompt") == 0) {
    char pn[64] = {0}, enc[192], path[256];
    (void)nflow_json_get_string(args, "name", pn, sizeof(pn));
    if (pn[0] == '\0' || !nflow_url_encode_component(pn, enc, sizeof(enc))) {
      write_tool_result(id_raw, "Invalid or missing prompt name", true);
      return;
    }
    snprintf(path, sizeof(path), "/api/prompts/%s", enc);
    call_http(id_raw, "GET", path, NULL);
  } else if (strcmp(name, "nflow_save_prompt") == 0) {
    char pn[64] = {0}, ps[1024] = {0}, pu[1024] = {0};
    char epn[192], eps[2048], epu[2048], body[4608];
    (void)nflow_json_get_string(args, "name", pn, sizeof(pn));
    (void)nflow_json_get_string(args, "system", ps, sizeof(ps));
    (void)nflow_json_get_string(args, "user_template", pu, sizeof(pu));
    int n = -1;
    bool ok = (pn[0] != '\0' &&
               nflow_json_escape_exact(pn, epn, sizeof(epn)) &&
               nflow_json_escape_exact(ps, eps, sizeof(eps)) &&
               nflow_json_escape_exact(pu, epu, sizeof(epu)));
    if (ok) {
      n = snprintf(body, sizeof(body), "{\"name\":\"%s\",\"system\":\"%s\",\"user_template\":\"%s\"}", epn, eps, epu);
    }
    if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
      write_tool_result(id_raw, "Invalid or too-large prompt payload", true);
      return;
    }
    call_http(id_raw, "POST", "/api/prompts", body);
  } else if (strcmp(name, "nflow_delete_prompt") == 0) {
    char pn[64] = {0}, enc[192], path[256];
    (void)nflow_json_get_string(args, "name", pn, sizeof(pn));
    if (pn[0] == '\0' || !nflow_url_encode_component(pn, enc, sizeof(enc))) {
      write_tool_result(id_raw, "Invalid or missing prompt name", true);
      return;
    }
    snprintf(path, sizeof(path), "/api/prompts/%s", enc);
    call_http(id_raw, "DELETE", path, NULL);
  } else if (strcmp(name, "nflow_run_eval") == 0) {
    char model[64] = "default", input[1024] = {0}, exp[256] = {0};
    char emodel[192], ein[2048], eexp[512], body[3072];
    (void)nflow_json_get_string(args, "model", model, sizeof(model));
    (void)nflow_json_get_string(args, "input", input, sizeof(input));
    (void)nflow_json_get_string(args, "expected_contains", exp, sizeof(exp));
    int n = -1;
    bool ok = (model[0] != '\0' && input[0] != '\0' &&
               nflow_json_escape_exact(model, emodel, sizeof(emodel)) &&
               nflow_json_escape_exact(input, ein, sizeof(ein)) &&
               nflow_json_escape_exact(exp, eexp, sizeof(eexp)));
    if (ok) {
      n = snprintf(body, sizeof(body), "{\"case_id\":\"mcp\",\"model\":\"%s\",\"input\":\"%s\",\"expected_contains\":\"%s\"}", emodel, ein, eexp);
    }
    if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
      write_tool_result(id_raw, "Invalid or too-large eval payload", true);
      return;
    }
    call_http(id_raw, "POST", "/api/evals/run", body);
  } else if (strcmp(name, "nflow_eval_batch") == 0) {
    const char *args_obj = args_object_start(args);
    bool found_cases = false;
    const char *arr = NULL;
    size_t arr_len = 0;
    size_t obj_count = 0;
    bool valid = false;
    char *suite = NULL;

    if (args_obj && find_key_array_value(args_obj, "cases", &found_cases, &arr, &arr_len, &obj_count)) {
      valid = true;
    } else if (found_cases) {
      write_tool_result(id_raw, "Invalid cases array for nflow_eval_batch", true);
      return;
    } else {
      const size_t suite_cap = 32768;
      suite = (char *)malloc(suite_cap);
      if (!suite) {
        write_tool_result(id_raw, "Out of memory", true);
        return;
      }
      if (!nflow_json_get_string(args, "suite_json", suite, suite_cap)) {
        free(suite);
        write_tool_result(id_raw, "Provide a non-empty cases array or suite_json string", true);
        return;
      }
      const char *s = skip_ws(suite);
      if (*s == '[') {
        if (scan_json_array_span(s, &arr_len, &obj_count) && *skip_ws(s + arr_len) == '\0') {
          arr = s;
          valid = true;
        }
      } else if (*s == '{') {
        bool inner_found = false;
        if (find_key_array_value(s, "cases", &inner_found, &arr, &arr_len, &obj_count)) {
          valid = true;
        }
      }
    }

    if (!valid || !arr || arr_len == 0 || arr_len > 32768 || obj_count == 0 || obj_count > 32) {
      free(suite);
      write_tool_result(id_raw, "Invalid or empty eval batch payload (expected 1..32 case objects)", true);
      return;
    }

    size_t body_cap = arr_len + 16;
    char *body = (char *)malloc(body_cap);
    if (!body) {
      free(suite);
      write_tool_result(id_raw, "Out of memory", true);
      return;
    }
    int n = snprintf(body, body_cap, "{\"cases\":%.*s}", (int)arr_len, arr);
    free(suite);
    if (n < 0 || (size_t)n >= body_cap) {
      free(body);
      write_tool_result(id_raw, "Failed to encode eval batch payload", true);
      return;
    }
    call_http(id_raw, "POST", "/api/evals/batch", body);
    free(body);
  } else if (strcmp(name, "nflow_compare_models") == 0) {
    char ma[64] = "default", mb[64] = "default", input[1024] = {0}, exp[256] = {0};
    char ema[192], emb[192], ein[2048], eexp[512], body[3328];
    (void)nflow_json_get_string(args, "model_a", ma, sizeof(ma));
    (void)nflow_json_get_string(args, "model_b", mb, sizeof(mb));
    (void)nflow_json_get_string(args, "input", input, sizeof(input));
    (void)nflow_json_get_string(args, "expected_contains", exp, sizeof(exp));
    int n = -1;
    bool ok = (ma[0] != '\0' && mb[0] != '\0' && input[0] != '\0' &&
               nflow_json_escape_exact(ma, ema, sizeof(ema)) &&
               nflow_json_escape_exact(mb, emb, sizeof(emb)) &&
               nflow_json_escape_exact(input, ein, sizeof(ein)) &&
               nflow_json_escape_exact(exp, eexp, sizeof(eexp)));
    if (ok) {
      n = snprintf(body, sizeof(body), "{\"model_a\":\"%s\",\"model_b\":\"%s\",\"input\":\"%s\",\"expected_contains\":\"%s\"}", ema, emb, ein, eexp);
    }
    if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
      write_tool_result(id_raw, "Invalid or too-large compare payload", true);
      return;
    }
    call_http(id_raw, "POST", "/api/evals/compare", body);
  } else if (strcmp(name, "nflow_clear_cache") == 0) {
    call_http(id_raw, "POST", "/api/cache/clear", "{}");
  } else if (strcmp(name, "nflow_clear_traces") == 0) {
    call_http(id_raw, "POST", "/api/traces/clear", "{}");
  } else if (strcmp(name, "nflow_get_config") == 0) {
    call_http(id_raw, "GET", "/api/config", NULL);
  } else if (strcmp(name, "nflow_set_config") == 0) {
    char body[1024];
    size_t blen = 0;
    bool ok = nflow_buf_append(body, sizeof(body), &blen, "{");
    size_t fields = 0;
    bool bval = false;
    int64_t ival = 0;
    double dval = 0.0;
    char sval[256] = {0}, esval[512];
    if (ok && nflow_json_get_bool(args, "enable_exact_cache", &bval)) {
      ok = nflow_buf_append(body, sizeof(body), &blen, "%s\"enable_exact_cache\":%s",
                            fields++ ? "," : "", bval ? "true" : "false");
    }
    if (ok && nflow_json_get_bool(args, "enable_semantic_cache", &bval)) {
      ok = nflow_buf_append(body, sizeof(body), &blen, "%s\"enable_semantic_cache\":%s",
                            fields++ ? "," : "", bval ? "true" : "false");
    }
    if (ok && nflow_json_get_double(args, "semantic_threshold", &dval)) {
      if (!isfinite(dval) || dval < 0.0 || dval > 1.0) {
        write_tool_result(id_raw, "semantic_threshold must be in [0, 1]", true);
        return;
      }
      ok = nflow_buf_append(body, sizeof(body), &blen, "%s\"semantic_threshold\":%.6g",
                            fields++ ? "," : "", dval);
    }
    if (ok && nflow_json_get_i64(args, "cache_ttl_sec", &ival)) {
      if (ival < 0 || ival > 86400LL * 365LL) {
        write_tool_result(id_raw, "cache_ttl_sec out of range", true);
        return;
      }
      ok = nflow_buf_append(body, sizeof(body), &blen, "%s\"cache_ttl_sec\":%lld",
                            fields++ ? "," : "", (long long)ival);
    }
    if (ok && nflow_json_get_i64(args, "rate_limit_rps", &ival)) {
      if (ival < 0 || ival > 1000000LL) {
        write_tool_result(id_raw, "rate_limit_rps must be in [0, 1000000]", true);
        return;
      }
      ok = nflow_buf_append(body, sizeof(body), &blen, "%s\"rate_limit_rps\":%lld",
                            fields++ ? "," : "", (long long)ival);
    }
    if (ok && nflow_json_get_i64(args, "upstream_timeout_ms", &ival)) {
      if (ival < 1 || ival > 3600000LL) {
        write_tool_result(id_raw, "upstream_timeout_ms must be in [1, 3600000]", true);
        return;
      }
      ok = nflow_buf_append(body, sizeof(body), &blen, "%s\"upstream_timeout_ms\":%lld",
                            fields++ ? "," : "", (long long)ival);
    }
    if (ok && nflow_json_get_double(args, "daily_budget_usd", &dval)) {
      if (!isfinite(dval) || dval < 0.0 || dval > 1e9) {
        write_tool_result(id_raw, "daily_budget_usd must be in [0, 1e9]", true);
        return;
      }
      ok = nflow_buf_append(body, sizeof(body), &blen, "%s\"daily_budget_usd\":%.6g",
                            fields++ ? "," : "", dval);
    }
    if (ok && nflow_json_get_string(args, "embed_model", sval, sizeof(sval))) {
      if (!nflow_json_escape_exact(sval, esval, sizeof(esval))) {
        write_tool_result(id_raw, "embed_model too large", true);
        return;
      }
      ok = nflow_buf_append(body, sizeof(body), &blen, "%s\"embed_model\":\"%s\"",
                            fields++ ? "," : "", esval);
    }
    if (!ok || fields == 0 || !nflow_buf_append(body, sizeof(body), &blen, "}")) {
      write_tool_result(id_raw, "Provide at least one valid config field", true);
      return;
    }
    call_http(id_raw, "POST", "/api/config", body);
  } else if (strcmp(name, "nflow_get_info") == 0) {
    call_http(id_raw, "GET", "/api/info", NULL);
  } else if (strcmp(name, "nflow_list_traces") == 0) {
    int64_t limit = 20;
    (void)nflow_json_get_i64(args, "limit", &limit);
    if (limit <= 0 || limit > 200) limit = 20;
    char path[96];
    snprintf(path, sizeof(path), "/api/traces?limit=%lld", (long long)limit);
    call_http(id_raw, "GET", path, NULL);
  } else if (strcmp(name, "nflow_export_traces") == 0) {
    call_http(id_raw, "GET", "/api/traces/export", NULL);
  } else if (strcmp(name, "nflow_check_update") == 0) {
    call_http(id_raw, "GET", "/api/admin/update", NULL);
  } else if (strcmp(name, "nflow_memory_recall") == 0) {
    char q[512] = {0}, eq[1024], body[1280];
    int64_t k = 5;
    (void)nflow_json_get_string(args, "query", q, sizeof(q));
    (void)nflow_json_get_i64(args, "k", &k);
    if (k <= 0 || k > 50) k = 5;
    int n = -1;
    bool ok = (q[0] != '\0' && nflow_json_escape_exact(q, eq, sizeof(eq)));
    if (ok) {
      n = snprintf(body, sizeof(body), "{\"query\":\"%s\",\"k\":%lld}", eq, (long long)k);
    }
    if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
      write_tool_result(id_raw, "Invalid or too-large recall query", true);
      return;
    }
    call_http(id_raw, "POST", "/api/memory/recall", body);
  } else {
    write_tool_result(id_raw, "Unknown tool", true);
  }
}

int main(int argc, char **argv) {
#ifdef _WIN32
  WSADATA wsa;
  (void)WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  const char *env_url = getenv("NFLOW_URL");
  if (env_url && env_url[0] != '\0') {
    if (!nflow_parse_http_url(env_url, g_host, sizeof(g_host), &g_port, NULL, 0)) {
      fprintf(stderr, "Invalid NFLOW_URL: %s\n", env_url);
      return 1;
    }
  }
  const char *env_key = getenv("NFLOW_API_KEY");
  if (env_key && env_key[0] != '\0') {
    snprintf(g_api_key, sizeof(g_api_key), "%s", env_key);
  }
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--url") == 0) {
      if (i + 1 >= argc || !nflow_parse_http_url(argv[i + 1], g_host, sizeof(g_host), &g_port, NULL, 0)) {
        fprintf(stderr, "Invalid --url: %s\n", (i + 1 < argc) ? argv[i + 1] : "");
        return 1;
      }
      i++;
    } else if (strcmp(argv[i], "--api-key") == 0) {
      if (i + 1 >= argc) {
        fprintf(stderr, "Missing value for --api-key\n");
        return 1;
      }
      snprintf(g_api_key, sizeof(g_api_key), "%s", argv[++i]);
    } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
      printf("nflow-mcp %s\n", NFLOW_VERSION_STR);
      return 0;
    } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
      fprintf(stderr, "nflow-mcp v%s — MCP stdio server for nflow AI Gateway\nUsage: %s [--url http://127.0.0.1:8787] [--api-key <key>]\n", NFLOW_VERSION_STR, argv[0]);
      return 0;
    }
  }

  char line[65536];
  while (fgets(line, sizeof(line), stdin) != NULL) {
    size_t llen = strlen(line);
    if (llen == sizeof(line) - 1 && line[llen - 1] != '\n') {
      int ch;
      while ((ch = fgetc(stdin)) != EOF && ch != '\n') {
      }
      fputs("{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32600,\"message\":\"Request too large\"}}\n", stdout);
      fflush(stdout);
      continue;
    }
    char method[128] = {0};
    if (!extract_top_level_string(line, "method", method, sizeof(method))) {
      continue;
    }
    char id_raw[64];
    bool has_id = extract_id_raw(line, id_raw, sizeof(id_raw));
    if (!has_id) {
      continue; /* Notification (e.g. notifications/initialized) */
    }
    if (strcmp(method, "initialize") == 0) {
      printf(
          "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"protocolVersion\":\"2024-11-05\","
          "\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"nflow-mcp\",\"version\":\"%s\"}}}\n",
          id_raw,
          NFLOW_VERSION_STR);
      fflush(stdout);
    } else if (strcmp(method, "ping") == 0) {
      printf("{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{}}\n", id_raw);
      fflush(stdout);
    } else if (strcmp(method, "tools/list") == 0) {
      handle_tools_list(id_raw);
    } else if (strcmp(method, "tools/call") == 0) {
      handle_tools_call(id_raw, line);
    } else {
      printf("{\"jsonrpc\":\"2.0\",\"id\":%s,\"error\":{\"code\":-32601,\"message\":\"Method not found\"}}\n", id_raw);
      fflush(stdout);
    }
  }
#ifdef _WIN32
  WSACleanup();
#endif
  return 0;
}
