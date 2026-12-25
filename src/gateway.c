#include "nflow.h"
#include "cache.h"
#include "eval.h"
#include "http.h"
#include "json.h"
#include "trace.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

struct nflow_gateway {
  nflow_config_t cfg;
  nflow_cache_t cache;
  nflow_tracer_t tracer;
  nflow_prompt_store_t prompts;
  atomic_bool running;
  int listen_fd;
};

static const char *DASHBOARD_HTML =
    "<!doctype html><html lang='en'><head><meta charset='utf-8'/>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'/>"
    "<title>nflow v2.0 — AI Gateway Control Plane</title>"
    "<style>"
    ":root{--bg:#0b1120;--card:#111827;--bd:#1e293b;--fg:#e2e8f0;--mut:#94a3b8;--acc:#2563eb;--ok:#10b981;--warn:#f59e0b}"
    "*{box-sizing:border-box}body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:var(--bg);color:var(--fg);padding:20px}"
    ".wrap{max-width:1100px;margin:0 auto}header{display:flex;justify-content:space-between;align-items:center;border-bottom:1px solid var(--bd);padding-bottom:14px;margin-bottom:20px}"
    "h1{margin:0;font-size:20px;display:flex;align-items:center;gap:10px}.badge{font-size:12px;padding:3px 8px;border-radius:99px;background:#064e3b;color:#6ee7b7}"
    ".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:12px;margin-bottom:18px}"
    ".card{background:var(--card);border:1px solid var(--bd);border-radius:10px;padding:14px}.lbl{font-size:12px;color:var(--mut);margin-bottom:6px}.val{font-size:22px;font-weight:700}"
    "h2{font-size:15px;margin:0 0 10px;color:#cbd5e1}table{width:100%;border-collapse:collapse;font-size:13px}"
    "th,td{padding:8px;border-bottom:1px solid var(--bd);text-align:left}th{color:var(--mut);font-weight:600}"
    ".tag{padding:2px 6px;border-radius:4px;font-size:11px;font-weight:600}.hit{background:#064e3b;color:#6ee7b7}.miss{background:#1e293b;color:#cbd5e1}"
    ".row{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-top:16px}@media(max-width:760px){.row{grid-template-columns:1fr}}"
    "input,textarea,button{background:#0f172a;color:var(--fg);border:1px solid var(--bd);border-radius:6px;padding:7px 9px;font:inherit;font-size:13px;width:100%;margin-bottom:8px}"
    "button{background:var(--acc);border:none;cursor:pointer;font-weight:600;width:auto;padding:7px 14px}"
    "</style></head><body><div class='wrap'>"
    "<header><h1>nflow <span style='color:#60a5fa'>v" NFLOW_VERSION_STR "</span> — C11 AI Gateway & Eval</h1>"
    "<div><span class='badge'>ONLINE</span> <button onclick='refresh()'>Refresh</button></div></header>"
    "<div class='grid' id='kpis'></div>"
    "<div class='card'><h2>Recent Gateway Traces</h2>"
    "<table><thead><tr><th>ID</th><th>Endpoint</th><th>Model</th><th>Provider</th><th>Cache</th><th>Status</th><th>Latency</th><th>Tokens</th></tr></thead>"
    "<tbody id='traces'></tbody></table></div>"
    "<div class='row'>"
    "<div class='card'><h2>Prompt Registry</h2>"
    "<input id='pn' placeholder='Prompt name (e.g. rag-qa)'/>"
    "<textarea id='ps' rows='2' placeholder='System prompt'></textarea>"
    "<button onclick='savePrompt()'>Save Version</button>"
    "<div id='prompts' style='font-size:12px;color:#94a3b8'></div></div>"
    "<div class='card'><h2>Quick Eval Runner</h2>"
    "<input id='em' placeholder='Model (default)'/>"
    "<input id='ei' placeholder='Test input message'/>"
    "<input id='ec' placeholder='Expected contains substring'/>"
    "<button onclick='runEval()'>Run Eval</button>"
    "<pre id='evalout' style='font-size:12px;color:#cbd5e1;white-space:pre-wrap;margin:8px 0 0'></pre></div>"
    "</div></div><script>"
    "async function refresh(){"
    "const st=await (await fetch('/api/stats')).json();"
    "const hr=st.total_requests?(((st.cache_hits_exact+st.cache_hits_semantic)/st.total_requests)*100).toFixed(1):'0.0';"
    "document.getElementById('kpis').innerHTML="
    "`<div class='card'><div class='lbl'>Total Requests</div><div class='val'>${st.total_requests}</div></div>`"
    "+`<div class='card'><div class='lbl'>Cache Hit Rate</div><div class='val'>${hr}%</div></div>`"
    "+`<div class='card'><div class='lbl'>Exact / Semantic</div><div class='val'>${st.cache_hits_exact} / ${st.cache_hits_semantic}</div></div>`"
    "+`<div class='card'><div class='lbl'>Avg / P95 Latency</div><div class='val'>${st.avg_latency_ms.toFixed(1)} / ${st.p95_latency_ms.toFixed(1)} ms</div></div>`"
    "+`<div class='card'><div class='lbl'>Est. Cost (USD)</div><div class='val'>$${st.total_cost_usd.toFixed(4)}</div></div>`;"
    "const tr=await (await fetch('/api/traces')).json();"
    "document.getElementById('traces').innerHTML=(tr.items||[]).map(x=>"
    "`<tr><td>#${x.id}</td><td>${x.endpoint}</td><td>${x.model}</td><td>${x.provider}</td>`"
    "+`<td><span class='tag ${x.cache.startsWith('HIT')?'hit':'miss'}'>${x.cache}</span></td>`"
    "+`<td>${x.status}</td><td>${x.latency_ms.toFixed(1)}ms</td><td>${x.prompt_tokens}+${x.completion_tokens}</td></tr>`).join('')||'<tr><td colspan=8>No traces yet.</td></tr>';"
    "const pr=await (await fetch('/api/prompts')).json();"
    "document.getElementById('prompts').innerHTML=(pr.items||[]).map(p=>`<div><b>${p.name}</b> v${p.version}</div>`).join('')||'No prompts yet.';"
    "}"
    "async function savePrompt(){await fetch('/api/prompts',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({name:pn.value,system:ps.value})});pn.value='';ps.value='';refresh();}"
    "async function runEval(){const r=await (await fetch('/api/evals/run',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({case_id:'quick',model:em.value||'default',input:ei.value,expected_contains:ec.value})})).json();evalout.textContent=JSON.stringify(r,null,2);refresh();}"
    "refresh();setInterval(refresh,5000);</script></body></html>";

nflow_status_t nflow_gateway_create(const nflow_config_t *cfg, nflow_gateway_t **out_gw) {
  if (!cfg || !out_gw) {
    return NFLOW_ERR_INVALID;
  }
  nflow_gateway_t *gw = (nflow_gateway_t *)calloc(1, sizeof(*gw));
  if (!gw) {
    return NFLOW_ERR_NOMEM;
  }
  gw->cfg = *cfg;
  nflow_cache_init(&gw->cache, cfg->cache_max_entries, cfg->cache_ttl_sec);
  nflow_tracer_init(&gw->tracer, cfg->trace_log_path);
  nflow_prompts_init(&gw->prompts);
  atomic_init(&gw->running, false);
  gw->listen_fd = -1;
  *out_gw = gw;
  return NFLOW_OK;
}

void nflow_gateway_destroy(nflow_gateway_t *gw) {
  if (!gw) {
    return;
  }
  nflow_gateway_stop(gw);
  nflow_cache_destroy(&gw->cache);
  nflow_tracer_destroy(&gw->tracer);
  nflow_prompts_destroy(&gw->prompts);
  free(gw);
}

void nflow_gateway_stop(nflow_gateway_t *gw) {
  if (!gw) {
    return;
  }
  atomic_store(&gw->running, false);
  if (gw->listen_fd >= 0) {
    shutdown(gw->listen_fd, SHUT_RDWR);
    close(gw->listen_fd);
    gw->listen_fd = -1;
  }
}

static bool build_upstream_path(const nflow_provider_t *p, const char *suffix, char *out, size_t cap) {
  size_t blen = strlen(p->base_path);
  while (blen > 0 && p->base_path[blen - 1] == '/') {
    blen--;
  }
  int n = snprintf(out, cap, "%.*s%s", (int)blen, p->base_path, suffix);
  return n > 0 && (size_t)n < cap;
}

static void record_usage(const char *resp_body, const nflow_provider_t *p, nflow_trace_t *tr) {
  int64_t pt = 0;
  int64_t ct = 0;
  if (resp_body) {
    (void)nflow_json_get_i64(resp_body, "prompt_tokens", &pt);
    (void)nflow_json_get_i64(resp_body, "completion_tokens", &ct);
  }
  tr->prompt_tokens = pt > 0 ? (uint32_t)pt : 0U;
  tr->completion_tokens = ct > 0 ? (uint32_t)ct : 0U;
  tr->est_cost_usd = ((double)tr->prompt_tokens / 1000.0) * p->cost_per_1k_prompt +
                     ((double)tr->completion_tokens / 1000.0) * p->cost_per_1k_completion;
}

static void handle_proxy_chat(
    nflow_gateway_t *gw,
    int client_fd,
    const char *endpoint,
    const char *body,
    size_t body_len,
    bool allow_cache) {
  int64_t t0 = nflow_now_ms();
  char model[96] = "default";
  (void)nflow_json_get_string(body, "model", model, sizeof(model));
  const nflow_provider_t *prov = nflow_config_match_provider(&gw->cfg, model);

  nflow_trace_t tr;
  memset(&tr, 0, sizeof(tr));
  tr.timestamp_ms = t0;
  snprintf(tr.endpoint, sizeof(tr.endpoint), "%s", endpoint);
  snprintf(tr.model, sizeof(tr.model), "%s", model);
  snprintf(tr.provider, sizeof(tr.provider), "%s", prov ? prov->name : "none");
  (void)nflow_json_extract_last_content(body, tr.prompt_preview, sizeof(tr.prompt_preview));

  if (!prov) {
    const char *err = "{\"error\":{\"message\":\"No upstream provider configured\"}}";
    tr.http_status = 502;
    tr.latency_ms = (double)(nflow_now_ms() - t0);
    nflow_tracer_record(&gw->tracer, &tr);
    nflow_http_send_response(client_fd, 502, "Bad Gateway", "application/json", NULL, err, strlen(err));
    return;
  }

  uint64_t key_hash = nflow_cache_hash_request(model, body, body_len);
  if (allow_cache && gw->cfg.enable_exact_cache) {
    char *cached = NULL;
    size_t clen = 0;
    if (nflow_cache_get_exact(&gw->cache, key_hash, model, t0, &cached, &clen)) {
      tr.cache_status = NFLOW_CACHE_HIT_EXACT;
      tr.http_status = 200;
      tr.latency_ms = (double)(nflow_now_ms() - t0);
      nflow_tracer_record(&gw->tracer, &tr);
      nflow_http_send_response(
          client_fd,
          200,
          "OK",
          "application/json",
          "X-NFlow-Cache: HIT-EXACT\r\n",
          cached,
          clen);
      free(cached);
      return;
    }
  }

  char up_path[192];
  const char *suffix = strcmp(endpoint, "/v1/embeddings") == 0 ? "/embeddings" : "/chat/completions";
  build_upstream_path(prov, suffix, up_path, sizeof(up_path));

  nflow_http_response_t res;
  nflow_status_t st = nflow_http_request(
      prov->host,
      prov->port,
      "POST",
      up_path,
      prov->api_key,
      NULL,
      "application/json",
      body,
      body_len,
      30000,
      &res);

  tr.cache_status = allow_cache ? NFLOW_CACHE_MISS : NFLOW_CACHE_BYPASS;
  tr.latency_ms = (double)(nflow_now_ms() - t0);

  if (st != NFLOW_OK) {
    const char *err = "{\"error\":{\"message\":\"Upstream provider unreachable\"}}";
    tr.http_status = 502;
    nflow_tracer_record(&gw->tracer, &tr);
    nflow_http_send_response(
        client_fd, 502, "Bad Gateway", "application/json", "X-NFlow-Cache: MISS\r\n", err, strlen(err));
    return;
  }

  tr.http_status = res.status_code;
  record_usage(res.body, prov, &tr);
  if (allow_cache && gw->cfg.enable_exact_cache && res.status_code == 200 && res.body && res.body_len > 0) {
    nflow_cache_put_exact(&gw->cache, key_hash, model, res.body, res.body_len, nflow_now_ms());
  }
  nflow_tracer_record(&gw->tracer, &tr);

  char extra[160];
  snprintf(
      extra,
      sizeof(extra),
      "X-NFlow-Cache: %s\r\nX-NFlow-Provider: %s\r\n",
      nflow_cache_status_str(tr.cache_status),
      prov->name);
  nflow_http_send_response(
      client_fd,
      res.status_code,
      res.status_code == 200 ? "OK" : "Upstream",
      "application/json",
      extra,
      res.body ? res.body : "",
      res.body_len);
  nflow_http_response_free(&res);
}

static void handle_stats(nflow_gateway_t *gw, int fd) {
  nflow_stats_t s;
  nflow_tracer_get_stats(&gw->tracer, nflow_cache_count(&gw->cache), &s);
  char buf[1024];
  int n = snprintf(
      buf,
      sizeof(buf),
      "{\"version\":\"%s\",\"total_requests\":%llu,\"cache_hits_exact\":%llu,"
      "\"cache_hits_semantic\":%llu,\"cache_misses\":%llu,\"upstream_errors\":%llu,"
      "\"total_prompt_tokens\":%llu,\"total_completion_tokens\":%llu,"
      "\"total_cost_usd\":%.6f,\"avg_latency_ms\":%.3f,\"p95_latency_ms\":%.3f,"
      "\"cache_entries\":%zu,\"trace_count\":%zu,\"semantic_cache_enabled\":%s}",
      NFLOW_VERSION_STR,
      (unsigned long long)s.total_requests,
      (unsigned long long)s.cache_hits_exact,
      (unsigned long long)s.cache_hits_semantic,
      (unsigned long long)s.cache_misses,
      (unsigned long long)s.upstream_errors,
      (unsigned long long)s.total_prompt_tokens,
      (unsigned long long)s.total_completion_tokens,
      s.total_cost_usd,
      s.avg_latency_ms,
      s.p95_latency_ms,
      s.cache_entries,
      s.trace_count,
      gw->cfg.enable_semantic_cache ? "true" : "false");
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, (size_t)n);
}

static void handle_traces(nflow_gateway_t *gw, int fd) {
  nflow_trace_t items[50];
  size_t n = nflow_tracer_recent(&gw->tracer, items, 50);
  size_t cap = 32768;
  char *buf = (char *)malloc(cap);
  if (!buf) {
    nflow_http_send_response(fd, 500, "ERR", "application/json", NULL, "{}", 2);
    return;
  }
  size_t off = 0;
  nflow_buf_append(buf, cap, &off, "{\"items\":[");
  for (size_t i = 0; i < n; i++) {
    char esc_prev[400];
    nflow_json_escape(items[i].prompt_preview, esc_prev, sizeof(esc_prev));
    nflow_buf_append(
        buf,
        cap,
        &off,
        "%s{\"id\":%llu,\"ts\":%lld,\"endpoint\":\"%s\",\"model\":\"%s\",\"provider\":\"%s\","
        "\"cache\":\"%s\",\"status\":%d,\"latency_ms\":%.3f,\"prompt_tokens\":%u,"
        "\"completion_tokens\":%u,\"cost_usd\":%.6f,\"preview\":\"%s\"}",
        i > 0 ? "," : "",
        (unsigned long long)items[i].id,
        (long long)items[i].timestamp_ms,
        items[i].endpoint,
        items[i].model,
        items[i].provider,
        nflow_cache_status_str(items[i].cache_status),
        items[i].http_status,
        items[i].latency_ms,
        items[i].prompt_tokens,
        items[i].completion_tokens,
        items[i].est_cost_usd,
        esc_prev);
  }
  nflow_buf_append(buf, cap, &off, "]}");
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, off);
  free(buf);
}

static void handle_prompts_get(nflow_gateway_t *gw, int fd) {
  nflow_prompt_t items[NFLOW_MAX_PROMPTS];
  size_t n = nflow_prompts_list(&gw->prompts, items, NFLOW_MAX_PROMPTS);
  size_t cap = 65536;
  char *buf = (char *)malloc(cap);
  if (!buf) {
    nflow_http_send_response(fd, 500, "ERR", "application/json", NULL, "{}", 2);
    return;
  }
  size_t off = 0;
  nflow_buf_append(buf, cap, &off, "{\"items\":[");
  for (size_t i = 0; i < n; i++) {
    char esys[2048];
    char eusr[2048];
    nflow_json_escape(items[i].system_prompt, esys, sizeof(esys));
    nflow_json_escape(items[i].user_template, eusr, sizeof(eusr));
    nflow_buf_append(
        buf,
        cap,
        &off,
        "%s{\"name\":\"%s\",\"version\":%u,\"system\":\"%s\",\"user_template\":\"%s\",\"created_at_ms\":%lld}",
        i > 0 ? "," : "",
        items[i].name,
        items[i].version,
        esys,
        eusr,
        (long long)items[i].created_at_ms);
  }
  nflow_buf_append(buf, cap, &off, "]}");
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, off);
  free(buf);
}

static void handle_prompts_post(nflow_gateway_t *gw, int fd, const char *body) {
  char name[64] = {0};
  char sys[1024] = {0};
  char usr[1024] = {0};
  (void)nflow_json_get_string(body, "name", name, sizeof(name));
  (void)nflow_json_get_string(body, "system", sys, sizeof(sys));
  (void)nflow_json_get_string(body, "user_template", usr, sizeof(usr));
  nflow_prompt_t out;
  nflow_status_t st = nflow_prompts_put(&gw->prompts, name, sys, usr, &out);
  if (st != NFLOW_OK) {
    const char *err = "{\"error\":\"invalid or full prompt store\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  char resp[256];
  int n = snprintf(resp, sizeof(resp), "{\"name\":\"%s\",\"version\":%u}", out.name, out.version);
  nflow_http_send_response(fd, 201, "Created", "application/json", NULL, resp, (size_t)n);
}

static void handle_eval_run(nflow_gateway_t *gw, int fd, const char *body) {
  nflow_eval_case_t tc;
  memset(&tc, 0, sizeof(tc));
  strncpy(tc.case_id, "eval-1", sizeof(tc.case_id) - 1);
  strncpy(tc.model, "default", sizeof(tc.model) - 1);
  (void)nflow_json_get_string(body, "case_id", tc.case_id, sizeof(tc.case_id));
  (void)nflow_json_get_string(body, "model", tc.model, sizeof(tc.model));
  (void)nflow_json_get_string(body, "input", tc.input, sizeof(tc.input));
  (void)nflow_json_get_string(body, "expected_contains", tc.expected_contains, sizeof(tc.expected_contains));
  (void)nflow_json_get_string(body, "expected_not_contains", tc.expected_not_contains, sizeof(tc.expected_not_contains));
  (void)nflow_json_get_string(body, "expected_exact", tc.expected_exact, sizeof(tc.expected_exact));
  (void)nflow_json_get_double(body, "max_latency_ms", &tc.max_latency_ms);

  const nflow_provider_t *prov = nflow_config_match_provider(&gw->cfg, tc.model);
  char esc_input[2048];
  nflow_json_escape(tc.input, esc_input, sizeof(esc_input));
  char req_body[3072];
  int rlen = snprintf(
      req_body,
      sizeof(req_body),
      "{\"model\":\"%s\",\"messages\":[{\"role\":\"user\",\"content\":\"%s\"}]}",
      tc.model,
      esc_input);

  int64_t t0 = nflow_now_ms();
  char up_path[192] = "/v1/chat/completions";
  if (prov) {
    build_upstream_path(prov, "/chat/completions", up_path, sizeof(up_path));
  }
  nflow_http_response_t up;
  memset(&up, 0, sizeof(up));
  nflow_status_t st = prov ? nflow_http_request(
                                 prov->host,
                                 prov->port,
                                 "POST",
                                 up_path,
                                 prov->api_key,
                                 NULL,
                                 "application/json",
                                 req_body,
                                 (size_t)rlen,
                                 30000,
                                 &up)
                           : NFLOW_ERR_UPSTREAM;
  double lat = (double)(nflow_now_ms() - t0);
  char content[2048] = {0};
  if (st == NFLOW_OK && up.body) {
    (void)nflow_json_extract_last_content(up.body, content, sizeof(content));
  }

  nflow_eval_result_t er;
  nflow_eval_grade(&tc, st == NFLOW_OK ? up.status_code : 502, lat, NFLOW_CACHE_BYPASS, content, &er);
  nflow_http_response_free(&up);

  char esc_reason[320];
  char esc_prev[512];
  nflow_json_escape(er.reason, esc_reason, sizeof(esc_reason));
  nflow_json_escape(er.response_preview, esc_prev, sizeof(esc_prev));
  char resp[1200];
  int n = snprintf(
      resp,
      sizeof(resp),
      "{\"case_id\":\"%s\",\"passed\":%s,\"http_status\":%d,\"latency_ms\":%.3f,"
      "\"reason\":\"%s\",\"response_preview\":\"%s\"}",
      er.case_id,
      er.passed ? "true" : "false",
      er.http_status,
      er.latency_ms,
      esc_reason,
      esc_prev);
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, resp, (size_t)n);
}

static void handle_client(nflow_gateway_t *gw, int fd) {
  char method[16];
  char path[512];
  char *body = NULL;
  size_t body_len = 0;

  if (!nflow_http_read_request(fd, method, sizeof(method), path, sizeof(path), &body, &body_len)) {
    close(fd);
    return;
  }

  if (strcmp(method, "OPTIONS") == 0) {
    nflow_http_send_response(fd, 204, "No Content", "text/plain", NULL, "", 0);
  } else if (strcmp(method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
    nflow_http_send_response(fd, 200, "OK", "text/html; charset=utf-8", NULL, DASHBOARD_HTML, strlen(DASHBOARD_HTML));
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/health") == 0) {
    const char *ok = "{\"status\":\"ok\",\"service\":\"nflow\",\"version\":\"" NFLOW_VERSION_STR "\"}";
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, ok, strlen(ok));
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/stats") == 0) {
    handle_stats(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/traces") == 0) {
    handle_traces(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/metrics") == 0) {
    char pbuf[2048];
    size_t pn = nflow_tracer_format_prometheus(&gw->tracer, nflow_cache_count(&gw->cache), pbuf, sizeof(pbuf));
    nflow_http_send_response(fd, 200, "OK", "text/plain; version=0.0.4", NULL, pbuf, pn);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/prompts") == 0) {
    handle_prompts_get(gw, fd);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/prompts") == 0) {
    handle_prompts_post(gw, fd, body ? body : "");
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/evals/run") == 0) {
    handle_eval_run(gw, fd, body ? body : "");
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/cache/clear") == 0) {
    nflow_cache_clear(&gw->cache);
    const char *ok = "{\"cleared\":true}";
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, ok, strlen(ok));
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/v1/chat/completions") == 0) {
    handle_proxy_chat(gw, fd, "/v1/chat/completions", body ? body : "", body_len, true);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/v1/embeddings") == 0) {
    handle_proxy_chat(gw, fd, "/v1/embeddings", body ? body : "", body_len, true);
  } else {
    const char *nf = "{\"error\":\"not found\"}";
    nflow_http_send_response(fd, 404, "Not Found", "application/json", NULL, nf, strlen(nf));
  }

  free(body);
  close(fd);
}

nflow_status_t nflow_gateway_serve(nflow_gateway_t *gw) {
  if (!gw) {
    return NFLOW_ERR_INVALID;
  }
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return NFLOW_ERR_IO;
  }
  int opt = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(gw->cfg.listen_port);
  if (inet_pton(AF_INET, gw->cfg.bind_host, &addr.sin_addr) <= 0) {
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  }

  if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
    close(fd);
    return NFLOW_ERR_IO;
  }
  if (listen(fd, 64) < 0) {
    close(fd);
    return NFLOW_ERR_IO;
  }

  gw->listen_fd = fd;
  atomic_store(&gw->running, true);
  while (atomic_load(&gw->running)) {
    struct sockaddr_in cli;
    socklen_t clen = sizeof(cli);
    int cfd = accept(fd, (struct sockaddr *)&cli, &clen);
    if (cfd < 0) {
      if (!atomic_load(&gw->running)) {
        break;
      }
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    handle_client(gw, cfd);
  }
  return NFLOW_OK;
}
