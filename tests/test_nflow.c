#include "nflow.h"
#include "cache.h"
#include "eval.h"
#include "http.h"
#include "json.h"
#include "nflow_updater.h"
#include "redact.h"
#include "storage.h"
#include "trace.h"

#include <arpa/inet.h>
#include <assert.h>
#include <math.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static int g_pass = 0;

#define CHECK(expr)                                                                                \
  do {                                                                                             \
    if (!(expr)) {                                                                                 \
      fprintf(stderr, "  [FAIL] %s:%d: %s\n", __FILE__, __LINE__, #expr);                          \
      exit(1);                                                                                     \
    }                                                                                              \
  } while (0)

#define RUN_TEST(fn)                                                                               \
  do {                                                                                             \
    printf("  [RUN] %s\n", #fn);                                                                   \
    fn();                                                                                          \
    g_pass++;                                                                                      \
    printf("  [PASS] %s\n", #fn);                                                                  \
  } while (0)

static void test_json_helpers(void) {
  const char *j =
      "{\"model\":\"qwen3:8b\",\"temperature\":0.25,\"stream\":false,"
      "\"messages\":[{\"role\":\"user\",\"content\":\"Hello \\\"world\\\"\\nline2\"}],"
      "\"usage\":{\"prompt_tokens\":12,\"completion_tokens\":34},"
      "\"embedding\":[0.1,-0.2,0.5]}";
  char s[128];
  CHECK(nflow_json_get_string(j, "model", s, sizeof(s)));
  CHECK(strcmp(s, "qwen3:8b") == 0);

  double d = 0.0;
  CHECK(nflow_json_get_double(j, "temperature", &d));
  CHECK(d > 0.24 && d < 0.26);

  bool b = true;
  CHECK(nflow_json_get_bool(j, "stream", &b));
  CHECK(b == false);

  int64_t pt = 0;
  CHECK(nflow_json_get_i64(j, "prompt_tokens", &pt));
  CHECK(pt == 12);

  char content[128];
  CHECK(nflow_json_extract_last_content(j, content, sizeof(content)));
  CHECK(strcmp(content, "Hello \"world\"\nline2") == 0);

  float emb[4] = {0};
  size_t ec = nflow_json_get_float_array(j, "embedding", emb, 4);
  CHECK(ec == 3);
  CHECK(emb[0] > 0.09f && emb[1] < -0.19f && emb[2] > 0.49f);
}

static void test_config_routing(void) {
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);

  nflow_provider_t g;
  memset(&g, 0, sizeof(g));
  strncpy(g.name, "gemini", sizeof(g.name) - 1);
  strncpy(g.model_prefix, "gemini-", sizeof(g.model_prefix) - 1);
  strncpy(g.host, "127.0.0.1", sizeof(g.host) - 1);
  g.port = 9999;
  strncpy(g.base_path, "/v1beta/openai", sizeof(g.base_path) - 1);
  CHECK(nflow_config_add_provider(&cfg, &g) == NFLOW_OK);

  const nflow_provider_t *m1 = nflow_config_match_provider(&cfg, "gemini-2.5-flash");
  CHECK(m1 && strcmp(m1->name, "gemini") == 0);

  const nflow_provider_t *m2 = nflow_config_match_provider(&cfg, "qwen3:8b");
  CHECK(m2 && strcmp(m2->name, "ollama") == 0);
}

static void test_exact_cache(void) {
  nflow_cache_t c;
  nflow_cache_init(&c, 4, 1);

  const char *req = "{\"model\":\"m1\",\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}]}";
  uint64_t h = nflow_cache_hash_request("m1", req, strlen(req));
  int64_t t0 = 10000;

  char *out = NULL;
  size_t olen = 0;
  CHECK(!nflow_cache_get_exact(&c, h, "m1", t0, &out, &olen));

  nflow_cache_put_exact(&c, h, "m1", "{\"ok\":true}", 11, t0);
  CHECK(nflow_cache_count(&c) == 1);
  CHECK(nflow_cache_get_exact(&c, h, "m1", t0 + 500, &out, &olen));
  CHECK(strcmp(out, "{\"ok\":true}") == 0);
  free(out);

  /* Expired after TTL (1s = 1000ms). */
  CHECK(!nflow_cache_get_exact(&c, h, "m1", t0 + 1500, &out, &olen));
  CHECK(nflow_cache_count(&c) == 0);

  /* Overwrite must update existing key in place even when earlier slots are free (no duplicates). */
  nflow_cache_put_exact(&c, h, "m1", "{\"v\":1}", 7, t0 + 2000);
  uint64_t h2 = nflow_cache_hash_request("m1", "{\"msg\":2}", 9);
  nflow_cache_put_exact(&c, h2, "m1", "{\"v\":2}", 7, t0 + 2001);
  CHECK(nflow_cache_count(&c) == 2);
  /* Clear slot 0 by replacing cache scenario: put h2 first, then overwrite h2 after free slot exists at 0. */
  nflow_cache_clear(&c);
  nflow_cache_put_exact(&c, h, "m1", "{\"slot\":0}", 10, t0 + 3000);
  nflow_cache_put_exact(&c, h2, "m1", "{\"slot\":1}", 10, t0 + 3001);
  /* Force slot 0 to expire (t0 + 4050) while h2 at slot 1 stays alive with longer insert time? Make slot 0 old: */
  nflow_cache_clear(&c);
  nflow_cache_put_exact(&c, h, "m1", "{\"exp\":0}", 9, t0 + 4000);
  nflow_cache_put_exact(&c, h2, "m1", "{\"old\":1}", 9, t0 + 4500);
  /* At t0 + 5100, slot 0 expired (4000+1000=5000 < 5100), slot 1 still live (4500+1000=5500); updating h2 reuses slot 1 with count==1! */
  nflow_cache_put_exact(&c, h2, "m1", "{\"new\":1}", 9, t0 + 5100);
  CHECK(nflow_cache_count(&c) == 1);
  CHECK(nflow_cache_get_exact(&c, h2, "m1", t0 + 5200, &out, &olen));
  CHECK(strcmp(out, "{\"new\":1}") == 0);
  free(out);

  nflow_cache_destroy(&c);
}

static void test_trace_and_prometheus(void) {
  nflow_tracer_t t;
  const char *log_path = "/tmp/nflow_trace_escape_test.jsonl";
  remove(log_path);
  nflow_tracer_init(&t, log_path);

  nflow_trace_t tr;
  memset(&tr, 0, sizeof(tr));
  snprintf(tr.endpoint, sizeof(tr.endpoint), "/v1/chat?q=\"x\"");
  snprintf(tr.model, sizeof(tr.model), "m\\\"quoted\\nmodel");
  snprintf(tr.provider, sizeof(tr.provider), "prov\"1");
  snprintf(tr.prompt_preview, sizeof(tr.prompt_preview), "line1\n\"line2\"");
  tr.http_status = 200;
  tr.cache_status = NFLOW_CACHE_HIT_EXACT;
  tr.latency_ms = 2.5;
  tr.prompt_tokens = 10;
  tr.completion_tokens = 20;
  tr.est_cost_usd = 0.001;
  nflow_tracer_record(&t, &tr);

  memset(&tr, 0, sizeof(tr));
  snprintf(tr.endpoint, sizeof(tr.endpoint), "/v1/chat");
  snprintf(tr.model, sizeof(tr.model), "m2");
  snprintf(tr.provider, sizeof(tr.provider), "prov2");
  tr.http_status = 200;
  tr.cache_status = NFLOW_CACHE_MISS;
  tr.latency_ms = 40.0;
  nflow_tracer_record(&t, &tr);

  /* JSONL trace log must escape endpoint, model, provider onto a single valid line per entry. */
  FILE *lfp = fopen(log_path, "rb");
  CHECK(lfp != NULL);
  char lbuf[1024] = {0};
  size_t lr = fread(lbuf, 1U, sizeof(lbuf) - 1U, lfp);
  fclose(lfp);
  remove(log_path);
  CHECK(lr > 0U);
  CHECK(strstr(lbuf, "\"endpoint\":\"/v1/chat?q=\\\"x\\\"\"") != NULL);
  CHECK(strstr(lbuf, "\"provider\":\"prov\\\"1\"") != NULL);

  nflow_stats_t s;
  nflow_tracer_get_stats(&t, 3, &s);
  CHECK(s.total_requests == 2);
  CHECK(s.cache_hits_exact == 1);
  CHECK(s.cache_misses == 1);
  CHECK(s.cache_entries == 3);
  CHECK(s.p95_latency_ms >= 2.5);

  char prom[2048];
  size_t pn = nflow_tracer_format_prometheus(&t, 3, prom, sizeof(prom));
  CHECK(pn > 0 && pn < sizeof(prom));
  CHECK(strstr(prom, "nflow_requests_total 2") != NULL);
  CHECK(strstr(prom, "nflow_cache_hits_total{tier=\"exact\"} 1") != NULL);

  /* Truncated Prometheus buffer must clamp return value strictly below cap. */
  char tiny_prom[32];
  size_t tp = nflow_tracer_format_prometheus(&t, 3, tiny_prom, sizeof(tiny_prom));
  CHECK(tp == sizeof(tiny_prom) - 1U);
  CHECK(tiny_prom[tp] == '\0');
  /* Non-finite or negative latency/cost must be sanitized before stats, totals, and JSONL logging. */
  nflow_tracer_t tn;
  const char *nan_log = "/tmp/nflow_trace_nonfinite_test.jsonl";
  remove(nan_log);
  nflow_tracer_init(&tn, nan_log);
  memset(&tr, 0, sizeof(tr));
  snprintf(tr.endpoint, sizeof(tr.endpoint), "/v1/chat");
  snprintf(tr.model, sizeof(tr.model), "m-bad");
  snprintf(tr.provider, sizeof(tr.provider), "prov-bad");
  tr.http_status = 200;
  tr.cache_status = NFLOW_CACHE_MISS;
  tr.latency_ms = NAN;
  tr.est_cost_usd = INFINITY;
  nflow_tracer_record(&tn, &tr);
  tr.latency_ms = -5.0;
  tr.est_cost_usd = -1.25;
  nflow_tracer_record(&tn, &tr);
  tr.latency_ms = 12.0;
  tr.est_cost_usd = 0.5;
  nflow_tracer_record(&tn, &tr);
  nflow_stats_t sn;
  nflow_tracer_get_stats(&tn, 0, &sn);
  CHECK(sn.total_requests == 3);
  CHECK(isfinite(sn.total_cost_usd) && sn.total_cost_usd >= 0.499 && sn.total_cost_usd <= 0.501);
  CHECK(isfinite(sn.avg_latency_ms) && sn.avg_latency_ms >= 3.99 && sn.avg_latency_ms <= 4.01);
  CHECK(isfinite(sn.min_latency_ms) && sn.min_latency_ms == 0.0);
  CHECK(isfinite(sn.max_latency_ms) && sn.max_latency_ms == 12.0);
  CHECK(isfinite(sn.p95_latency_ms) && sn.p95_latency_ms >= 0.0);
  FILE *nfp = fopen(nan_log, "rb");
  CHECK(nfp != NULL);
  char nbuf[1024] = {0};
  size_t nr = fread(nbuf, 1U, sizeof(nbuf) - 1U, nfp);
  fclose(nfp);
  remove(nan_log);
  CHECK(nr > 0U);
  CHECK(strstr(nbuf, "nan") == NULL && strstr(nbuf, "inf") == NULL);
  nflow_tracer_destroy(&tn);

  nflow_tracer_destroy(&t);
}

static void test_prompts_and_eval_grade(void) {
  nflow_prompt_store_t ps;
  nflow_prompts_init(&ps);
  nflow_prompt_t p1, p2;
  CHECK(nflow_prompts_put(&ps, "rag-qa", "sys v1", "q1", &p1) == NFLOW_OK);
  CHECK(nflow_prompts_put(&ps, "rag-qa", "sys v2", "q2", &p2) == NFLOW_OK);
  CHECK(p1.version == 1 && p2.version == 2);
  nflow_prompts_destroy(&ps);

  nflow_eval_case_t tc;
  memset(&tc, 0, sizeof(tc));
  strncpy(tc.case_id, "c1", sizeof(tc.case_id) - 1);
  strncpy(tc.expected_contains, "Hanoi", sizeof(tc.expected_contains) - 1);
  strncpy(tc.expected_not_contains, "ERROR", sizeof(tc.expected_not_contains) - 1);
  tc.max_latency_ms = 100.0;

  nflow_eval_result_t r;
  nflow_eval_grade(&tc, 200, 12.0, NFLOW_CACHE_MISS, "Capital is Hanoi.", &r);
  CHECK(r.passed);
  nflow_eval_grade(&tc, 200, 12.0, NFLOW_CACHE_MISS, "Capital is Hue.", &r);
  CHECK(!r.passed);
  nflow_eval_grade(&tc, 200, 150.0, NFLOW_CACHE_MISS, "Hanoi", &r);
  CHECK(!r.passed);
}

typedef struct {
  int fd;
  uint16_t port;
  int hits;
} mock_upstream_t;

static void *mock_upstream_thread(void *raw) {
  mock_upstream_t *m = (mock_upstream_t *)raw;
  int cfd = accept(m->fd, NULL, NULL);
  if (cfd >= 0) {
    char method[16], path[128], *body = NULL;
    size_t blen = 0;
    if (nflow_http_read_request(cfd, method, sizeof(method), path, sizeof(path), &body, &blen)) {
      m->hits++;
      const char *resp =
          "{\"id\":\"cmpl-1\",\"choices\":[{\"message\":{\"role\":\"assistant\","
          "\"content\":\"Hanoi is the capital of Vietnam.\"}}],"
          "\"usage\":{\"prompt_tokens\":8,\"completion_tokens\":9}}";
      nflow_http_send_response(cfd, 200, "OK", "application/json", NULL, resp, strlen(resp));
    }
    free(body);
    close(cfd);
  }
  return NULL;
}

typedef struct {
  nflow_gateway_t *gw;
} gw_thread_ctx_t;

static void *gw_thread(void *raw) {
  gw_thread_ctx_t *ctx = (gw_thread_ctx_t *)raw;
  (void)nflow_gateway_serve(ctx->gw);
  return NULL;
}

static int bind_ephemeral(uint16_t *out_port) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  CHECK(fd >= 0);
  int opt = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
  struct sockaddr_in a;
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  a.sin_port = 0;
  CHECK(bind(fd, (struct sockaddr *)&a, sizeof(a)) == 0);
  socklen_t al = sizeof(a);
  CHECK(getsockname(fd, (struct sockaddr *)&a, &al) == 0);
  *out_port = ntohs(a.sin_port);
  CHECK(listen(fd, 8) == 0);
  return fd;
}

static void test_gateway_proxy_and_cache_hit(void) {
  uint16_t up_port = 0;
  mock_upstream_t mock;
  memset(&mock, 0, sizeof(mock));
  mock.fd = bind_ephemeral(&up_port);
  mock.port = up_port;

  pthread_t ut;
  CHECK(pthread_create(&ut, NULL, mock_upstream_thread, &mock) == 0);

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18799;
  cfg.providers[0].port = up_port;

  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  pthread_t gt;
  CHECK(pthread_create(&gt, NULL, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  const char *req =
      "{\"model\":\"qwen3:8b\",\"messages\":[{\"role\":\"user\",\"content\":\"Capital?\"}]}";

  /* 1st request: MISS -> hits mock upstream */
  nflow_http_response_t r1;
  CHECK(nflow_http_request(
             "127.0.0.1", 18799, "POST", "/v1/chat/completions", NULL, NULL, "application/json", req, strlen(req), 2000, &r1) == NFLOW_OK);
  CHECK(r1.status_code == 200);
  CHECK(strstr(r1.body, "Hanoi") != NULL);
  nflow_http_response_free(&r1);

  /* 2nd identical request: HIT-EXACT -> served from cache without hitting upstream again */
  nflow_http_response_t r2;
  CHECK(nflow_http_request(
             "127.0.0.1", 18799, "POST", "/v1/chat/completions", NULL, NULL, "application/json", req, strlen(req), 2000, &r2) == NFLOW_OK);
  CHECK(r2.status_code == 200);
  CHECK(strstr(r2.body, "Hanoi") != NULL);
  nflow_http_response_free(&r2);

  /* Check /api/stats reports 1 miss and 1 exact hit */
  nflow_http_response_t rs;
  CHECK(nflow_http_request("127.0.0.1", 18799, "GET", "/api/stats", NULL, NULL, "application/json", NULL, 0, 2000, &rs) == NFLOW_OK);
  CHECK(rs.status_code == 200);
  CHECK(strstr(rs.body, "\"cache_hits_exact\":1") != NULL);
  CHECK(strstr(rs.body, "\"cache_misses\":1") != NULL);
  nflow_http_response_free(&rs);

  /* Check /metrics Prometheus output */
  nflow_http_response_t rm;
  CHECK(nflow_http_request("127.0.0.1", 18799, "GET", "/metrics", NULL, NULL, "text/plain", NULL, 0, 2000, &rm) == NFLOW_OK);
  CHECK(rm.status_code == 200);
  CHECK(strstr(rm.body, "nflow_requests_total 2") != NULL);
  nflow_http_response_free(&rm);

  nflow_gateway_stop(gw);
  pthread_join(gt, NULL);
  nflow_gateway_destroy(gw);

  pthread_join(ut, NULL);
  close(mock.fd);
  CHECK(mock.hits == 1);
}

static void test_config_load_file(void);
static void test_control_plane_and_fallback(void);
static void test_auth_and_provider_delete(void);
static void test_rate_limit_prompts_and_export(void);
static void test_sse_streaming_proxy(void);
static void test_m3_redact_storage_and_compare(void);
static void test_nbase_trace_search(void);
static void test_health_full_and_reset_circuit(void);
static void test_config_save_load_https(void);
static void test_redact_metrics_and_budget_guardrail(void);
static void test_eval_batch_and_compare_json(void);
static void test_gateway_bind_host_ipv6_and_invalid(void);
static void test_parse_http_url_ipv6(void);
static void test_config_ipv6_save_load_and_env_bounds(void);
static void test_updater_validators(void);
static void test_config_file_and_json_number_guards(void);
static void test_cache_hardening(void);
static void test_sse_stream_failover_and_circuit_breaker(void);
static void test_http_request_and_json_float_hardening(void);

int main(void) {
  printf("nflow v%s C11 test suite\n", NFLOW_VERSION_STR);
  RUN_TEST(test_json_helpers);
  RUN_TEST(test_config_routing);
  RUN_TEST(test_exact_cache);
  RUN_TEST(test_trace_and_prometheus);
  RUN_TEST(test_prompts_and_eval_grade);
  RUN_TEST(test_gateway_proxy_and_cache_hit);
  RUN_TEST(test_config_load_file);
  RUN_TEST(test_control_plane_and_fallback);
  RUN_TEST(test_auth_and_provider_delete);
  RUN_TEST(test_rate_limit_prompts_and_export);
  RUN_TEST(test_sse_streaming_proxy);
  RUN_TEST(test_m3_redact_storage_and_compare);
  RUN_TEST(test_nbase_trace_search);
  RUN_TEST(test_health_full_and_reset_circuit);
  RUN_TEST(test_config_save_load_https);
  RUN_TEST(test_redact_metrics_and_budget_guardrail);
  RUN_TEST(test_eval_batch_and_compare_json);
  RUN_TEST(test_gateway_bind_host_ipv6_and_invalid);
  RUN_TEST(test_parse_http_url_ipv6);
  RUN_TEST(test_config_ipv6_save_load_and_env_bounds);
  RUN_TEST(test_updater_validators);
  RUN_TEST(test_config_file_and_json_number_guards);
  RUN_TEST(test_cache_hardening);
  RUN_TEST(test_sse_stream_failover_and_circuit_breaker);
  RUN_TEST(test_http_request_and_json_float_hardening);
  printf("Summary: %d passed, 0 failed\n", g_pass);
  return 0;
}

static void test_config_load_file(void) {
  const char *path = "/tmp/test_nflow_providers.conf";
  FILE *fp = fopen(path, "w");
  CHECK(fp != NULL);
  fprintf(
      fp,
      "# comment\n"
      "ollama||http://127.0.0.1:11434/v1||0.0|0.0|1\n"
      "gemini|gemini-|http://127.0.0.1:9090/v1beta/openai|sk-secret123456|0.0001|0.0004|0\n");
  fclose(fp);

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  CHECK(nflow_config_load_file(&cfg, path) == NFLOW_OK);
  CHECK(cfg.provider_count == 2);
  const nflow_provider_t *p = nflow_config_match_provider(&cfg, "gemini-2.5-flash");
  CHECK(p != NULL && strcmp(p->name, "gemini") == 0 && p->port == 9090);
  CHECK(strcmp(p->api_key, "sk-secret123456") == 0);
  remove(path);
}

static void *mock_500_then_ok_thread(void *raw) {
  mock_upstream_t *m = (mock_upstream_t *)raw;
  int cfd = accept(m->fd, NULL, NULL);
  if (cfd >= 0) {
    char method[16], path[128], *body = NULL;
    size_t blen = 0;
    if (nflow_http_read_request(cfd, method, sizeof(method), path, sizeof(path), &body, &blen)) {
      m->hits++;
      const char *err = "{\"error\":\"temp fail\"}";
      nflow_http_send_response(cfd, 500, "ERR", "application/json", NULL, err, strlen(err));
    }
    free(body);
    close(cfd);
  }
  return NULL;
}

static void test_control_plane_and_fallback(void) {
  uint16_t bad_port = 0, good_port = 0;
  mock_upstream_t bad_m = {bind_ephemeral(&bad_port), bad_port, 0};
  mock_upstream_t good_m = {bind_ephemeral(&good_port), good_port, 0};

  pthread_t bt, gt_up;
  CHECK(pthread_create(&bt, NULL, mock_500_then_ok_thread, &bad_m) == 0);
  CHECK(pthread_create(&gt_up, NULL, mock_upstream_thread, &good_m) == 0);

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18801;
  cfg.nbase_port = 18899; /* guaranteed offline port even if local nbased runs on 1307 */
  snprintf(cfg.providers[0].name, sizeof(cfg.providers[0].name), "primary-bad");
  cfg.providers[0].port = bad_port;
  snprintf(cfg.providers[0].api_key, sizeof(cfg.providers[0].api_key), "sk-verysecret999");

  nflow_provider_t sec;
  memset(&sec, 0, sizeof(sec));
  snprintf(sec.name, sizeof(sec.name), "backup-ok");
  snprintf(sec.host, sizeof(sec.host), "127.0.0.1");
  sec.port = good_port;
  snprintf(sec.base_path, sizeof(sec.base_path), "/v1");
  CHECK(nflow_config_add_provider(&cfg, &sec) == NFLOW_OK);

  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  pthread_t gt;
  CHECK(pthread_create(&gt, NULL, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  /* Fallback: primary returns 500 -> gateway transparently falls back to backup-ok (200). */
  const char *req = "{\"model\":\"m-fb\",\"cache\":false,\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}]}";
  nflow_http_response_t rf;
  CHECK(nflow_http_request(
            "127.0.0.1", 18801, "POST", "/v1/chat/completions", NULL, NULL, "application/json", req, strlen(req), 2000, &rf) == NFLOW_OK);
  CHECK(rf.status_code == 200 && strstr(rf.body, "Hanoi") != NULL);
  nflow_http_response_free(&rf);

  /* /api/providers must mask raw API key. */
  nflow_http_response_t rp;
  CHECK(nflow_http_request("127.0.0.1", 18801, "GET", "/api/providers", NULL, NULL, "application/json", NULL, 0, 2000, &rp) == NFLOW_OK);
  CHECK(rp.status_code == 200);
  CHECK(strstr(rp.body, "sk-verysecret999") == NULL);
  CHECK(strstr(rp.body, "sk-***999") != NULL);
  nflow_http_response_free(&rp);

  /* /api/config live toggle */
  const char *cpost =
      "{\"enable_exact_cache\":false,\"semantic_threshold\":0.85,\"cache_ttl_sec\":120,"
      "\"rate_limit_rps\":25,\"upstream_timeout_ms\":15000,\"daily_budget_usd\":3.25,"
      "\"embed_model\":\"emb\\\"1\\\\x\"}";
  nflow_http_response_t rc;
  CHECK(nflow_http_request("127.0.0.1", 18801, "POST", "/api/config", NULL, NULL, "application/json", cpost, strlen(cpost), 2000, &rc) == NFLOW_OK);
  CHECK(rc.status_code == 200 &&
        strstr(rc.body, "\"enable_exact_cache\":false") != NULL &&
        strstr(rc.body, "\"cache_ttl_sec\":120") != NULL &&
        strstr(rc.body, "\"rate_limit_rps\":25") != NULL &&
        strstr(rc.body, "\"upstream_timeout_ms\":15000") != NULL &&
        strstr(rc.body, "\"daily_budget_usd\":3.2500") != NULL &&
        strstr(rc.body, "\"embed_model\":\"emb\\\"1\\\\x\"") != NULL);
  nflow_http_response_free(&rc);

  /* Out-of-range values & empty embed_model on /api/config must not overwrite valid settings */
  const char *cbad =
      "{\"rate_limit_rps\":-5,\"upstream_timeout_ms\":0,\"daily_budget_usd\":-1.0,\"embed_model\":\"\"}";
  CHECK(nflow_http_request("127.0.0.1", 18801, "POST", "/api/config", NULL, NULL, "application/json", cbad, strlen(cbad), 2000, &rc) == NFLOW_OK);
  CHECK(rc.status_code == 200 &&
        strstr(rc.body, "\"rate_limit_rps\":25") != NULL &&
        strstr(rc.body, "\"upstream_timeout_ms\":15000") != NULL &&
        strstr(rc.body, "\"daily_budget_usd\":3.2500") != NULL &&
        strstr(rc.body, "\"embed_model\":\"emb\\\"1\\\\x\"") != NULL);
  nflow_http_response_free(&rc);

  /* / (Web Dashboard HTML) */
  nflow_http_response_t rdash;
  CHECK(nflow_http_request("127.0.0.1", 18801, "GET", "/", NULL, NULL, "text/html", NULL, 0, 2000, &rdash) == NFLOW_OK);
  CHECK(rdash.status_code == 200 &&
        strstr(rdash.body, "id='rlIn'") != NULL &&
        strstr(rdash.body, "id='tmIn'") != NULL &&
        strstr(rdash.body, "id='bdIn'") != NULL &&
        strstr(rdash.body, "id='cfgMsg'") != NULL &&
        strstr(rdash.body, "rate_limit_rps") != NULL &&
        strstr(rdash.body, "upstream_timeout_ms") != NULL &&
        strstr(rdash.body, "daily_budget_usd") != NULL);
  nflow_http_response_free(&rdash);

  /* /v1/models */
  nflow_http_response_t rm;
  CHECK(nflow_http_request("127.0.0.1", 18801, "GET", "/v1/models", NULL, NULL, "application/json", NULL, 0, 2000, &rm) == NFLOW_OK);
  CHECK(rm.status_code == 200 && strstr(rm.body, "\"object\":\"list\"") != NULL);
  nflow_http_response_free(&rm);

  /* /api/prompts POST + GET latest */
  const char *ppost = "{\"name\":\"qa\",\"system\":\"v1 sys\"}";
  nflow_http_response_t rpr;
  CHECK(nflow_http_request("127.0.0.1", 18801, "POST", "/api/prompts", NULL, NULL, "application/json", ppost, strlen(ppost), 2000, &rpr) == NFLOW_OK);
  CHECK(rpr.status_code == 201);
  nflow_http_response_free(&rpr);
  CHECK(nflow_http_request("127.0.0.1", 18801, "GET", "/api/prompts/qa", NULL, NULL, "application/json", NULL, 0, 2000, &rpr) == NFLOW_OK);
  CHECK(rpr.status_code == 200 && strstr(rpr.body, "\"v1 sys\"") != NULL);
  nflow_http_response_free(&rpr);

  /* /api/traces filter + clear */
  nflow_http_response_t rt;
  CHECK(nflow_http_request("127.0.0.1", 18801, "GET", "/api/traces?cache=BYPASS&model=m-fb", NULL, NULL, "application/json", NULL, 0, 2000, &rt) == NFLOW_OK);
  CHECK(rt.status_code == 200 && strstr(rt.body, "backup-ok") != NULL);
  nflow_http_response_free(&rt);
  CHECK(nflow_http_request("127.0.0.1", 18801, "POST", "/api/traces/clear", NULL, NULL, "application/json", "{}", 2, 2000, &rt) == NFLOW_OK);
  CHECK(rt.status_code == 200);
  nflow_http_response_free(&rt);

  /* / (dashboard HTML) */
  nflow_http_response_t rd;
  CHECK(nflow_http_request("127.0.0.1", 18801, "GET", "/", NULL, NULL, "text/html", NULL, 0, 2000, &rd) == NFLOW_OK);
  CHECK(rd.status_code == 200 && (strstr(rd.body, "nflow Studio") != NULL || strstr(rd.body, "C11 AI Gateway") != NULL));
  nflow_http_response_free(&rd);

  /* POST /api/memory/recall (400 on missing/empty query, graceful 502 JSON when nbase is offline) */
  nflow_http_response_t rmem;
  const char *mr_empty = "{\"query\":\"\"}";
  CHECK(nflow_http_request("127.0.0.1", 18801, "POST", "/api/memory/recall", NULL, NULL,
                           "application/json", mr_empty, strlen(mr_empty), 2000, &rmem) == NFLOW_OK);
  CHECK(rmem.status_code == 400 && rmem.body && strstr(rmem.body, "missing query") != NULL);
  nflow_http_response_free(&rmem);

  const char *mr_body = "{\"query\":\"pure C11\",\"k\":3}";
  CHECK(nflow_http_request("127.0.0.1", 18801, "POST", "/api/memory/recall", NULL, NULL,
                           "application/json", mr_body, strlen(mr_body), 2000, &rmem) == NFLOW_OK);
  CHECK(rmem.status_code == 502 && rmem.body && strstr(rmem.body, "nbase unreachable") != NULL);
  nflow_http_response_free(&rmem);

  nflow_gateway_stop(gw);
  pthread_join(gt, NULL);
  nflow_gateway_destroy(gw);
  pthread_join(bt, NULL);
  pthread_join(gt_up, NULL);
  close(bad_m.fd);
  close(good_m.fd);
  CHECK(bad_m.hits == 1 && good_m.hits == 1);
}

static void test_auth_and_provider_delete(void) {
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18802;
  snprintf(cfg.api_key, sizeof(cfg.api_key), "nflow-secret-token");

  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  pthread_t gt;
  CHECK(pthread_create(&gt, NULL, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  /* /health is public */
  nflow_http_response_t r;
  CHECK(nflow_http_request("127.0.0.1", 18802, "GET", "/health", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);

  /* /v1/models requires API key -> 401 without, 200 with Bearer */
  CHECK(nflow_http_request("127.0.0.1", 18802, "GET", "/v1/models", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 401);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18802, "GET", "/v1/models", "nflow-secret-token", NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);

  /* POST + DELETE provider with auth */
  const char *pbody = "{\"name\":\"temp\",\"model_prefix\":\"tmp-\",\"url\":\"http://127.0.0.1:9999/v1\"}";
  CHECK(nflow_http_request("127.0.0.1", 18802, "POST", "/api/providers", "nflow-secret-token", NULL, "application/json", pbody, strlen(pbody), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 201);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18802, "DELETE", "/api/providers/temp", "nflow-secret-token", NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);

  /* JSON-escaped provider name & prefix across /api/providers, /v1/models, /api/providers/health */
  const char *pbody_esc = "{\"name\":\"t\\\"1\\\\x\",\"model_prefix\":\"p\\\"-\",\"url\":\"http://127.0.0.1:9999/v1\"}";
  CHECK(nflow_http_request("127.0.0.1", 18802, "POST", "/api/providers", "nflow-secret-token", NULL, "application/json", pbody_esc, strlen(pbody_esc), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 201 && r.body && strstr(r.body, "\"name\":\"t\\\"1\\\\x\"") != NULL);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18802, "GET", "/api/providers", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && r.body && strstr(r.body, "\"name\":\"t\\\"1\\\\x\"") != NULL && strstr(r.body, "\"model_prefix\":\"p\\\"-\"") != NULL);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18802, "GET", "/v1/models", "nflow-secret-token", NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && r.body && strstr(r.body, "\"owned_by\":\"t\\\"1\\\\x\"") != NULL);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18802, "GET", "/api/providers/health", NULL, NULL, "application/json", NULL, 0, 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && r.body && strstr(r.body, "\"name\":\"t\\\"1\\\\x\"") != NULL);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18802, "DELETE", "/api/providers/t%221%5Cx", "nflow-secret-token", NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);

  /* POST /api/providers validation guards: costs, delimiters, blank name, bool type, duplicate name */
  const char *bad_prov_bodies[] = {
      "{\"name\":\"   \",\"url\":\"http://127.0.0.1:9999/v1\"}",
      "{\"name\":\"bad|pipe\",\"url\":\"http://127.0.0.1:9999/v1\"}",
      "{\"name\":\"bad_key\",\"url\":\"http://127.0.0.1:9999/v1\",\"api_key\":\"k\\n1\"}",
      "{\"name\":\"bad_neg\",\"url\":\"http://127.0.0.1:9999/v1\",\"cost_per_1k_prompt\":-0.1}",
      "{\"name\":\"bad_big\",\"url\":\"http://127.0.0.1:9999/v1\",\"cost_per_1k_completion\":2000000}",
      "{\"name\":\"bad_str\",\"url\":\"http://127.0.0.1:9999/v1\",\"cost_per_1k_prompt\":\"free\"}",
      "{\"name\":\"bad_bool\",\"url\":\"http://127.0.0.1:9999/v1\",\"is_default\":\"yes\"}",
  };
  for (size_t i = 0; i < sizeof(bad_prov_bodies) / sizeof(bad_prov_bodies[0]); i++) {
    CHECK(nflow_http_request("127.0.0.1", 18802, "POST", "/api/providers", "nflow-secret-token", NULL, "application/json", bad_prov_bodies[i], strlen(bad_prov_bodies[i]), 2000, &r) == NFLOW_OK);
    CHECK(r.status_code == 400);
    nflow_http_response_free(&r);
  }
  const char *dup_prov = "{\"name\":\"ollama\",\"url\":\"http://127.0.0.1:9999/v1\"}";
  CHECK(nflow_http_request("127.0.0.1", 18802, "POST", "/api/providers", "nflow-secret-token", NULL, "application/json", dup_prov, strlen(dup_prov), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 409);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18802, "GET", "/api/providers", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && r.body && strstr(r.body, "bad_neg") == NULL && strstr(r.body, "bad|pipe") == NULL);
  nflow_http_response_free(&r);

  /* /api/nbase/status */
  CHECK(nflow_http_request("127.0.0.1", 18802, "GET", "/api/nbase/status", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"reachable\":") != NULL);
  nflow_http_response_free(&r);

  nflow_gateway_stop(gw);
  pthread_join(gt, NULL);
  nflow_gateway_destroy(gw);
}

static void test_rate_limit_prompts_and_export(void) {
  /* Prompt TSV persistence roundtrip */
  const char *pfile = "/tmp/test_nflow_prompts.tsv";
  nflow_prompt_store_t s1, s2;
  nflow_prompts_init(&s1);
  nflow_prompts_init(&s2);
  CHECK(nflow_prompts_put(&s1, "rag", "line1\nline2", "tpl\t1", NULL) == NFLOW_OK);
  CHECK(nflow_prompts_put(&s1, "win\\path", "C:\\docs\\new\\test", "key\\tval\t1\nline2", NULL) == NFLOW_OK);
  CHECK(nflow_prompts_save_file(&s1, "/nonexistent_nflow_dir_xyz/prompts.tsv") == NFLOW_ERR_IO);
  CHECK(nflow_prompts_save_file(&s1, pfile) == NFLOW_OK);
  CHECK(nflow_prompts_load_file(&s2, pfile) == NFLOW_OK);
  nflow_prompt_t loaded;
  CHECK(nflow_prompts_get_latest(&s2, "rag", &loaded));
  CHECK(strcmp(loaded.system_prompt, "line1\nline2") == 0);
  CHECK(strcmp(loaded.user_template, "tpl\t1") == 0);
  CHECK(nflow_prompts_get_latest(&s2, "win\\path", &loaded));
  CHECK(strcmp(loaded.system_prompt, "C:\\docs\\new\\test") == 0);
  CHECK(strcmp(loaded.user_template, "key\\tval\t1\nline2") == 0);
  CHECK(nflow_prompts_delete(&s2, "win\\path") == 1);
  CHECK(nflow_prompts_delete(&s2, "rag") == 1);
  CHECK(!nflow_prompts_get_latest(&s2, "rag", &loaded));
  nflow_prompts_destroy(&s1);
  nflow_prompts_destroy(&s2);
  remove(pfile);

  /* Rate limit (1 rps) + /api/info + /api/traces/export + DELETE /api/prompts/<name> */
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18803;
  cfg.rate_limit_rps = 1;
  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  pthread_t gt;
  CHECK(pthread_create(&gt, NULL, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  nflow_http_response_t r;
  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/v1/models", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/v1/models", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 429);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/api/info", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"standard\":\"C11\"") != NULL);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/api/traces/export", NULL, NULL, "application/x-ndjson", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);

  const char *pbody = "{\"name\":\"tmp-p\",\"system\":\"hello\"}";
  CHECK(nflow_http_request("127.0.0.1", 18803, "POST", "/api/prompts", NULL, NULL, "application/json", pbody, strlen(pbody), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 201);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18803, "DELETE", "/api/prompts/tmp-p", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"deleted\":1") != NULL);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/metrics", NULL, NULL, "text/plain", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "nflow_rate_limited_total 1") != NULL);
  nflow_http_response_free(&r);

  /* Disable rate limit live via POST /api/config -> burst succeeds */
  const char *rl_off = "{\"rate_limit_rps\":0}";
  CHECK(nflow_http_request("127.0.0.1", 18803, "POST", "/api/config", NULL, NULL, "application/json", rl_off, strlen(rl_off), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"rate_limit_rps\":0") != NULL);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/v1/models", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/v1/models", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);

  /* Re-enable rate limit live (1 rps) -> resets window cleanly: 1st 200, burst 429 */
  const char *rl_on = "{\"rate_limit_rps\":1}";
  CHECK(nflow_http_request("127.0.0.1", 18803, "POST", "/api/config", NULL, NULL, "application/json", rl_on, strlen(rl_on), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"rate_limit_rps\":1") != NULL);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/v1/models", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18803, "GET", "/v1/models", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 429);
  nflow_http_response_free(&r);

  nflow_gateway_stop(gw);
  pthread_join(gt, NULL);
  nflow_gateway_destroy(gw);
}

static void *mock_sse_upstream_thread(void *raw) {
  mock_upstream_t *m = (mock_upstream_t *)raw;
  int cfd = accept(m->fd, NULL, NULL);
  if (cfd >= 0) {
    char method[16], path[128], *body = NULL;
    size_t blen = 0;
    if (nflow_http_read_request(cfd, method, sizeof(method), path, sizeof(path), &body, &blen)) {
      m->hits++;
      const char *sse =
          "HTTP/1.1 200 OK\r\n"
          "Content-Type: text/event-stream\r\n"
          "Connection: close\r\n\r\n"
          "data: {\"choices\":[{\"delta\":{\"content\":\"Hel\"}}]}\n\n"
          "data: {\"choices\":[{\"delta\":{\"content\":\"lo\"}}]}\n\n"
          "data: [DONE]\n\n";
      (void)send(cfd, sse, strlen(sse), 0);
    }
    free(body);
    close(cfd);
  }
  return NULL;
}

static void test_sse_streaming_proxy(void) {
  uint16_t sse_port = 0;
  mock_upstream_t m = {bind_ephemeral(&sse_port), sse_port, 0};
  pthread_t st_th;
  CHECK(pthread_create(&st_th, NULL, mock_sse_upstream_thread, &m) == 0);

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18804;
  cfg.providers[0].port = sse_port;
  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  pthread_t gt;
  CHECK(pthread_create(&gt, NULL, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  const char *req =
      "{\"model\":\"qwen3:8b\",\"stream\":true,\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}]}";
  nflow_http_response_t r;
  CHECK(nflow_http_request(
            "127.0.0.1", 18804, "POST", "/v1/chat/completions", NULL, NULL, "application/json", req, strlen(req), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  CHECK(strstr(r.body, "\"Hel\"") != NULL);
  CHECK(strstr(r.body, "\"lo\"") != NULL);
  CHECK(strstr(r.body, "[DONE]") != NULL);
  nflow_http_response_free(&r);

  nflow_gateway_stop(gw);
  pthread_join(gt, NULL);
  nflow_gateway_destroy(gw);
  pthread_join(st_th, NULL);
  close(m.fd);
  CHECK(m.hits == 1);
}

static void test_m3_redact_storage_and_compare(void) {
  /* PII & secret redaction */
  char out[256];
  nflow_redact_pii(
      "Contact alice@example.com with Bearer tok_12345 or sk-abcdef123456 phone 0901234567",
      out,
      sizeof(out));
  CHECK(strstr(out, "alice@example.com") == NULL);
  CHECK(strstr(out, "sk-abcdef123456") == NULL);
  CHECK(strstr(out, "tok_12345") == NULL);
  CHECK(strstr(out, "0901234567") == NULL);
  CHECK(strstr(out, "[REDACTED_EMAIL]") != NULL);
  CHECK(strstr(out, "[REDACTED_KEY]") != NULL);
  CHECK(strstr(out, "[REDACTED_NUM]") != NULL);

#ifdef NFLOW_USE_SQLITE
  /* SQLite/WAL persistent trace storage roundtrip */
  const char *dbp = "/tmp/test_nflow_m3.db";
  remove(dbp);
  nflow_storage_t *st = NULL;
  CHECK(nflow_storage_open(dbp, &st) == NFLOW_OK);
  CHECK(nflow_storage_is_enabled(st));
  nflow_trace_t tr;
  memset(&tr, 0, sizeof(tr));
  tr.timestamp_ms = 123456;
  snprintf(tr.model, sizeof(tr.model), "qwen3:8b");
  tr.http_status = 200;
  nflow_storage_save_trace(st, &tr);
  CHECK(nflow_storage_trace_count(st) == 1);
  nflow_storage_close(st);
  remove(dbp);
  remove("/tmp/test_nflow_m3.db-wal");
  remove("/tmp/test_nflow_m3.db-shm");
#endif

  /* A/B eval compare endpoint smoke */
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18805;
  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  nflow_thread_t gt;
  CHECK(nflow_thread_create(&gt, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  const char *cmp_body = "{\"model_a\":\"m1\",\"model_b\":\"m2\",\"input\":\"hi\",\"expected_contains\":\"ok\"}";
  nflow_http_response_t r;
  CHECK(nflow_http_request(
            "127.0.0.1", 18805, "POST", "/api/evals/compare", NULL, NULL, "application/json", cmp_body, strlen(cmp_body), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"winner\":") != NULL);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18805, "GET", "/api/stats", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"pii_redact_enabled\":true") != NULL);
  nflow_http_response_free(&r);

  nflow_gateway_stop(gw);
  nflow_thread_join(gt);
  nflow_gateway_destroy(gw);
}

static void *mock_nbase_search_thread(void *raw) {
  mock_upstream_t *m = (mock_upstream_t *)raw;
  int cfd = accept(m->fd, NULL, NULL);
  if (cfd >= 0) {
    char method[16], path[128], *body = NULL;
    size_t blen = 0;
    if (nflow_http_read_request(cfd, method, sizeof(method), path, sizeof(path), &body, &blen)) {
      if (strcmp(path, "/api/search/text") == 0 && body && strstr(body, "qwen3") != NULL) {
        m->hits++;
        const char *resp = "{\"results\":[{\"id\":1,\"score\":4.2,\"meta\":{\"kind\":\"nflow_trace\",\"model\":\"qwen3:8b\"}}]}";
        nflow_http_send_response(cfd, 200, "OK", "application/json", NULL, resp, strlen(resp));
      } else {
        const char *err = "{\"error\":\"bad path\"}";
        nflow_http_send_response(cfd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
      }
    }
    free(body);
    close(cfd);
  }
  return NULL;
}

static void test_nbase_trace_search(void) {
  uint16_t nb_port = 0;
  mock_upstream_t nb = {bind_ephemeral(&nb_port), nb_port, 0};
  nflow_thread_t nt;
  CHECK(nflow_thread_create(&nt, mock_nbase_search_thread, &nb) == 0);

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18806;
  snprintf(cfg.nbase_host, sizeof(cfg.nbase_host), "127.0.0.1");
  cfg.nbase_port = nb_port;
  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  nflow_thread_t gt;
  CHECK(nflow_thread_create(&gt, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  nflow_http_response_t r;
  CHECK(nflow_http_request("127.0.0.1", 18806, "GET", "/api/traces/search", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 400);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18806, "GET", "/api/traces/search?q=qwen3&k=5", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "nflow_trace") != NULL);
  nflow_http_response_free(&r);

  nflow_gateway_stop(gw);
  nflow_thread_join(gt);
  nflow_gateway_destroy(gw);
  nflow_thread_join(nt);
  close(nb.fd);
  CHECK(nb.hits == 1);

  /* Trace -> nbase JSON formatter escapes endpoint/model/provider and clamps non-finite metrics */
  nflow_trace_t tr;
  memset(&tr, 0, sizeof(tr));
  tr.timestamp_ms = 1700000000123LL;
  snprintf(tr.endpoint, sizeof(tr.endpoint), "/v1/\"chat\"\n");
  snprintf(tr.model, sizeof(tr.model), "gpt-\"4\"\\x");
  snprintf(tr.provider, sizeof(tr.provider), "prov\\1\t\"a\"");
  snprintf(tr.prompt_preview, sizeof(tr.prompt_preview), "hello \"world\"");
  tr.http_status = 200;
  tr.latency_ms = NAN;
  tr.est_cost_usd = INFINITY;
  char nbuf[2048];
  int flen = nflow_storage_format_trace_nbase_json(42ULL, &tr, nbuf, sizeof(nbuf));
  CHECK(flen > 0 && (size_t)flen < sizeof(nbuf));
  char chk[256] = {0};
  double dval = -1.0;
  CHECK(nflow_json_get_string(nbuf, "endpoint", chk, sizeof(chk)) && strcmp(chk, "/v1/\"chat\"\n") == 0);
  CHECK(nflow_json_get_string(nbuf, "model", chk, sizeof(chk)) && strcmp(chk, "gpt-\"4\"\\x") == 0);
  CHECK(nflow_json_get_string(nbuf, "provider", chk, sizeof(chk)) && strcmp(chk, "prov\\1\t\"a\"") == 0);
  CHECK(nflow_json_get_double(nbuf, "latency_ms", &dval) && dval == 0.0);
  CHECK(nflow_json_get_double(nbuf, "cost_usd", &dval) && dval == 0.0);
  char small_buf[32];
  CHECK(nflow_storage_format_trace_nbase_json(42ULL, &tr, small_buf, sizeof(small_buf)) < 0);
}

static void test_health_full_and_reset_circuit(void) {
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18807;
  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  nflow_thread_t gt;
  CHECK(nflow_thread_create(&gt, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  nflow_http_response_t r;
  CHECK(nflow_http_request("127.0.0.1", 18807, "GET", "/api/health/full", NULL, NULL, "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"open_circuits\":0") != NULL);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18807, "POST", "/api/providers/ollama/reset-circuit", NULL, NULL, "application/json", "{}", 2, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "\"reset\":true") != NULL);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18807, "POST", "/api/providers/nope/reset-circuit", NULL, NULL, "application/json", "{}", 2, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 404);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18807, "GET", "/metrics", NULL, NULL, "text/plain", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && strstr(r.body, "nflow_latency_ms_min") != NULL && strstr(r.body, "nflow_latency_ms_max") != NULL);
  nflow_http_response_free(&r);

  nflow_gateway_stop(gw);
  nflow_thread_join(gt);
  nflow_gateway_destroy(gw);
}

static void test_config_save_load_https(void) {
  const char *path = "/tmp/test_nflow_https_providers.conf";
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  nflow_provider_t tls_p;
  memset(&tls_p, 0, sizeof(tls_p));
  snprintf(tls_p.name, sizeof(tls_p.name), "openai-tls");
  snprintf(tls_p.model_prefix, sizeof(tls_p.model_prefix), "gpt-");
  snprintf(tls_p.host, sizeof(tls_p.host), "api.openai.com");
  tls_p.port = 443;
  snprintf(tls_p.base_path, sizeof(tls_p.base_path), "/v1");
  tls_p.use_tls = true;
  CHECK(nflow_config_add_provider(&cfg, &tls_p) == NFLOW_OK);
  CHECK(nflow_config_save_file(&cfg, path) == NFLOW_OK);

  nflow_config_t loaded;
  nflow_config_init_default(&loaded);
  CHECK(nflow_config_load_file(&loaded, path) == NFLOW_OK);
  CHECK(strcmp(loaded.providers_file, path) == 0);
  bool found_tls = false;
  for (size_t i = 0; i < loaded.provider_count; i++) {
    if (strcmp(loaded.providers[i].name, "openai-tls") == 0) {
      CHECK(loaded.providers[i].use_tls == true);
      CHECK(loaded.providers[i].port == 443);
      found_tls = true;
    }
  }
  CHECK(found_tls);
  remove(path);
}

static void test_redact_metrics_and_budget_guardrail(void) {
  /* 1. PII redaction edge cases */
  char out[512];
  /* NULL, empty, and zero-capacity guards */
  nflow_redact_pii(NULL, NULL, 0);
  out[0] = 'x';
  nflow_redact_pii(NULL, out, sizeof(out));
  CHECK(out[0] == '\0');
  nflow_redact_pii("hello", out, 0);
  nflow_redact_pii("", out, sizeof(out));
  CHECK(out[0] == '\0');

  /* Clean passthrough (prose, short numbers, non-email @, alnum-prefixed digits) */
  const char *clean = "Order 2026 qty 42 ref id1234567890 @mention user@localhost ok";
  nflow_redact_pii(clean, out, sizeof(out));
  CHECK(strcmp(out, clean) == 0);

  /* AIza, ghp_, sk- keys, Bearer token, tagged subdomain email, spaced/hyphenated numbers */
  const char *dirty =
      "gem=AIzaSyTest12345 gh=ghp_abcDEF123456 key=sk-xyz987654 "
      "auth=Bearer jwt_token_99 mail=ops+alerts@sub.example.org "
      "card=4111-1111-1111-1111 tel=090 123 4567";
  nflow_redact_pii(dirty, out, sizeof(out));
  CHECK(strstr(out, "AIzaSyTest12345") == NULL);
  CHECK(strstr(out, "ghp_abcDEF123456") == NULL);
  CHECK(strstr(out, "sk-xyz987654") == NULL);
  CHECK(strstr(out, "jwt_token_99") == NULL);
  CHECK(strstr(out, "ops+alerts@sub.example.org") == NULL);
  CHECK(strstr(out, "4111-1111-1111-1111") == NULL);
  CHECK(strstr(out, "090 123 4567") == NULL);
  CHECK(strstr(out, "gem=[REDACTED_KEY]") != NULL);
  CHECK(strstr(out, "gh=[REDACTED_KEY]") != NULL);
  CHECK(strstr(out, "key=[REDACTED_KEY]") != NULL);
  CHECK(strstr(out, "Bearer [REDACTED]") != NULL);
  CHECK(strstr(out, "mail=[REDACTED_EMAIL]") != NULL);
  CHECK(strstr(out, "card=[REDACTED_NUM]") != NULL);
  CHECK(strstr(out, "tel=[REDACTED_NUM]") != NULL);

  /* Word-boundary, JWT dots, trailing prefix (no OOB read), and exact small-buffer bounds */
  const char *prose_words = "task-manager disk-0 ask-me-later trailing sk- AIza ghp_ Bearer ";
  nflow_redact_pii(prose_words, out, sizeof(out));
  CHECK(strcmp(out, prose_words) == 0);

  nflow_redact_pii("Use Bearer eyJaaa.eyJbbb.ccc.", out, sizeof(out));
  CHECK(strcmp(out, "Use Bearer [REDACTED].") == 0);

  nflow_redact_pii("pat=github_pat_12345_abc", out, sizeof(out));
  CHECK(strcmp(out, "pat=[REDACTED_KEY]") == 0);

  char exact18[18];
  memset(exact18, 'Z', sizeof(exact18));
  nflow_redact_pii("Bearer secret123", exact18, sizeof(exact18));
  CHECK(strcmp(exact18, "Bearer [REDACTED]") == 0);

  char tight17[17];
  memset(tight17, 'Z', sizeof(tight17));
  nflow_redact_pii("Bearer secret123", tight17, sizeof(tight17));
  CHECK(tight17[0] == '\0');

  char trunc10[10];
  nflow_redact_pii("hello world", trunc10, sizeof(trunc10));
  CHECK(strcmp(trunc10, "hello wor") == 0);

  /* 2. Prometheus /metrics full format check */
  nflow_tracer_t trc;
  nflow_tracer_init(&trc, NULL);
  nflow_trace_t t;
  memset(&t, 0, sizeof(t));
  t.http_status = 200;
  t.cache_status = NFLOW_CACHE_HIT_SEMANTIC;
  t.latency_ms = 5.0;
  t.prompt_tokens = 15;
  t.completion_tokens = 25;
  t.est_cost_usd = 0.0025;
  nflow_tracer_record(&trc, &t);

  memset(&t, 0, sizeof(t));
  t.http_status = 500;
  t.cache_status = NFLOW_CACHE_MISS;
  t.latency_ms = 120.0;
  nflow_tracer_record(&trc, &t);

  char prom[2048];
  size_t pn = nflow_tracer_format_prometheus(&trc, 7, prom, sizeof(prom));
  CHECK(pn > 0 && pn < sizeof(prom));
  CHECK(strstr(prom, "# HELP nflow_requests_total") != NULL);
  CHECK(strstr(prom, "# TYPE nflow_requests_total counter") != NULL);
  CHECK(strstr(prom, "nflow_requests_total 2\n") != NULL);
  CHECK(strstr(prom, "nflow_cache_hits_total{tier=\"semantic\"} 1\n") != NULL);
  CHECK(strstr(prom, "nflow_cache_misses_total 1\n") != NULL);
  CHECK(strstr(prom, "nflow_upstream_errors_total 1\n") != NULL);
  CHECK(strstr(prom, "nflow_tokens_total{type=\"prompt\"} 15\n") != NULL);
  CHECK(strstr(prom, "nflow_tokens_total{type=\"completion\"} 25\n") != NULL);
  CHECK(strstr(prom, "nflow_cost_usd_total 0.002500\n") != NULL);
  CHECK(strstr(prom, "nflow_latency_ms_avg ") != NULL);
  CHECK(strstr(prom, "nflow_latency_ms_p95 ") != NULL);
  CHECK(strstr(prom, "nflow_cache_entries 7\n") != NULL);
  nflow_tracer_destroy(&trc);

  /* 3. Daily budget guardrail (402 Payment Required) enforcement */
  uint16_t paid_port = 0, free_port = 0;
  mock_upstream_t paid_m = {bind_ephemeral(&paid_port), paid_port, 0};
  mock_upstream_t free_m = {bind_ephemeral(&free_port), free_port, 0};
  pthread_t pt, ft;
  CHECK(pthread_create(&pt, NULL, mock_upstream_thread, &paid_m) == 0);
  CHECK(pthread_create(&ft, NULL, mock_upstream_thread, &free_m) == 0);

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18808;
  cfg.nbase_port = 18899;
  cfg.daily_budget_usd = 0.01;
  snprintf(cfg.providers[0].name, sizeof(cfg.providers[0].name), "paid-primary");
  cfg.providers[0].port = paid_port;
  cfg.providers[0].cost_per_1k_prompt = 1.0;
  cfg.providers[0].cost_per_1k_completion = 1.0;

  nflow_provider_t free_p;
  memset(&free_p, 0, sizeof(free_p));
  snprintf(free_p.name, sizeof(free_p.name), "free-local");
  snprintf(free_p.model_prefix, sizeof(free_p.model_prefix), "free-");
  snprintf(free_p.host, sizeof(free_p.host), "127.0.0.1");
  free_p.port = free_port;
  snprintf(free_p.base_path, sizeof(free_p.base_path), "/v1");
  CHECK(nflow_config_add_provider(&cfg, &free_p) == NFLOW_OK);

  nflow_provider_t comp_p;
  memset(&comp_p, 0, sizeof(comp_p));
  snprintf(comp_p.name, sizeof(comp_p.name), "comp-only");
  snprintf(comp_p.model_prefix, sizeof(comp_p.model_prefix), "comp-");
  snprintf(comp_p.host, sizeof(comp_p.host), "127.0.0.1");
  comp_p.port = paid_port;
  comp_p.cost_per_1k_prompt = 0.0;
  comp_p.cost_per_1k_completion = 1.0;
  snprintf(comp_p.base_path, sizeof(comp_p.base_path), "/v1");
  CHECK(nflow_config_add_provider(&cfg, &comp_p) == NFLOW_OK);

  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  pthread_t gt;
  CHECK(pthread_create(&gt, NULL, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  const char *paid_req =
      "{\"model\":\"paid-m\",\"cache\":false,\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}]}";
  const char *free_req =
      "{\"model\":\"free-local\",\"cache\":false,\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}]}";
  nflow_http_response_t r;

  /* First paid request succeeds (8 prompt + 9 completion tokens => $0.017 >= $0.01 budget). */
  CHECK(nflow_http_request("127.0.0.1", 18808, "POST", "/v1/chat/completions", NULL, NULL,
                           "application/json", paid_req, strlen(paid_req), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);

  /* Second paid request is rejected with 402 without hitting upstream again. */
  CHECK(nflow_http_request("127.0.0.1", 18808, "POST", "/v1/chat/completions", NULL, NULL,
                           "application/json", paid_req, strlen(paid_req), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 402);
  CHECK(r.body && strstr(r.body, "daily budget exceeded") != NULL);
  nflow_http_response_free(&r);

  /* Completion-only paid provider is also rejected with 402 after budget is exceeded. */
  const char *comp_req =
      "{\"model\":\"comp-m\",\"cache\":false,\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}]}";
  CHECK(nflow_http_request("127.0.0.1", 18808, "POST", "/v1/chat/completions", NULL, NULL,
                           "application/json", comp_req, strlen(comp_req), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 402);
  CHECK(r.body && strstr(r.body, "daily budget exceeded") != NULL);
  nflow_http_response_free(&r);

  /* Free provider remains accessible after daily budget is exceeded. */
  CHECK(nflow_http_request("127.0.0.1", 18808, "POST", "/v1/chat/completions", NULL, NULL,
                           "application/json", free_req, strlen(free_req), 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  nflow_http_response_free(&r);

  /* Stats and metrics reflect spend and request count. */
  CHECK(nflow_http_request("127.0.0.1", 18808, "GET", "/api/stats", NULL, NULL,
                           "application/json", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  CHECK(strstr(r.body, "\"daily_budget_usd\":0.010000") != NULL);
  CHECK(strstr(r.body, "\"daily_spend_usd\":0.017000") != NULL);
  nflow_http_response_free(&r);

  CHECK(nflow_http_request("127.0.0.1", 18808, "GET", "/metrics", NULL, NULL,
                           "text/plain", NULL, 0, 2000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  CHECK(strstr(r.body, "nflow_requests_total 4\n") != NULL);
  CHECK(strstr(r.body, "nflow_cost_usd_total 0.017000\n") != NULL);
  nflow_http_response_free(&r);

  /* Prometheus formatter NULL / zero-cap safety */
  char psmall[1];
  nflow_tracer_t local_tr;
  nflow_tracer_init(&local_tr, NULL);
  CHECK(nflow_tracer_format_prometheus(NULL, 0, psmall, sizeof(psmall)) == 0);
  CHECK(nflow_tracer_format_prometheus(&local_tr, 0, psmall, 0) == 0);
  nflow_tracer_destroy(&local_tr);

  nflow_gateway_stop(gw);
  pthread_join(gt, NULL);
  nflow_gateway_destroy(gw);
  pthread_join(pt, NULL);
  pthread_join(ft, NULL);
  close(paid_m.fd);
  close(free_m.fd);
  CHECK(paid_m.hits == 1 && free_m.hits == 1);
}

static void test_eval_batch_and_compare_json(void) {
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18809;

  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  nflow_thread_t gt;
  CHECK(nflow_thread_create(&gt, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  const char *suite =
      "{\"cases\":[{\"model\":\"m1\",\"input\":\"hello\",\"expected_contains\":\"hello\"},"
      "{\"model\":\"m1\",\"input\":\"hello\",\"expected_contains\":\"__nope__\"}]}";
  nflow_http_response_t r;
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/batch", NULL, NULL,
                           "application/json", suite, strlen(suite), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  CHECK(r.body && strstr(r.body, "\"total\":2") != NULL);
  CHECK(strstr(r.body, "\"pass_rate\":") != NULL);
  nflow_http_response_free(&r);

  /* Top-level array batch suite is accepted cleanly */
  const char *top_arr = "[{\"model\":\"m1\",\"input\":\"hello\",\"expected_contains\":\"hello\"}]";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/batch", NULL, NULL,
                           "application/json", top_arr, strlen(top_arr), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && r.body && strstr(r.body, "\"total\":1") != NULL);
  nflow_http_response_free(&r);

  /* Guardrails: bracket inside string, empty cases, unterminated case object, blank compare input */
  const char *fake_bracket = "{\"meta\":\"[{\\\"model\\\":\\\"m1\\\"}]\"}";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/batch", NULL, NULL,
                           "application/json", fake_bracket, strlen(fake_bracket), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 400);
  nflow_http_response_free(&r);

  const char *empty_cases = "{\"cases\":[]}";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/batch", NULL, NULL,
                           "application/json", empty_cases, strlen(empty_cases), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 400);
  nflow_http_response_free(&r);

  const char *unclosed_case = "{\"cases\":[{\"model\":\"m1\",\"input\":\"hi\"]}";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/batch", NULL, NULL,
                           "application/json", unclosed_case, strlen(unclosed_case), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 400);
  nflow_http_response_free(&r);

  const char *blank_input_case = "{\"case_id\":\"blank-1\",\"model\":\"m1\",\"input\":\"   \"}";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/run", NULL, NULL,
                           "application/json", blank_input_case, strlen(blank_input_case), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && r.body && strstr(r.body, "\"passed\":false") != NULL);
  CHECK(strstr(r.body, "\"http_status\":400") != NULL);
  nflow_http_response_free(&r);

  const char *cmp_blank = "{\"model_a\":\"m1\",\"model_b\":\"m2\",\"input\":\"  \"}";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/compare", NULL, NULL,
                           "application/json", cmp_blank, strlen(cmp_blank), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 400);
  nflow_http_response_free(&r);

  const char *cmp_escaped =
      "{\"model_a\":\"m\\\"1\",\"model_b\":\"m\\\\2\",\"input\":\"hi \\\"there\\\"\",\"expected_contains\":\"hello\"}";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/compare", NULL, NULL,
                           "application/json", cmp_escaped, strlen(cmp_escaped), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  CHECK(r.body && strstr(r.body, "\"winner\":") != NULL);
  CHECK(strstr(r.body, "\"model\":\"m\\\"1\"") != NULL);
  CHECK(strstr(r.body, "\"model\":\"m\\\\2\"") != NULL);
  nflow_http_response_free(&r);

  const char *eval_escaped =
      "{\"case_id\":\"id\\\"1\\\\2\",\"model\":\"m\\\"1\",\"input\":\"hello\",\"expected_contains\":\"hello\"}";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/evals/run", NULL, NULL,
                           "application/json", eval_escaped, strlen(eval_escaped), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200);
  CHECK(r.body && strstr(r.body, "\"case_id\":\"id\\\"1\\\\2\"") != NULL);
  nflow_http_response_free(&r);

  const char *prompt_escaped = "{\"name\":\"sys\\\"p\\\\1\",\"system\":\"be safe\",\"user_template\":\"hi\"}";
  CHECK(nflow_http_request("127.0.0.1", 18809, "POST", "/api/prompts", NULL, NULL,
                           "application/json", prompt_escaped, strlen(prompt_escaped), 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 201 && r.body && strstr(r.body, "\"name\":\"sys\\\"p\\\\1\"") != NULL);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18809, "GET", "/api/prompts", NULL, NULL,
                           "application/json", NULL, 0, 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && r.body && strstr(r.body, "\"name\":\"sys\\\"p\\\\1\"") != NULL);
  nflow_http_response_free(&r);
  CHECK(nflow_http_request("127.0.0.1", 18809, "GET", "/api/prompts/sys%22p%5C1", NULL, NULL,
                           "application/json", NULL, 0, 3000, &r) == NFLOW_OK);
  CHECK(r.status_code == 200 && r.body && strstr(r.body, "\"name\":\"sys\\\"p\\\\1\"") != NULL);
  nflow_http_response_free(&r);

  nflow_gateway_stop(gw);
  nflow_thread_join(gt);
  nflow_gateway_destroy(gw);
}

static void test_gateway_bind_host_ipv6_and_invalid(void) {
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18810;
  snprintf(cfg.bind_host, sizeof(cfg.bind_host), "%s", "not-an-ip");
  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  CHECK(nflow_gateway_serve(gw) == NFLOW_ERR_INVALID);
  nflow_gateway_destroy(gw);

  nflow_config_init_default(&cfg);
  cfg.listen_port = 18810;
  snprintf(cfg.bind_host, sizeof(cfg.bind_host), "%s", "::1");
  gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  nflow_thread_t gt;
  CHECK(nflow_thread_create(&gt, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 25000000L};
  nflow_http_response_t r;
  bool ipv6_ok = false;
  for (int i = 0; i < 40; i++) {
    if (nflow_http_request("::1", 18810, "GET", "/health", NULL, NULL, "application/json", NULL, 0, 500, &r) == NFLOW_OK) {
      ipv6_ok = (r.status_code == 200);
      nflow_http_response_free(&r);
      break;
    }
    nanosleep(&nap, NULL);
  }
  nflow_gateway_stop(gw);
  nflow_thread_join(gt);
  nflow_gateway_destroy(gw);
  if (!ipv6_ok) {
    printf("  (skipping IPv6 ::1 loopback check — unavailable on host)\n");
  }
}

static void test_parse_http_url_ipv6(void) {
  char host[128];
  char path[128];
  uint16_t port = 0;

  CHECK(nflow_parse_http_url("http://[::1]:8787/health", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(strcmp(host, "::1") == 0 && port == 8787 && strcmp(path, "/health") == 0);

  CHECK(nflow_parse_http_url("http://[::1]/v1/models", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(strcmp(host, "::1") == 0 && port == 80 && strcmp(path, "/v1/models") == 0);

  CHECK(nflow_parse_http_url("https://[2001:db8::1]:8443", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(strcmp(host, "2001:db8::1") == 0 && port == 8443 && strcmp(path, "") == 0);

  CHECK(nflow_parse_http_url("https://[::1]/v1", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(strcmp(host, "::1") == 0 && port == 443 && strcmp(path, "/v1") == 0);

  CHECK(nflow_parse_http_url("https://api.example.com/v1", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(strcmp(host, "api.example.com") == 0 && port == 443 && strcmp(path, "/v1") == 0);

  CHECK(!nflow_parse_http_url("http://[::1", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://[]:8787", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://[::1]abc:8787", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://127.0.0.1:0/health", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://127.0.0.1:65536/health", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://[::1]:70000/health", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://127.0.0.1:abc/health", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://127.0.0.1:/health", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("not-a-url", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("127.0.0.1:8787", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("ftp://127.0.0.1:8787/v1", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("ftp://example.com/v1", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://user@127.0.0.1:8787/v1", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://::1:8787/v1", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://127.0.0.1?x=1", host, sizeof(host), &port, path, sizeof(path)));
  CHECK(!nflow_parse_http_url("http://bad host:8787/v1", host, sizeof(host), &port, path, sizeof(path)));
  char tiny_host[5];
  CHECK(!nflow_parse_http_url("http://127.0.0.1:8787/health", tiny_host, sizeof(tiny_host), &port, path, sizeof(path)));

  char enc[128];
  char dec[128];
  CHECK(nflow_url_encode_component("mcp & prompt#1/v2", enc, sizeof(enc)));
  CHECK(strcmp(enc, "mcp%20%26%20prompt%231%2Fv2") == 0);
  CHECK(nflow_url_decode_component(enc, strlen(enc), dec, sizeof(dec), false));
  CHECK(strcmp(dec, "mcp & prompt#1/v2") == 0);
  CHECK(nflow_url_decode_component("a+b%20c", 7U, dec, sizeof(dec), true));
  CHECK(strcmp(dec, "a b c") == 0);
  CHECK(!nflow_url_decode_component("%ZZ", 3U, dec, sizeof(dec), false));
  CHECK(!nflow_url_decode_component("%00", 3U, dec, sizeof(dec), false));

  /* Safe HTTP chunked decoding (extensions + 64-bit overflow guard) */
  size_t clen = 0U;
  char *c1 = nflow_http_decode_chunked("5\r\nhello\r\n6;ext=1\r\n world\r\n0\r\n\r\n", 29U, &clen);
  CHECK(c1 && clen == 11U && strcmp(c1, "hello world") == 0);
  free(c1);

  const char *ovf_raw = "ffffffffffffffff\r\nhi";
  char *c2 = nflow_http_decode_chunked(ovf_raw, strlen(ovf_raw), &clen);
  CHECK(c2 && clen == 2U && strcmp(c2, "hi") == 0);
  free(c2);

  /* CRLF header injection rejection before dialing upstream */
  nflow_http_response_t hres;
  CHECK(nflow_http_request("127.0.0.1", 1, "GET", "/ok\r\nX-Evil: 1", NULL, NULL, "application/json", NULL, 0U, 100, &hres) == NFLOW_ERR_INVALID);
  CHECK(nflow_http_request("127.0.0.1", 1, "GET", "/ok", "tok\nEvil: 1", NULL, "application/json", NULL, 0U, 100, &hres) == NFLOW_ERR_INVALID);
  CHECK(nflow_http_request("127.0.0.1", 1, "GET", "/ok", NULL, "key\rEvil: 1", "application/json", NULL, 0U, 100, &hres) == NFLOW_ERR_INVALID);

  /* Long extra_headers in nflow_http_send_response must dynamically grow instead of stack OOB read */
  int sp[2] = {-1, -1};
  CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0);
  char big_eh[2400];
  memset(big_eh, 'a', sizeof(big_eh));
  memcpy(big_eh, "X-Long: ", 8U);
  big_eh[2300] = '\r';
  big_eh[2301] = '\n';
  big_eh[2302] = '\0';
  nflow_http_send_response(sp[0], 200, "OK", "text/plain", big_eh, "ok", 2U);
  close(sp[0]);
  char rbuf[4096];
  size_t rtot = 0U;
  for (;;) {
    ssize_t nr = recv(sp[1], rbuf + rtot, sizeof(rbuf) - 1U - rtot, 0);
    if (nr <= 0) break;
    rtot += (size_t)nr;
  }
  close(sp[1]);
  rbuf[rtot] = '\0';
  CHECK(rtot > 2350U && strstr(rbuf, "\r\n\r\nok") != NULL);
}

static void test_config_ipv6_save_load_and_env_bounds(void) {
  const char *path = "/tmp/test_nflow_ipv6_providers.conf";
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.provider_count = 0;

  nflow_provider_t v6p;
  memset(&v6p, 0, sizeof(v6p));
  strncpy(v6p.name, "v6local", sizeof(v6p.name) - 1);
  strncpy(v6p.model_prefix, "v6-", sizeof(v6p.model_prefix) - 1);
  strncpy(v6p.host, "::1", sizeof(v6p.host) - 1);
  v6p.port = 9443;
  strncpy(v6p.base_path, "/v1/chat", sizeof(v6p.base_path) - 1);
  v6p.use_tls = true;
  v6p.is_default = true;
  CHECK(nflow_config_add_provider(&cfg, &v6p) == NFLOW_OK);
  CHECK(nflow_config_save_file(&cfg, path) == NFLOW_OK);

  nflow_config_t loaded;
  nflow_config_init_default(&loaded);
  CHECK(nflow_config_load_file(&loaded, path) == NFLOW_OK);
  remove(path);

  const nflow_provider_t *got = nflow_config_match_provider(&loaded, "v6-model");
  CHECK(got != NULL && strcmp(got->name, "v6local") == 0);
  CHECK(strcmp(got->host, "::1") == 0 && got->port == 9443 && got->use_tls);
  CHECK(strcmp(got->base_path, "/v1/chat") == 0);

  setenv("NFLOW_PORT", "70000", 1);
  setenv("NFLOW_DAILY_BUDGET_USD", "nan", 1);
  setenv("NFLOW_RATE_LIMIT_RPS", "bad", 1);
  setenv("NFLOW_UPSTREAM_URL", "https://[::1]:8443/v1", 1);
  nflow_config_t env_cfg;
  nflow_config_init_default(&env_cfg);
  CHECK(nflow_config_load_env(&env_cfg) == NFLOW_OK);
  CHECK(env_cfg.listen_port == 8787);
  CHECK(env_cfg.daily_budget_usd == 0.0);
  CHECK(env_cfg.rate_limit_rps == 0U);
  CHECK(env_cfg.provider_count > 0);
  CHECK(strcmp(env_cfg.providers[0].host, "::1") == 0 && env_cfg.providers[0].port == 8443 && env_cfg.providers[0].use_tls);
  unsetenv("NFLOW_PORT");
  unsetenv("NFLOW_DAILY_BUDGET_USD");
  unsetenv("NFLOW_RATE_LIMIT_RPS");
  unsetenv("NFLOW_UPSTREAM_URL");
}

static void test_updater_validators(void) {
  CHECK(nflow_upd_valid_repo("N2FlowJS/nflow"));
  CHECK(nflow_upd_valid_repo("N2FlowJS/.github"));
  CHECK(!nflow_upd_valid_repo(NULL));
  CHECK(!nflow_upd_valid_repo(""));
  CHECK(!nflow_upd_valid_repo("../evil"));
  CHECK(!nflow_upd_valid_repo("./evil"));
  CHECK(!nflow_upd_valid_repo("org/."));
  CHECK(!nflow_upd_valid_repo("org/.."));
  CHECK(!nflow_upd_valid_repo("bad/repo/x"));
  CHECK(!nflow_upd_valid_repo("no_slash"));

  CHECK(nflow_upd_valid_tag("v2.4.34"));
  CHECK(nflow_upd_valid_tag("v2.4.34-rc.1"));
  CHECK(!nflow_upd_valid_tag(NULL));
  CHECK(!nflow_upd_valid_tag(""));
  CHECK(!nflow_upd_valid_tag("."));
  CHECK(!nflow_upd_valid_tag("../tag"));
  CHECK(!nflow_upd_valid_tag("bad/tag"));
  CHECK(!nflow_upd_valid_tag("$(whoami)"));
  CHECK(!nflow_upd_valid_tag("v12345678901234567890123456789012345678901234567890123456789012345"));

  CHECK(nflow_upd_valid_asset("nflow-2.4.34-windows-x64-setup.exe"));
  CHECK(!nflow_upd_valid_asset(NULL));
  CHECK(!nflow_upd_valid_asset(""));
  CHECK(!nflow_upd_valid_asset("."));
  CHECK(!nflow_upd_valid_asset("../evil.exe"));
  CHECK(!nflow_upd_valid_asset("sub/file.exe"));

  CHECK(nflow_upd_valid_url("https://github.com/N2FlowJS/nflow/releases/latest"));
  CHECK(nflow_upd_valid_url("https://objects.githubusercontent.com/github-production-release-asset/foo"));
  CHECK(nflow_upd_valid_url("https://release-assets.githubusercontent.com/github-production-release-asset/bar"));
  CHECK(!nflow_upd_valid_url("http://github.com/N2FlowJS/nflow"));
  CHECK(!nflow_upd_valid_url("https://evil.example.com/N2FlowJS/nflow"));
  CHECK(!nflow_upd_valid_url("https://github.com/N2FlowJS/nflow?x=$(id)"));

  CHECK(nflow_upd_cmp_semver("v2.4.34", "2.4.33") > 0);
  CHECK(nflow_upd_cmp_semver("2.4.34", "v2.4.34") == 0);

  nflow_update_info_t info;
  char err[256] = {0};
  CHECK(!nflow_updater_check_tag("N2FlowJS/nflow", "v1.0.0", NULL, err, sizeof(err)));
  CHECK(!nflow_updater_check_tag("../evil", "latest", &info, err, sizeof(err)));
  CHECK(strstr(err, "invalid repository format") != NULL);
  CHECK(!nflow_updater_check_tag("./evil", "v1.0.0", &info, err, sizeof(err)));
  CHECK(!nflow_updater_check_tag("org/.", "v1.0.0", &info, err, sizeof(err)));
  CHECK(!nflow_updater_check_tag("N2FlowJS/nflow", ".", &info, err, sizeof(err)));
  CHECK(strstr(err, "invalid release tag") != NULL);
  CHECK(!nflow_updater_check_tag("N2FlowJS/nflow", "../evil", &info, err, sizeof(err)));

  memset(&info, 0, sizeof(info));
  snprintf(info.asset_name, sizeof(info.asset_name), ".");
  snprintf(info.download_url, sizeof(info.download_url), "https://github.com/N2FlowJS/nflow/releases/download/v1/a");
  snprintf(info.checksums_url, sizeof(info.checksums_url), "https://github.com/N2FlowJS/nflow/releases/download/v1/SHA256SUMS.txt");
  CHECK(!nflow_updater_install(&info, err, sizeof(err)));
  CHECK(strstr(err, "missing valid asset") != NULL);
}

static void test_config_file_and_json_number_guards(void) {
  int64_t iv = 0;
  double dv = 0.0;
  bool bv = false;

  CHECK(!nflow_json_get_i64("{\"a\":12abc}", "a", &iv));
  CHECK(!nflow_json_get_i64("{\"a\":12.5}", "a", &iv));
  CHECK(!nflow_json_get_i64("{\"a\":+12}", "a", &iv));
  CHECK(!nflow_json_get_i64("{\"a\":99999999999999999999999}", "a", &iv));
  CHECK(nflow_json_get_i64("{\"a\": -42 }", "a", &iv) && iv == -42);

  CHECK(!nflow_json_get_double("{\"d\":+0.5}", "d", &dv));
  CHECK(!nflow_json_get_double("{\"d\":0.5xyz}", "d", &dv));
  CHECK(!nflow_json_get_double("{\"d\":0x10}", "d", &dv));
  CHECK(!nflow_json_get_double("{\"d\":1e9999}", "d", &dv));
  CHECK(!nflow_json_get_double("{\"d\":NaN}", "d", &dv));
  CHECK(nflow_json_get_double("{\"d\": 1.5e-2 }", "d", &dv) && dv > 0.014 && dv < 0.016);

  CHECK(!nflow_json_get_bool("{\"b\":true_ish}", "b", &bv));
  CHECK(!nflow_json_get_bool("{\"b\":false1}", "b", &bv));
  CHECK(nflow_json_get_bool("{\"b\": true }", "b", &bv) && bv == true);
  CHECK(nflow_json_has_key("{\"k\":0}", "k"));
  CHECK(!nflow_json_has_key("{\"other\":\"\\\"k\\\":1\"}", "k"));

  const char *path = "/tmp/test_nflow_config_guards.conf";
  FILE *fp = fopen(path, "w");
  CHECK(fp != NULL);
  fprintf(fp, "|empty|http://127.0.0.1:8080/v1||0|0|0\n");
  fprintf(fp, "negcost|m|http://127.0.0.1:8080/v1||-1.0|0|0\n");
  fprintf(fp, "nancost|m|http://127.0.0.1:8080/v1||nan|0|0\n");
  fprintf(fp, "badcost|m|http://127.0.0.1:8080/v1||0.1|bad|0\n");
  fprintf(fp, "oversize|");
  for (int i = 0; i < 1100; i++) {
    fputc('x', fp);
  }
  fputc('\n', fp);
  fprintf(fp, "good|g-|http://127.0.0.1:8123/v1|key1|0.25|0.75|1\n");
  fclose(fp);

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  CHECK(nflow_config_load_file(&cfg, path) == NFLOW_OK);
  CHECK(cfg.provider_count == 1);
  CHECK(strcmp(cfg.providers[0].name, "good") == 0);
  CHECK(cfg.providers[0].cost_per_1k_prompt > 0.24 && cfg.providers[0].cost_per_1k_prompt < 0.26);

  /* Save rejects invalid pipe/newline metadata without clobbering existing file. */
  nflow_config_t bad_cfg = cfg;
  snprintf(bad_cfg.providers[0].api_key, sizeof(bad_cfg.providers[0].api_key), "a|b");
  CHECK(nflow_config_save_file(&bad_cfg, path) == NFLOW_ERR_INVALID);
  bad_cfg = cfg;
  bad_cfg.providers[0].cost_per_1k_prompt = -0.5;
  CHECK(nflow_config_save_file(&bad_cfg, path) == NFLOW_ERR_INVALID);
  bad_cfg = cfg;
  bad_cfg.providers[0].cost_per_1k_completion = 1000001.0;
  CHECK(nflow_config_save_file(&bad_cfg, path) == NFLOW_ERR_INVALID);
  CHECK(nflow_config_save_file(&cfg, "/tmp/nonexistent_nflow_dir_guard/providers.conf") == NFLOW_ERR_IO);

  /* Original file must still be intact after failed save attempts. */
  nflow_config_t reload;
  nflow_config_init_default(&reload);
  CHECK(nflow_config_load_file(&reload, path) == NFLOW_OK);
  CHECK(reload.provider_count == 1 && strcmp(reload.providers[0].name, "good") == 0);
  remove(path);
}

typedef struct {
  int fd;
  uint16_t port;
  int hits;
  char last_body[1024];
} mock_vec_capture_t;

static void *mock_nbase_vectors_capture_thread(void *raw) {
  mock_vec_capture_t *m = (mock_vec_capture_t *)raw;
  int cfd = accept(m->fd, NULL, NULL);
  if (cfd >= 0) {
    char method[16], path[128], *body = NULL;
    size_t blen = 0;
    if (nflow_http_read_request(cfd, method, sizeof(method), path, sizeof(path), &body, &blen)) {
      if (strcmp(path, "/api/vectors") == 0 && body) {
        m->hits++;
        snprintf(m->last_body, sizeof(m->last_body), "%s", body);
      }
      const char *ok_resp = "{\"ok\":true}";
      nflow_http_send_response(cfd, 200, "OK", "application/json", NULL, ok_resp, strlen(ok_resp));
    }
    free(body);
    close(cfd);
  }
  return NULL;
}

static void test_cache_hardening(void) {
  /* 1. NULL guards on exact cache functions must not dereference NULL. */
  nflow_cache_init(NULL, 4, 60);
  nflow_cache_clear(NULL);
  nflow_cache_destroy(NULL);
  CHECK(nflow_cache_count(NULL) == 0);
  char *out = (char *)(uintptr_t)0x1;
  size_t olen = 99;
  CHECK(!nflow_cache_get_exact(NULL, 1ULL, "m1", 0, &out, &olen));
  CHECK(out == NULL && olen == 0);

  nflow_cache_t c;
  nflow_cache_init(&c, 2, 10);
  CHECK(!nflow_cache_get_exact(&c, 1ULL, "m1", 0, NULL, &olen));
  CHECK(!nflow_cache_get_exact(&c, 1ULL, "m1", 0, &out, NULL));
  /* Exact cache TTL must saturate at INT64_MAX instead of signed overflow. */
  const int64_t near_max = INT64_MAX - 500;
  nflow_cache_put_exact(&c, 77ULL, "m-ttl", "cached", 6, near_max);
  CHECK(c.entries[0].expires_ms == INT64_MAX);
  CHECK(nflow_cache_get_exact(&c, 77ULL, "m-ttl", near_max, &out, &olen));
  CHECK(olen == 6 && out && strcmp(out, "cached") == 0);
  free(out);
  out = NULL;
  nflow_cache_destroy(&c);

  /* NULL guards on tracer lifecycle/stats functions. */
  nflow_tracer_init(NULL, NULL);
  nflow_tracer_destroy(NULL);
  nflow_stats_t st_null;
  nflow_tracer_get_stats(NULL, 0, &st_null);
  CHECK(st_null.total_requests == 0);
  nflow_tracer_get_stats(NULL, 0, NULL);

  /* 2. Non-finite embedding floats must be rejected before issuing HTTP calls. */
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.enable_semantic_cache = true;
  snprintf(cfg.nbase_host, sizeof(cfg.nbase_host), "127.0.0.1");
  cfg.nbase_port = 1;
  float bad_vec[2] = {1.0f, NAN};
  CHECK(!nflow_cache_semantic_get(&cfg, bad_vec, 2, "m1", &out, &olen));
  CHECK(out == NULL && olen == 0);
  float inf_vec[2] = {INFINITY, 0.5f};
  nflow_cache_semantic_put(&cfg, 1ULL, inf_vec, 2, "m1", "hi", "ok");

  /* 3. Semantic cache put escapes model quotes and control bytes (\u00xx) cleanly. */
  uint16_t cap_port = 0;
  mock_vec_capture_t cap = {bind_ephemeral(&cap_port), cap_port, 0, {0}};
  nflow_thread_t ct;
  CHECK(nflow_thread_create(&ct, mock_nbase_vectors_capture_thread, &cap) == 0);
  cfg.nbase_port = cap_port;
  float good_vec[2] = {0.25f, 0.75f};
  char ctrl_resp[32] = "a\x01\x02\"b";
  nflow_cache_semantic_put(&cfg, 42ULL, good_vec, 2, "mod\"el\\1", "pr\"omp", ctrl_resp);
  nflow_thread_join(ct);
  close(cap.fd);

  CHECK(cap.hits == 1);
  CHECK(strstr(cap.last_body, "\"model\":\"mod\\\"el\\\\1\"") != NULL);
  CHECK(strstr(cap.last_body, "\"response\":\"a\\u0001\\u0002\\\"b\"") != NULL);
}

typedef struct {
  int fd;
  uint16_t port;
  int hits;
  int max_accepts;
  int status_code;
} mock_sse_multi_t;

static void *mock_sse_multi_thread(void *raw) {
  mock_sse_multi_t *m = (mock_sse_multi_t *)raw;
  for (int i = 0; i < m->max_accepts; i++) {
    int cfd = accept(m->fd, NULL, NULL);
    if (cfd < 0) break;
    char method[16], path[128], *body = NULL;
    size_t blen = 0;
    if (nflow_http_read_request(cfd, method, sizeof(method), path, sizeof(path), &body, &blen)) {
      m->hits++;
      if (m->status_code >= 500) {
        const char *err = "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 5\r\nConnection: close\r\n\r\nerror";
        (void)send(cfd, err, strlen(err), 0);
      } else {
        const char *sse =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/event-stream\r\n"
            "Connection: close\r\n\r\n"
            "data: {\"choices\":[{\"delta\":{\"content\":\"failover-ok\"}}]}\n\n"
            "data: [DONE]\n\n";
        (void)send(cfd, sse, strlen(sse), 0);
      }
    }
    free(body);
    close(cfd);
  }
  return NULL;
}

static void test_sse_stream_failover_and_circuit_breaker(void) {
  uint16_t bad_port = 0, good_port = 0;
  mock_sse_multi_t bad_m = {bind_ephemeral(&bad_port), bad_port, 0, 2, 503};
  mock_sse_multi_t good_m = {bind_ephemeral(&good_port), good_port, 0, 3, 200};
  nflow_thread_t bt, gt_up;
  CHECK(nflow_thread_create(&bt, mock_sse_multi_thread, &bad_m) == 0);
  CHECK(nflow_thread_create(&gt_up, mock_sse_multi_thread, &good_m) == 0);

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  cfg.listen_port = 18815;
  cfg.cb_cooldown_sec = 60;
  snprintf(cfg.providers[0].name, sizeof(cfg.providers[0].name), "primary-sse-bad");
  cfg.providers[0].port = bad_port;

  nflow_provider_t sec;
  memset(&sec, 0, sizeof(sec));
  snprintf(sec.name, sizeof(sec.name), "backup-sse");
  snprintf(sec.host, sizeof(sec.host), "127.0.0.1");
  sec.port = good_port;
  snprintf(sec.base_path, sizeof(sec.base_path), "/v1");
  CHECK(nflow_config_add_provider(&cfg, &sec) == NFLOW_OK);

  nflow_gateway_t *gw = NULL;
  CHECK(nflow_gateway_create(&cfg, &gw) == NFLOW_OK);
  gw_thread_ctx_t gctx = {gw};
  nflow_thread_t gt;
  CHECK(nflow_thread_create(&gt, gw_thread, &gctx) == 0);
  struct timespec nap = {0, 50000000L};
  nanosleep(&nap, NULL);

  const char *req =
      "{\"model\":\"qwen3:8b\",\"stream\":true,\"messages\":[{\"role\":\"user\",\"content\":\"stream\"}]}";
  /* Requests 1 & 2: primary returns 503 pre-headers -> transparent failover to backup-sse; trips circuit after 2 errs */
  for (int i = 0; i < 2; i++) {
    nflow_http_response_t r;
    CHECK(nflow_http_request(
              "127.0.0.1", 18815, "POST", "/v1/chat/completions", NULL, NULL, "application/json", req, strlen(req), 2000, &r) == NFLOW_OK);
    CHECK(r.status_code == 200);
    CHECK(strstr(r.body, "failover-ok") != NULL);
    nflow_http_response_free(&r);
  }

  /* Verify /api/providers reports circuit_open:true for primary-sse-bad and backup-sse traces recorded */
  nflow_http_response_t rp;
  CHECK(nflow_http_request("127.0.0.1", 18815, "GET", "/api/providers", NULL, NULL, "application/json", NULL, 0, 2000, &rp) == NFLOW_OK);
  CHECK(rp.status_code == 200);
  CHECK(strstr(rp.body, "\"circuit_open\":true") != NULL);
  nflow_http_response_free(&rp);

  /* Request 3: circuit breaker is open -> gateway skips primary directly without touching bad_port */
  nflow_http_response_t r3;
  CHECK(nflow_http_request(
            "127.0.0.1", 18815, "POST", "/v1/chat/completions", NULL, NULL, "application/json", req, strlen(req), 2000, &r3) == NFLOW_OK);
  CHECK(r3.status_code == 200);
  CHECK(strstr(r3.body, "failover-ok") != NULL);
  nflow_http_response_free(&r3);

  nflow_http_response_t rt;
  CHECK(nflow_http_request("127.0.0.1", 18815, "GET", "/api/traces?limit=5", NULL, NULL, "application/json", NULL, 0, 2000, &rt) == NFLOW_OK);
  CHECK(rt.status_code == 200 && strstr(rt.body, "\"provider\":\"backup-sse\"") != NULL);
  nflow_http_response_free(&rt);

  nflow_gateway_stop(gw);
  nflow_thread_join(gt);
  nflow_gateway_destroy(gw);
  nflow_thread_join(bt);
  nflow_thread_join(gt_up);
  close(bad_m.fd);
  close(good_m.fd);
  CHECK(bad_m.hits == 2);
  CHECK(good_m.hits == 3);
}

typedef struct {
  const char *raw;
  size_t raw_len;
  uint16_t port;
  bool ready;
} raw_http_sender_t;

static void *raw_http_sender_thread(void *arg) {
  raw_http_sender_t *ctx = (raw_http_sender_t *)arg;
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return NULL;
  }
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(ctx->port);
  inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
  if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
    size_t sent = 0U;
    while (sent < ctx->raw_len) {
      ssize_t n = send(fd, ctx->raw + sent, ctx->raw_len - sent, 0);
      if (n <= 0) break;
      sent += (size_t)n;
    }
  }
  close(fd);
  return NULL;
}

static bool read_raw_http_req(
    const char *raw,
    size_t raw_len,
    char *method,
    size_t method_cap,
    char *path,
    size_t path_cap,
    char **out_body,
    size_t *out_len) {
  uint16_t port = 0;
  int sfd = bind_ephemeral(&port);
  if (sfd < 0) return false;
  raw_http_sender_t ctx = {raw, raw_len, port, true};
  nflow_thread_t t;
  if (nflow_thread_create(&t, raw_http_sender_thread, &ctx) != 0) {
    close(sfd);
    return false;
  }
  int cfd = accept(sfd, NULL, NULL);
  bool ok = false;
  if (cfd >= 0) {
    ok = nflow_http_read_request_ex(
        cfd, method, method_cap, path, path_cap, NULL, 0, out_body, out_len);
    close(cfd);
  }
  nflow_thread_join(t);
  close(sfd);
  return ok;
}

static void test_http_request_and_json_float_hardening(void) {
  char method[16], path[64];
  char *body = NULL;
  size_t blen = 0U;

  /* 1. Zero-capacity guards prevent size_t underflow in sscanf format width. */
  CHECK(!nflow_http_read_request_ex(0, method, 0, path, sizeof(path), NULL, 0, &body, &blen));
  CHECK(!nflow_http_read_request_ex(0, method, sizeof(method), path, 0, NULL, 0, &body, &blen));

  /* 2. Reject malformed, negative, overflowing, conflicting Content-Length, and truncated bodies. */
  const char *bad_reqs[] = {
      "POST /x HTTP/1.1\r\nContent-Length: -5\r\n\r\n",
      "POST /x HTTP/1.1\r\nContent-Length: 4abc\r\n\r\nping",
      "POST /x HTTP/1.1\r\nContent-Length: 99999999999999999999999999\r\n\r\n",
      "POST /x HTTP/1.1\r\nContent-Length: 4\r\nContent-Length: 8\r\n\r\npingpong",
      "POST /x HTTP/1.1\r\nContent-Length: 5, 5\r\n\r\nhello",
      "POST /x HTTP/1.1\r\nContent-Length: 10\r\n\r\nabc",
  };
  for (size_t i = 0; i < sizeof(bad_reqs) / sizeof(bad_reqs[0]); i++) {
    body = NULL;
    blen = 0U;
    CHECK(!read_raw_http_req(
        bad_reqs[i], strlen(bad_reqs[i]), method, sizeof(method), path, sizeof(path), &body, &blen));
    CHECK(body == NULL && blen == 0U);
  }

  /* 3. Accept identical duplicate Content-Length headers with exact body. */
  const char *dup_ok = "POST /ok HTTP/1.1\r\nContent-Length: 4\r\nContent-Length: 4\r\n\r\nping";
  body = NULL;
  blen = 0U;
  CHECK(read_raw_http_req(
      dup_ok, strlen(dup_ok), method, sizeof(method), path, sizeof(path), &body, &blen));
  CHECK(strcmp(method, "POST") == 0 && strcmp(path, "/ok") == 0);
  CHECK(blen == 4U && body != NULL && strcmp(body, "ping") == 0);
  free(body);

  /* 4. Reject non-JSON / non-finite / hex float tokens in nflow_json_get_float_array(). */
  float vec[4] = {0};
  CHECK(nflow_json_get_float_array("{\"e\":[NaN,1.0]}", "e", vec, 4) == 0U);
  CHECK(nflow_json_get_float_array("{\"e\":[Infinity,1.0]}", "e", vec, 4) == 0U);
  CHECK(nflow_json_get_float_array("{\"e\":[-Infinity]}", "e", vec, 4) == 0U);
  CHECK(nflow_json_get_float_array("{\"e\":[0x1p4,1.0]}", "e", vec, 4) == 0U);
  CHECK(nflow_json_get_float_array("{\"e\":[+1.5]}", "e", vec, 4) == 0U);
  CHECK(nflow_json_get_float_array("{\"e\":[1.25,2.5x]}", "e", vec, 4) == 1U);
  CHECK(vec[0] == 1.25f);
  CHECK(nflow_json_get_float_array("{\"e\":[0.5,-1.25,1e2]}", "e", vec, 4) == 3U);
  CHECK(vec[0] == 0.5f && vec[1] == -1.25f && vec[2] == 100.0f);

  /* 5. Uninitialized nflow_http_response_t must be safe to free after NFLOW_ERR_INVALID. */
  nflow_http_response_t bad_res;
  memset(&bad_res, 0xAA, sizeof(bad_res));
  CHECK(nflow_http_request(
            "127.0.0.1\r\nX-Inject: 1", 8080, "GET", "/", NULL, NULL, "application/json", NULL, 0, 100, &bad_res) ==
        NFLOW_ERR_INVALID);
  CHECK(bad_res.body == NULL && bad_res.body_len == 0U && bad_res.status_code == 0);
  nflow_http_response_free(&bad_res);
  CHECK(nflow_http_request("127.0.0.1", 8080, "GET", "/", NULL, NULL, "application/json", NULL, 0, 100, NULL) ==
        NFLOW_ERR_INVALID);

  /* 6. Storage nbase helpers must not crash/free garbage when nbase_api_key/host triggers NFLOW_ERR_INVALID. */
  nflow_config_t bad_cfg;
  nflow_config_init_default(&bad_cfg);
  bad_cfg.enable_semantic_cache = true;
  snprintf(bad_cfg.nbase_host, sizeof(bad_cfg.nbase_host), "127.0.0.1");
  bad_cfg.nbase_port = 1307;
  snprintf(bad_cfg.nbase_api_key, sizeof(bad_cfg.nbase_api_key), "tok\r\nInject: 1");
  nflow_trace_t tr;
  memset(&tr, 0, sizeof(tr));
  snprintf(tr.endpoint, sizeof(tr.endpoint), "/v1/chat/completions");
  nflow_storage_save_trace_nbase(&bad_cfg, 1ULL, &tr);
  char *sjson = NULL;
  size_t slen = 0U;
  CHECK(nflow_storage_search_traces_nbase(&bad_cfg, "hello", 5U, &sjson, &slen) == NFLOW_ERR_UPSTREAM);
  CHECK(sjson == NULL && slen == 0U);
}
