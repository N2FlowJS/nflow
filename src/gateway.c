#include "nflow.h"
#include "cache.h"
#include "dashboard.h"
#include "eval.h"
#include "http.h"
#include "json.h"
#include "nflow_updater.h"
#include "redact.h"
#include "storage.h"
#include "trace.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define nflow_close_sock(s) closesocket(s)
#define nflow_shutdown_sock(s) shutdown(s, SD_BOTH)
typedef int nflow_socklen_t;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#define nflow_close_sock(s) close(s)
#define nflow_shutdown_sock(s) shutdown(s, SHUT_RDWR)
typedef socklen_t nflow_socklen_t;
#endif
#include <errno.h>
#include <math.h>
#include "compat_thread.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NFLOW_MAX_EMBED_DIM 2048
#define NFLOW_POOL_WORKERS 8
#define NFLOW_POOL_QUEUE 128

struct nflow_gateway {
  nflow_config_t cfg;
  nflow_mutex_t cfg_mu;
  nflow_cache_t cache;
  nflow_tracer_t tracer;
  nflow_prompt_store_t prompts;
  nflow_storage_t *storage;
  atomic_bool running;
  int listen_fd;
  int64_t started_ms;
  atomic_uint_fast64_t next_req_id;
  nflow_mutex_t rl_mu;
  int64_t rl_window_sec;
  uint32_t rl_count;
  int64_t spend_day_utc;
  double daily_spend_usd;
  /* Bounded worker thread pool */
  nflow_thread_t workers[NFLOW_POOL_WORKERS];
  int q_fds[NFLOW_POOL_QUEUE];
  size_t q_head;
  size_t q_tail;
  size_t q_count;
  nflow_mutex_t q_mu;
  nflow_cond_t q_not_empty;
  bool pool_stop;
  bool pool_started;
};

nflow_status_t nflow_gateway_create(const nflow_config_t *cfg, nflow_gateway_t **out_gw) {
  if (!cfg || !out_gw) {
    return NFLOW_ERR_INVALID;
  }
  nflow_gateway_t *gw = (nflow_gateway_t *)calloc(1, sizeof(*gw));
  if (!gw) {
    return NFLOW_ERR_NOMEM;
  }
  gw->cfg = *cfg;
  nflow_mutex_init(&gw->cfg_mu);
  nflow_mutex_init(&gw->rl_mu);
  nflow_mutex_init(&gw->q_mu);
  nflow_cond_init(&gw->q_not_empty);
  nflow_cache_init(&gw->cache, cfg->cache_max_entries, cfg->cache_ttl_sec);
  nflow_tracer_init(&gw->tracer, cfg->trace_log_path);
  nflow_prompts_init(&gw->prompts);
  if (cfg->prompts_file[0] != '\0') {
    (void)nflow_prompts_load_file(&gw->prompts, cfg->prompts_file);
  }
  if (cfg->storage_db_path[0] != '\0') {
    (void)nflow_storage_open(cfg->storage_db_path, &gw->storage);
  }
  atomic_init(&gw->running, false);
  atomic_init(&gw->next_req_id, 1);
  gw->listen_fd = -1;
  gw->started_ms = nflow_now_ms();
  *out_gw = gw;
  return NFLOW_OK;
}

void nflow_gateway_destroy(nflow_gateway_t *gw) {
  if (!gw) {
    return;
  }
  nflow_gateway_stop(gw);
  if (gw->pool_started) {
    nflow_mutex_lock(&gw->q_mu);
    gw->pool_stop = true;
    nflow_cond_broadcast(&gw->q_not_empty);
    nflow_mutex_unlock(&gw->q_mu);
    for (size_t i = 0; i < NFLOW_POOL_WORKERS; i++) {
      nflow_thread_join(gw->workers[i]);
    }
    gw->pool_started = false;
  }
  nflow_cache_destroy(&gw->cache);
  nflow_tracer_destroy(&gw->tracer);
  nflow_prompts_destroy(&gw->prompts);
  nflow_storage_close(gw->storage);
  nflow_cond_destroy(&gw->q_not_empty);
  nflow_mutex_destroy(&gw->q_mu);
  nflow_mutex_destroy(&gw->rl_mu);
  nflow_mutex_destroy(&gw->cfg_mu);
  free(gw);
}

void nflow_gateway_stop(nflow_gateway_t *gw) {
  if (!gw) {
    return;
  }
  atomic_store(&gw->running, false);
  if (gw->listen_fd >= 0) {
    nflow_shutdown_sock(gw->listen_fd);
    nflow_close_sock(gw->listen_fd);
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

static void mask_api_key(const char *key, char *out, size_t out_cap) {
  if (!key || key[0] == '\0') {
    out[0] = '\0';
    return;
  }
  size_t len = strlen(key);
  if (len <= 6) {
    snprintf(out, out_cap, "***");
    return;
  }
  snprintf(out, out_cap, "%.3s***%.3s", key, key + len - 3);
}

static void query_param(const char *path, const char *key, char *out, size_t out_cap) {
  out[0] = '\0';
  const char *q = strchr(path, '?');
  if (!q) {
    return;
  }
  q++;
  size_t klen = strlen(key);
  while (*q != '\0') {
    const char *amp = strchr(q, '&');
    size_t plen = amp ? (size_t)(amp - q) : strlen(q);
    if (plen > klen + 1 && strncmp(q, key, klen) == 0 && q[klen] == '=') {
      size_t vlen = plen - klen - 1;
      const char *val = q + klen + 1;
      if (!nflow_url_decode_component(val, vlen, out, out_cap, true)) {
        if (vlen >= out_cap) {
          vlen = out_cap - 1;
        }
        memcpy(out, val, vlen);
        out[vlen] = '\0';
      }
      return;
    }
    if (!amp) {
      break;
    }
    q = amp + 1;
  }
}

static void strip_query(const char *path, char *out, size_t out_cap) {
  const char *q = strchr(path, '?');
  size_t len = q ? (size_t)(q - path) : strlen(path);
  if (len >= out_cap) {
    len = out_cap - 1;
  }
  memcpy(out, path, len);
  out[len] = '\0';
}

static size_t auto_embed_text(
    const nflow_config_t *cfg,
    const nflow_provider_t *prov,
    const char *text,
    float *out_vec,
    size_t max_dim) {
  if (!cfg || !prov || !text || text[0] == '\0' || !out_vec || max_dim == 0) {
    return 0;
  }
  char esc[1024];
  nflow_json_escape(text, esc, sizeof(esc));
  char req[1280];
  int rlen = snprintf(
      req, sizeof(req), "{\"model\":\"%s\",\"input\":\"%s\"}", cfg->embed_model, esc);
  if (rlen <= 0) {
    return 0;
  }
  char up_path[192];
  build_upstream_path(prov, "/embeddings", up_path, sizeof(up_path));
  nflow_http_response_t res;
  nflow_status_t st = nflow_http_request(
      prov->host, prov->port, "POST", up_path, prov->api_key, NULL, "application/json", req, (size_t)rlen, 5000, &res);
  size_t dim = 0;
  if (st == NFLOW_OK && res.status_code == 200 && res.body) {
    dim = nflow_json_get_float_array(res.body, "embedding", out_vec, max_dim);
  }
  nflow_http_response_free(&res);
  return dim;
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

static void bump_provider_stat(nflow_gateway_t *gw, const char *name, bool is_err, uint32_t cb_cooldown_sec) {
  int64_t now = nflow_now_ms();
  nflow_mutex_lock(&gw->cfg_mu);
  for (size_t i = 0; i < gw->cfg.provider_count; i++) {
    nflow_provider_t *p = &gw->cfg.providers[i];
    if (strcmp(p->name, name) == 0) {
      p->req_count++;
      if (is_err) {
        p->err_count++;
        p->consec_errors++;
        if (p->consec_errors >= 2 && cb_cooldown_sec > 0) {
          p->open_until_ms = now + (int64_t)cb_cooldown_sec * 1000LL;
        }
      } else {
        p->consec_errors = 0;
        p->open_until_ms = 0;
      }
      break;
    }
  }
  nflow_mutex_unlock(&gw->cfg_mu);
}

static const nflow_provider_t *select_failover_candidate(
    const nflow_config_t *cfg,
    const nflow_provider_t *primary,
    size_t attempt,
    int64_t now_cb) {
  if (!cfg || !primary || attempt >= cfg->provider_count) {
    return NULL;
  }
  const nflow_provider_t *cand = (attempt == 0) ? primary : &cfg->providers[attempt - 1];
  if (attempt > 0 && cand == primary) {
    cand = &cfg->providers[cfg->provider_count - 1];
    if (cand == primary) {
      return NULL;
    }
  }
  if (cfg->provider_count > 1 && cand->open_until_ms > now_cb && attempt + 1 < cfg->provider_count) {
    return NULL;
  }
  return cand;
}

static bool allow_rate_limit(nflow_gateway_t *gw, uint32_t rps) {
  if (rps == 0) {
    return true;
  }
  int64_t sec = nflow_now_ms() / 1000LL;
  bool ok = true;
  nflow_mutex_lock(&gw->rl_mu);
  if (sec != gw->rl_window_sec) {
    gw->rl_window_sec = sec;
    gw->rl_count = 0;
  }
  if (gw->rl_count >= rps) {
    ok = false;
  } else {
    gw->rl_count++;
  }
  nflow_mutex_unlock(&gw->rl_mu);
  return ok;
}

static void handle_proxy_chat(
    nflow_gateway_t *gw,
    int client_fd,
    const char *endpoint,
    const char *body,
    size_t body_len) {
  int64_t t0 = nflow_now_ms();
  char model[96] = "default";
  (void)nflow_json_get_string(body, "model", model, sizeof(model));

  bool req_cache = true;
  (void)nflow_json_get_bool(body, "cache", &req_cache);
  bool req_stream = false;
  (void)nflow_json_get_bool(body, "stream", &req_stream);
  bool req_memory = false;
  (void)nflow_json_get_bool(body, "memory_agent", &req_memory);
  int memory_hits = 0;
  if (req_stream) {
    req_cache = false;
  }
  bool is_chat = strcmp(endpoint, "/v1/chat/completions") == 0;

  nflow_config_t cfg_snap;
  nflow_mutex_lock(&gw->cfg_mu);
  cfg_snap = gw->cfg;
  nflow_mutex_unlock(&gw->cfg_mu);

  const nflow_provider_t *primary = nflow_config_match_provider(&cfg_snap, model);

  nflow_trace_t tr;
  memset(&tr, 0, sizeof(tr));
  tr.timestamp_ms = t0;
  snprintf(tr.endpoint, sizeof(tr.endpoint), "%s", endpoint);
  snprintf(tr.model, sizeof(tr.model), "%s", model);
  snprintf(tr.provider, sizeof(tr.provider), "%s", primary ? primary->name : "none");
  (void)nflow_json_extract_last_content(body, tr.prompt_preview, sizeof(tr.prompt_preview));
  if (cfg_snap.enable_pii_redact && tr.prompt_preview[0] != '\0') {
    char redacted[sizeof(tr.prompt_preview)];
    nflow_redact_pii(tr.prompt_preview, redacted, sizeof(redacted));
    snprintf(tr.prompt_preview, sizeof(tr.prompt_preview), "%s", redacted);
  }

  /* Budget guardrail: reject paid requests with 402 when daily cap is reached. */
  if (cfg_snap.daily_budget_usd > 0.0 && primary &&
      (primary->cost_per_1k_prompt > 0.0 || primary->cost_per_1k_completion > 0.0)) {
    int64_t day = nflow_now_ms() / 86400000LL;
    bool over = false;
    nflow_mutex_lock(&gw->rl_mu);
    if (day != gw->spend_day_utc) {
      gw->spend_day_utc = day;
      gw->daily_spend_usd = 0.0;
    }
    if (gw->daily_spend_usd >= cfg_snap.daily_budget_usd) {
      over = true;
    }
    nflow_mutex_unlock(&gw->rl_mu);
    if (over) {
      const char *berr = "{\"error\":{\"message\":\"daily budget exceeded\"}}";
      tr.http_status = 402;
      tr.latency_ms = (double)(nflow_now_ms() - t0);
      nflow_tracer_record(&gw->tracer, &tr);
      nflow_storage_save_trace(gw->storage, &tr);
      nflow_http_send_response(client_fd, 402, "Payment Required", "application/json", NULL, berr, strlen(berr));
      return;
    }
  }

  if (!primary) {
    const char *err = "{\"error\":{\"message\":\"No upstream provider configured\"}}";
    tr.http_status = 502;
    tr.latency_ms = (double)(nflow_now_ms() - t0);
    nflow_tracer_record(&gw->tracer, &tr);
    nflow_http_send_response(client_fd, 502, "Bad Gateway", "application/json", NULL, err, strlen(err));
    return;
  }

  /* SSE streaming pass-through: honor circuit breakers and failover before headers are written. */
  if (req_stream && is_chat) {
    int64_t now_cb = nflow_now_ms();
    int timeout_ms = cfg_snap.upstream_timeout_ms > 0 ? (int)cfg_snap.upstream_timeout_ms : 30000;
    const nflow_provider_t *used = primary;
    nflow_status_t sst = NFLOW_ERR_UPSTREAM;
    int scode = 0;

    for (size_t attempt = 0; attempt < cfg_snap.provider_count; attempt++) {
      const nflow_provider_t *cand =
          select_failover_candidate(&cfg_snap, primary, attempt, now_cb);
      if (!cand) {
        continue;
      }
      char up_path[192];
      if (!build_upstream_path(cand, "/chat/completions", up_path, sizeof(up_path))) {
        continue;
      }
      uint64_t srid = atomic_fetch_add(&gw->next_req_id, 1);
      char extra_s[224];
      int elen = snprintf(
          extra_s,
          sizeof(extra_s),
          "X-NFlow-Cache: BYPASS\r\nX-NFlow-Provider: %s\r\nX-Request-Id: req-%llu\r\n",
          cand->name,
          (unsigned long long)srid);
      if (elen <= 0 || (size_t)elen >= sizeof(extra_s)) {
        extra_s[0] = '\0';
      }
      scode = 0;
      sst = nflow_http_stream_proxy(
          client_fd,
          cand->host,
          cand->port,
          cand->use_tls,
          "POST",
          up_path,
          cand->api_key,
          body,
          body_len,
          timeout_ms,
          extra_s,
          &scode);
      used = cand;
      bool failed = (sst != NFLOW_OK || scode >= 500 || scode == 0);
      bump_provider_stat(gw, cand->name, failed, cfg_snap.cb_cooldown_sec);
      if (sst == NFLOW_OK) {
        break;
      }
    }

    snprintf(tr.provider, sizeof(tr.provider), "%s", used->name);
    tr.cache_status = NFLOW_CACHE_BYPASS;
    tr.http_status = (sst == NFLOW_OK) ? scode : (scode >= 500 ? scode : 502);
    tr.latency_ms = (double)(nflow_now_ms() - t0);
    nflow_tracer_record(&gw->tracer, &tr);
    nflow_storage_save_trace(gw->storage, &tr);
    if (sst != NFLOW_OK) {
      const char *err = "{\"error\":{\"message\":\"All upstream stream providers unreachable\"}}";
      nflow_http_send_response(
          client_fd,
          tr.http_status,
          tr.http_status == 502 ? "Bad Gateway" : "Upstream",
          "application/json",
          NULL,
          err,
          strlen(err));
    }
    return;
  }

  /* Tier 1: exact hash cache */
  uint64_t key_hash = nflow_cache_hash_request(model, body, body_len);
  if (req_cache && cfg_snap.enable_exact_cache) {
    char *cached = NULL;
    size_t clen = 0;
    if (nflow_cache_get_exact(&gw->cache, key_hash, model, t0, &cached, &clen)) {
      tr.cache_status = NFLOW_CACHE_HIT_EXACT;
      tr.http_status = 200;
      tr.latency_ms = (double)(nflow_now_ms() - t0);
      nflow_tracer_record(&gw->tracer, &tr);
      nflow_http_send_response(
          client_fd, 200, "OK", "application/json", "X-NFlow-Cache: HIT-EXACT\r\n", cached, clen);
      free(cached);
      return;
    }
  }

  /* Tier 2: semantic cache via nbase (only for chat completions) */
  float *embed_vec = NULL;
  size_t embed_dim = 0;
  if (req_cache && is_chat && cfg_snap.enable_semantic_cache && tr.prompt_preview[0] != '\0') {
    embed_vec = (float *)malloc(sizeof(float) * NFLOW_MAX_EMBED_DIM);
    if (embed_vec) {
      embed_dim = auto_embed_text(&cfg_snap, primary, tr.prompt_preview, embed_vec, NFLOW_MAX_EMBED_DIM);
      if (embed_dim > 0) {
        char *sem_body = NULL;
        size_t sem_len = 0;
        if (nflow_cache_semantic_get(&cfg_snap, embed_vec, embed_dim, model, &sem_body, &sem_len)) {
          free(embed_vec);
          tr.cache_status = NFLOW_CACHE_HIT_SEMANTIC;
          tr.http_status = 200;
          tr.latency_ms = (double)(nflow_now_ms() - t0);
          nflow_tracer_record(&gw->tracer, &tr);
          nflow_http_send_response(
              client_fd,
              200,
              "OK",
              "application/json",
              "X-NFlow-Cache: HIT-SEMANTIC\r\n",
              sem_body,
              sem_len);
          free(sem_body);
          return;
        }
      }
    }
  }

  /* Forward to primary provider, skipping open circuit breakers when alternatives exist. */
  const char *suffix = is_chat ? "/chat/completions"
                               : (strcmp(endpoint, "/v1/completions") == 0 ? "/completions" : "/embeddings");
  nflow_http_response_t res;
  memset(&res, 0, sizeof(res));
  const nflow_provider_t *used = primary;
  nflow_status_t st = NFLOW_ERR_UPSTREAM;
  int64_t now_cb = nflow_now_ms();
  int timeout_ms = cfg_snap.upstream_timeout_ms > 0 ? (int)cfg_snap.upstream_timeout_ms : 30000;

  for (size_t attempt = 0; attempt < cfg_snap.provider_count; attempt++) {
    const nflow_provider_t *cand =
        select_failover_candidate(&cfg_snap, primary, attempt, now_cb);
    if (!cand) {
      continue;
    }
    char up_path[192];
    if (!build_upstream_path(cand, suffix, up_path, sizeof(up_path))) {
      continue;
    }
    nflow_http_response_free(&res);
    st = nflow_http_request_ex(
        cand->host,
        cand->port,
        cand->use_tls,
        "POST",
        up_path,
        cand->api_key,
        NULL,
        "application/json",
        body,
        body_len,
        timeout_ms,
        &res);
    used = cand;
    bool failed = (st != NFLOW_OK || res.status_code >= 500 || res.status_code == 0);
    bump_provider_stat(gw, cand->name, failed, cfg_snap.cb_cooldown_sec);
    if (!failed) {
      break;
    }
  }

  snprintf(tr.provider, sizeof(tr.provider), "%s", used->name);
  tr.cache_status = req_cache ? NFLOW_CACHE_MISS : NFLOW_CACHE_BYPASS;
  tr.latency_ms = (double)(nflow_now_ms() - t0);

  if (st != NFLOW_OK) {
    free(embed_vec);
    const char *err = "{\"error\":{\"message\":\"All upstream providers unreachable\"}}";
    tr.http_status = 502;
    nflow_tracer_record(&gw->tracer, &tr);
    nflow_http_send_response(
        client_fd, 502, "Bad Gateway", "application/json", "X-NFlow-Cache: MISS\r\n", err, strlen(err));
    return;
  }

  tr.http_status = res.status_code;
  record_usage(res.body, used, &tr);

  if (req_cache && res.status_code == 200 && res.body && res.body_len > 0) {
    if (cfg_snap.enable_exact_cache) {
      nflow_cache_put_exact(&gw->cache, key_hash, model, res.body, res.body_len, nflow_now_ms());
    }
    if (cfg_snap.enable_semantic_cache && embed_vec && embed_dim > 0) {
      nflow_cache_semantic_put(
          &cfg_snap, key_hash, embed_vec, embed_dim, model, tr.prompt_preview, res.body);
    }
  }
  free(embed_vec);
  if (isfinite(tr.est_cost_usd) && tr.est_cost_usd > 0.0) {
    int64_t day = nflow_now_ms() / 86400000LL;
    nflow_mutex_lock(&gw->rl_mu);
    if (day != gw->spend_day_utc) {
      gw->spend_day_utc = day;
      gw->daily_spend_usd = 0.0;
    }
    gw->daily_spend_usd += tr.est_cost_usd;
    nflow_mutex_unlock(&gw->rl_mu);
  }
  nflow_tracer_record(&gw->tracer, &tr);
  nflow_storage_save_trace(gw->storage, &tr);
  if (cfg_snap.enable_semantic_cache) {
    uint64_t tid = atomic_fetch_add(&gw->next_req_id, 1);
    nflow_storage_save_trace_nbase(&cfg_snap, tid, &tr);
  }

  /* Optional Agent Memory pre-recall signal from nbase when memory_agent=true */
  if (req_memory && is_chat && tr.prompt_preview[0] != '\0' && cfg_snap.nbase_port > 0) {
    char esc_mq[512];
    nflow_json_escape(tr.prompt_preview, esc_mq, sizeof(esc_mq));
    char mreq[768];
    int mrlen = snprintf(
        mreq, sizeof(mreq),
        "{\"query\":\"%s\",\"k\":3,\"filters\":{\"kind\":\"agent_memory\"},\"include_meta\":true,\"include_text\":true}",
        esc_mq);
    nflow_http_response_t mres;
    if (nflow_http_request(
            cfg_snap.nbase_host[0] ? cfg_snap.nbase_host : "127.0.0.1",
            cfg_snap.nbase_port, "POST", "/api/search/text",
            NULL, NULL, "application/json", mreq, mrlen > 0 ? (size_t)mrlen : 0, 1500, &mres) == NFLOW_OK) {
      if (mres.status_code == 200 && mres.body) {
        const char *p = mres.body;
        while ((p = strstr(p, "\"id\":")) != NULL) {
          memory_hits++;
          p += 5;
        }
      }
      nflow_http_response_free(&mres);
    }
  }

  char extra[256];
  uint64_t rid = atomic_fetch_add(&gw->next_req_id, 1);
  snprintf(
      extra,
      sizeof(extra),
      "X-NFlow-Cache: %s\r\nX-NFlow-Provider: %s\r\nX-Request-Id: req-%llu\r\nX-NFlow-Memory-Hits: %d\r\n",
      nflow_cache_status_str(tr.cache_status),
      used->name,
      (unsigned long long)rid,
      memory_hits);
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
  nflow_mutex_lock(&gw->cfg_mu);
  bool sem_on = gw->cfg.enable_semantic_cache;
  double budget = gw->cfg.daily_budget_usd;
  bool pii_on = gw->cfg.enable_pii_redact;
  nflow_mutex_unlock(&gw->cfg_mu);
  int64_t today_utc = nflow_now_ms() / 86400000LL;
  nflow_mutex_lock(&gw->rl_mu);
  if (today_utc != gw->spend_day_utc) {
    gw->spend_day_utc = today_utc;
    gw->daily_spend_usd = 0.0;
  }
  double daily_spend = gw->daily_spend_usd;
  nflow_mutex_unlock(&gw->rl_mu);
  bool sql_on = nflow_storage_is_enabled(gw->storage);
  double hit_rate = s.total_requests > 0
                        ? (double)(s.cache_hits_exact + s.cache_hits_semantic) / (double)s.total_requests
                        : 0.0;
  int64_t uptime_sec = (nflow_now_ms() - gw->started_ms) / 1000LL;
  char buf[1536];
  int n = snprintf(
      buf,
      sizeof(buf),
      "{\"version\":\"%s\",\"uptime_sec\":%lld,\"total_requests\":%llu,\"cache_hits_exact\":%llu,"
      "\"cache_hits_semantic\":%llu,\"cache_misses\":%llu,\"cache_hit_rate\":%.4f,"
      "\"upstream_errors\":%llu,\"rate_limited\":%llu,"
      "\"total_prompt_tokens\":%llu,\"total_completion_tokens\":%llu,"
      "\"total_cost_usd\":%.6f,\"daily_spend_usd\":%.6f,\"daily_budget_usd\":%.6f,"
      "\"avg_latency_ms\":%.3f,\"min_latency_ms\":%.3f,\"max_latency_ms\":%.3f,\"p95_latency_ms\":%.3f,"
      "\"cache_entries\":%llu,\"trace_count\":%llu,\"semantic_cache_enabled\":%s,"
      "\"pii_redact_enabled\":%s,\"sqlite_enabled\":%s}",
      NFLOW_VERSION_STR,
      (long long)(uptime_sec > 0 ? uptime_sec : 0),
      (unsigned long long)s.total_requests,
      (unsigned long long)s.cache_hits_exact,
      (unsigned long long)s.cache_hits_semantic,
      (unsigned long long)s.cache_misses,
      hit_rate,
      (unsigned long long)s.upstream_errors,
      (unsigned long long)s.rate_limited,
      (unsigned long long)s.total_prompt_tokens,
      (unsigned long long)s.total_completion_tokens,
      s.total_cost_usd,
      daily_spend,
      budget,
      s.avg_latency_ms,
      s.min_latency_ms,
      s.max_latency_ms,
      s.p95_latency_ms,
      (unsigned long long)s.cache_entries,
      (unsigned long long)s.trace_count,
      sem_on ? "true" : "false",
      pii_on ? "true" : "false",
      sql_on ? "true" : "false");
  size_t blen = (n > 0) ? (((size_t)n >= sizeof(buf)) ? (sizeof(buf) - 1) : (size_t)n) : 0;
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, blen);
}

static void handle_config_get(nflow_gateway_t *gw, int fd) {
  nflow_mutex_lock(&gw->cfg_mu);
  nflow_config_t c = gw->cfg;
  nflow_mutex_unlock(&gw->cfg_mu);
  char esc_bind[256], esc_nbase[256], esc_embed[384];
  nflow_json_escape(c.bind_host, esc_bind, sizeof(esc_bind));
  nflow_json_escape(c.nbase_host, esc_nbase, sizeof(esc_nbase));
  nflow_json_escape(c.embed_model, esc_embed, sizeof(esc_embed));
  char buf[1536];
  int n = snprintf(
      buf,
      sizeof(buf),
      "{\"listen_port\":%u,\"bind_host\":\"%s\",\"nbase_host\":\"%s\",\"nbase_port\":%u,"
      "\"embed_model\":\"%s\",\"enable_exact_cache\":%s,\"enable_semantic_cache\":%s,"
      "\"semantic_threshold\":%.3f,\"cache_ttl_sec\":%u,\"cache_max_entries\":%u,"
      "\"rate_limit_rps\":%u,\"upstream_timeout_ms\":%u,\"daily_budget_usd\":%.4f}",
      (unsigned int)c.listen_port,
      esc_bind,
      esc_nbase,
      (unsigned int)c.nbase_port,
      esc_embed,
      c.enable_exact_cache ? "true" : "false",
      c.enable_semantic_cache ? "true" : "false",
      c.semantic_threshold,
      c.cache_ttl_sec,
      c.cache_max_entries,
      c.rate_limit_rps,
      c.upstream_timeout_ms,
      c.daily_budget_usd);
  size_t out_len = (n > 0 && (size_t)n < sizeof(buf)) ? (size_t)n : (sizeof(buf) - 1U);
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, out_len);
}

static void handle_config_post(nflow_gateway_t *gw, int fd, const char *body) {
  bool b = false;
  double d = 0.0;
  int64_t iv = 0;
  bool reset_rl = false;
  nflow_mutex_lock(&gw->cfg_mu);
  if (nflow_json_get_bool(body, "enable_exact_cache", &b)) {
    gw->cfg.enable_exact_cache = b;
  }
  if (nflow_json_get_bool(body, "enable_semantic_cache", &b)) {
    gw->cfg.enable_semantic_cache = b;
  }
  if (nflow_json_get_double(body, "semantic_threshold", &d) && isfinite(d) && d >= 0.0 && d <= 1.0) {
    gw->cfg.semantic_threshold = d;
  }
  if (nflow_json_get_i64(body, "cache_ttl_sec", &iv) && iv >= 0 && iv <= 315360000) {
    gw->cfg.cache_ttl_sec = (uint32_t)iv;
    nflow_mutex_lock(&gw->cache.mu);
    gw->cache.ttl_sec = (uint32_t)iv;
    nflow_mutex_unlock(&gw->cache.mu);
  }
  if (nflow_json_get_i64(body, "rate_limit_rps", &iv) && iv >= 0 && iv <= 1000000) {
    gw->cfg.rate_limit_rps = (uint32_t)iv;
    reset_rl = true;
  }
  if (nflow_json_get_i64(body, "upstream_timeout_ms", &iv) && iv >= 1 && iv <= 3600000) {
    gw->cfg.upstream_timeout_ms = (uint32_t)iv;
  }
  if (nflow_json_get_double(body, "daily_budget_usd", &d) && isfinite(d) && d >= 0.0 && d <= 1e9) {
    gw->cfg.daily_budget_usd = d;
  }
  char emb[64] = {0};
  if (nflow_json_get_string(body, "embed_model", emb, sizeof(emb)) && emb[0] != '\0') {
    snprintf(gw->cfg.embed_model, sizeof(gw->cfg.embed_model), "%s", emb);
  }
  nflow_mutex_unlock(&gw->cfg_mu);
  if (reset_rl) {
    nflow_mutex_lock(&gw->rl_mu);
    gw->rl_window_sec = 0;
    gw->rl_count = 0;
    nflow_mutex_unlock(&gw->rl_mu);
  }
  handle_config_get(gw, fd);
}

static void handle_providers_get(nflow_gateway_t *gw, int fd) {
  nflow_mutex_lock(&gw->cfg_mu);
  size_t count = gw->cfg.provider_count;
  nflow_provider_t snap[NFLOW_MAX_PROVIDERS];
  memcpy(snap, gw->cfg.providers, sizeof(nflow_provider_t) * count);
  nflow_mutex_unlock(&gw->cfg_mu);

  char buf[8192];
  size_t off = 0;
  int64_t now_ms = nflow_now_ms();
  nflow_buf_append(buf, sizeof(buf), &off, "{\"items\":[");
  for (size_t i = 0; i < count; i++) {
    char masked[64];
    mask_api_key(snap[i].api_key, masked, sizeof(masked));
    char esc_name[192], esc_pfx[192], esc_host[256], esc_bp[256], esc_mask[192];
    nflow_json_escape(snap[i].name, esc_name, sizeof(esc_name));
    nflow_json_escape(snap[i].model_prefix, esc_pfx, sizeof(esc_pfx));
    nflow_json_escape(snap[i].host, esc_host, sizeof(esc_host));
    nflow_json_escape(snap[i].base_path, esc_bp, sizeof(esc_bp));
    nflow_json_escape(masked, esc_mask, sizeof(esc_mask));
    bool cb_open = snap[i].open_until_ms > now_ms;
    nflow_buf_append(
        buf,
        sizeof(buf),
        &off,
        "%s{\"name\":\"%s\",\"model_prefix\":\"%s\",\"host\":\"%s\",\"port\":%u,"
        "\"base_path\":\"%s\",\"api_key_masked\":\"%s\",\"is_default\":%s,"
        "\"cost_per_1k_prompt\":%.6f,\"cost_per_1k_completion\":%.6f,"
        "\"req_count\":%llu,\"err_count\":%llu,\"circuit_open\":%s}",
        i > 0 ? "," : "",
        esc_name,
        esc_pfx,
        esc_host,
        (unsigned int)snap[i].port,
        esc_bp,
        esc_mask,
        snap[i].is_default ? "true" : "false",
        snap[i].cost_per_1k_prompt,
        snap[i].cost_per_1k_completion,
        (unsigned long long)snap[i].req_count,
        (unsigned long long)snap[i].err_count,
        cb_open ? "true" : "false");
  }
  nflow_buf_append(buf, sizeof(buf), &off, "]}");
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, off);
}

static bool provider_has_pipe_or_ctrl(const char *s) {
  if (!s) {
    return false;
  }
  for (size_t i = 0; s[i] != '\0'; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '|' || c < 0x20U || c == 0x7fU) {
      return true;
    }
  }
  return false;
}

static bool provider_is_blank(const char *s) {
  if (!s || s[0] == '\0') {
    return true;
  }
  for (size_t i = 0; s[i] != '\0'; i++) {
    if (s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n') {
      return false;
    }
  }
  return true;
}

static void handle_providers_post(nflow_gateway_t *gw, int fd, const char *body) {
  nflow_provider_t p;
  memset(&p, 0, sizeof(p));
  char url[256] = {0};
  (void)nflow_json_get_string(body, "name", p.name, sizeof(p.name));
  (void)nflow_json_get_string(body, "model_prefix", p.model_prefix, sizeof(p.model_prefix));
  (void)nflow_json_get_string(body, "url", url, sizeof(url));
  (void)nflow_json_get_string(body, "api_key", p.api_key, sizeof(p.api_key));

  if (provider_is_blank(p.name) ||
      !nflow_parse_http_url(url, p.host, sizeof(p.host), &p.port, p.base_path, sizeof(p.base_path))) {
    const char *err = "{\"error\":\"name and valid http url are required\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  if (p.base_path[0] == '\0') {
    snprintf(p.base_path, sizeof(p.base_path), "/v1");
  }
  if (provider_has_pipe_or_ctrl(p.name) || provider_has_pipe_or_ctrl(p.model_prefix) ||
      provider_has_pipe_or_ctrl(p.host) || provider_has_pipe_or_ctrl(p.base_path) ||
      provider_has_pipe_or_ctrl(p.api_key)) {
    const char *err = "{\"error\":\"provider fields cannot contain '|', newlines, or control characters\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  if (nflow_json_has_key(body, "cost_per_1k_prompt") &&
      (!nflow_json_get_double(body, "cost_per_1k_prompt", &p.cost_per_1k_prompt) ||
       !isfinite(p.cost_per_1k_prompt) || p.cost_per_1k_prompt < 0.0 || p.cost_per_1k_prompt > 1e6)) {
    const char *err = "{\"error\":\"cost_per_1k_prompt must be a finite number between 0 and 1000000\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  if (nflow_json_has_key(body, "cost_per_1k_completion") &&
      (!nflow_json_get_double(body, "cost_per_1k_completion", &p.cost_per_1k_completion) ||
       !isfinite(p.cost_per_1k_completion) || p.cost_per_1k_completion < 0.0 || p.cost_per_1k_completion > 1e6)) {
    const char *err = "{\"error\":\"cost_per_1k_completion must be a finite number between 0 and 1000000\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  if (nflow_json_has_key(body, "is_default") && !nflow_json_get_bool(body, "is_default", &p.is_default)) {
    const char *err = "{\"error\":\"is_default must be a boolean\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }

  p.use_tls = (strncmp(url, "https://", 8) == 0);
  bool duplicate = false;
  nflow_status_t st = NFLOW_OK;
  nflow_mutex_lock(&gw->cfg_mu);
  for (size_t i = 0; i < gw->cfg.provider_count; i++) {
    if (strcmp(gw->cfg.providers[i].name, p.name) == 0) {
      duplicate = true;
      break;
    }
  }
  if (!duplicate) {
    st = nflow_config_add_provider(&gw->cfg, &p);
    if (st == NFLOW_OK && gw->cfg.providers_file[0] != '\0') {
      (void)nflow_config_save_file(&gw->cfg, gw->cfg.providers_file);
    }
  }
  nflow_mutex_unlock(&gw->cfg_mu);
  if (duplicate) {
    const char *err = "{\"error\":\"provider name already exists\"}";
    nflow_http_send_response(fd, 409, "Conflict", "application/json", NULL, err, strlen(err));
    return;
  }
  if (st != NFLOW_OK) {
    const char *err = "{\"error\":\"provider limit reached\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  char esc_pname[192];
  nflow_json_escape(p.name, esc_pname, sizeof(esc_pname));
  char resp[256];
  int n = snprintf(resp, sizeof(resp), "{\"added\":true,\"name\":\"%s\"}", esc_pname);
  if (n < 0 || (size_t)n >= sizeof(resp)) n = (int)(sizeof(resp) - 1U);
  nflow_http_send_response(fd, 201, "Created", "application/json", NULL, resp, (size_t)n);
}

static void handle_v1_models(nflow_gateway_t *gw, int fd) {
  nflow_mutex_lock(&gw->cfg_mu);
  size_t count = gw->cfg.provider_count;
  nflow_provider_t snap[NFLOW_MAX_PROVIDERS];
  memcpy(snap, gw->cfg.providers, sizeof(nflow_provider_t) * count);
  nflow_mutex_unlock(&gw->cfg_mu);

  char buf[4096];
  size_t off = 0;
  nflow_buf_append(buf, sizeof(buf), &off, "{\"object\":\"list\",\"data\":[");
  for (size_t i = 0; i < count; i++) {
    const char *id = snap[i].model_prefix[0] != '\0' ? snap[i].model_prefix : snap[i].name;
    char esc_id[192], esc_owner[192];
    nflow_json_escape(id, esc_id, sizeof(esc_id));
    nflow_json_escape(snap[i].name, esc_owner, sizeof(esc_owner));
    nflow_buf_append(
        buf,
        sizeof(buf),
        &off,
        "%s{\"id\":\"%s*\",\"object\":\"model\",\"owned_by\":\"%s\"}",
        i > 0 ? "," : "",
        esc_id,
        esc_owner);
  }
  nflow_buf_append(buf, sizeof(buf), &off, "]}");
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, off);
}

static void append_trace_json(char *buf, size_t cap, size_t *off, const nflow_trace_t *t, bool prefix_comma, bool trailing_nl) {
  char esc_ep[256], esc_model[256], esc_prov[192], esc_prev[512];
  nflow_json_escape(t->endpoint, esc_ep, sizeof(esc_ep));
  nflow_json_escape(t->model, esc_model, sizeof(esc_model));
  nflow_json_escape(t->provider, esc_prov, sizeof(esc_prov));
  nflow_json_escape(t->prompt_preview, esc_prev, sizeof(esc_prev));
  nflow_buf_append(
      buf,
      cap,
      off,
      "%s{\"id\":%llu,\"ts\":%lld,\"endpoint\":\"%s\",\"model\":\"%s\",\"provider\":\"%s\","
      "\"cache\":\"%s\",\"status\":%d,\"latency_ms\":%.3f,\"prompt_tokens\":%u,"
      "\"completion_tokens\":%u,\"cost_usd\":%.6f,\"preview\":\"%s\"}%s",
      prefix_comma ? "," : "",
      (unsigned long long)t->id,
      (long long)t->timestamp_ms,
      esc_ep,
      esc_model,
      esc_prov,
      nflow_cache_status_str(t->cache_status),
      t->http_status,
      t->latency_ms,
      t->prompt_tokens,
      t->completion_tokens,
      t->est_cost_usd,
      esc_prev,
      trailing_nl ? "\n" : "");
}

static void handle_traces(nflow_gateway_t *gw, int fd, const char *raw_path) {
  char cache_f[32];
  char model_f[96];
  char limit_s[16];
  query_param(raw_path, "cache", cache_f, sizeof(cache_f));
  query_param(raw_path, "model", model_f, sizeof(model_f));
  query_param(raw_path, "limit", limit_s, sizeof(limit_s));
  size_t lim = 50;
  if (limit_s[0] != '\0') {
    int lv = atoi(limit_s);
    if (lv > 0 && lv <= 200) {
      lim = (size_t)lv;
    }
  }

  nflow_trace_t items[200];
  size_t n = nflow_tracer_recent_filtered(&gw->tracer, cache_f, model_f, items, lim);
  size_t cap = 65536;
  char *buf = (char *)malloc(cap);
  if (!buf) {
    nflow_http_send_response(fd, 500, "ERR", "application/json", NULL, "{}", 2);
    return;
  }
  size_t off = 0;
  nflow_buf_append(buf, cap, &off, "{\"items\":[");
  for (size_t i = 0; i < n; i++) {
    append_trace_json(buf, cap, &off, &items[i], i > 0, false);
  }
  nflow_buf_append(buf, cap, &off, "]}");
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, off);
  free(buf);
}

static int format_prompt_json(const nflow_prompt_t *p, char *buf, size_t cap) {
  char ename[384], esys[2048], eusr[2048];
  nflow_json_escape(p->name, ename, sizeof(ename));
  nflow_json_escape(p->system_prompt, esys, sizeof(esys));
  nflow_json_escape(p->user_template, eusr, sizeof(eusr));
  return snprintf(
      buf,
      cap,
      "{\"name\":\"%s\",\"version\":%u,\"system\":\"%s\",\"user_template\":\"%s\",\"created_at_ms\":%lld}",
      ename,
      p->version,
      esys,
      eusr,
      (long long)p->created_at_ms);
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
    char item_json[4608];
    int ilen = format_prompt_json(&items[i], item_json, sizeof(item_json));
    if (ilen > 0 && (size_t)ilen < sizeof(item_json)) {
      nflow_buf_append(buf, cap, &off, "%s%s", i > 0 ? "," : "", item_json);
    }
  }
  nflow_buf_append(buf, cap, &off, "]}");
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, off);
  free(buf);
}

static void handle_prompt_latest(nflow_gateway_t *gw, int fd, const char *name) {
  nflow_prompt_t p;
  if (!nflow_prompts_get_latest(&gw->prompts, name, &p)) {
    const char *nf = "{\"error\":\"prompt not found\"}";
    nflow_http_send_response(fd, 404, "Not Found", "application/json", NULL, nf, strlen(nf));
    return;
  }
  char buf[4608];
  int n = format_prompt_json(&p, buf, sizeof(buf));
  if (n < 0 || (size_t)n >= sizeof(buf)) n = (int)(sizeof(buf) - 1U);
  size_t blen = (n > 0) ? (((size_t)n >= sizeof(buf)) ? (sizeof(buf) - 1) : (size_t)n) : 0;
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, blen);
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
  nflow_mutex_lock(&gw->cfg_mu);
  char pf[256];
  snprintf(pf, sizeof(pf), "%s", gw->cfg.prompts_file);
  nflow_mutex_unlock(&gw->cfg_mu);
  if (pf[0] != '\0') {
    (void)nflow_prompts_save_file(&gw->prompts, pf);
  }
  char esc_out_name[384];
  nflow_json_escape(out.name, esc_out_name, sizeof(esc_out_name));
  char resp[512];
  int n = snprintf(resp, sizeof(resp), "{\"name\":\"%s\",\"version\":%u}", esc_out_name, out.version);
  if (n < 0 || (size_t)n >= sizeof(resp)) n = (int)(sizeof(resp) - 1U);
  nflow_http_send_response(fd, 201, "Created", "application/json", NULL, resp, (size_t)n);
}

static bool eval_input_blank(const char *s) {
  if (!s) return true;
  for (size_t i = 0; s[i] != '\0'; i++) {
    if (s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n') {
      return false;
    }
  }
  return true;
}

static const char *skip_json_ws(const char *p) {
  while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
    p++;
  }
  return p;
}

/* Locates the top-level array or top-level "cases":[...] array without matching inside strings. */
static const char *find_eval_batch_array(const char *body) {
  const char *cur = skip_json_ws(body);
  if (!cur || *cur == '\0') return NULL;
  if (*cur == '[') return cur;
  if (*cur != '{') return NULL;

  int obj_depth = 0;
  int arr_depth = 0;
  bool in_str = false;
  bool expect_key = false;
  while (*cur != '\0') {
    char ch = *cur;
    if (in_str) {
      if (ch == '\\' && cur[1] != '\0') {
        cur += 2;
        continue;
      }
      if (ch == '"') {
        in_str = false;
      }
      cur++;
      continue;
    }
    if (ch == '"') {
      if (obj_depth == 1 && arr_depth == 0 && expect_key) {
        const char *kstart = cur + 1;
        cur++;
        while (*cur != '\0') {
          if (*cur == '\\' && cur[1] != '\0') {
            cur += 2;
            continue;
          }
          if (*cur == '"') break;
          cur++;
        }
        if (*cur != '"') return NULL;
        size_t klen = (size_t)(cur - kstart);
        cur++;
        const char *after = skip_json_ws(cur);
        if (klen == 5U && memcmp(kstart, "cases", 5U) == 0 && *after == ':') {
          after = skip_json_ws(after + 1);
          return (*after == '[') ? after : NULL;
        }
        expect_key = false;
        continue;
      }
      in_str = true;
      cur++;
      continue;
    }
    if (ch == '{') {
      obj_depth++;
      if (obj_depth == 1 && arr_depth == 0) {
        expect_key = true;
      }
    } else if (ch == '}') {
      if (obj_depth > 0) obj_depth--;
      if (obj_depth == 0) break;
    } else if (ch == '[') {
      arr_depth++;
    } else if (ch == ']') {
      if (arr_depth > 0) arr_depth--;
    } else if (ch == ',' && obj_depth == 1 && arr_depth == 0) {
      expect_key = true;
    } else if (ch == ':' && obj_depth == 1 && arr_depth == 0) {
      expect_key = false;
    }
    cur++;
  }
  return NULL;
}

static void run_single_eval(nflow_gateway_t *gw, const char *case_json, nflow_eval_result_t *er) {
  nflow_eval_case_t tc;
  memset(&tc, 0, sizeof(tc));
  snprintf(tc.case_id, sizeof(tc.case_id), "eval-1");
  snprintf(tc.model, sizeof(tc.model), "default");
  (void)nflow_json_get_string(case_json, "case_id", tc.case_id, sizeof(tc.case_id));
  (void)nflow_json_get_string(case_json, "model", tc.model, sizeof(tc.model));
  (void)nflow_json_get_string(case_json, "input", tc.input, sizeof(tc.input));
  (void)nflow_json_get_string(case_json, "expected_contains", tc.expected_contains, sizeof(tc.expected_contains));
  (void)nflow_json_get_string(case_json, "expected_not_contains", tc.expected_not_contains, sizeof(tc.expected_not_contains));
  (void)nflow_json_get_string(case_json, "expected_exact", tc.expected_exact, sizeof(tc.expected_exact));
  (void)nflow_json_get_double(case_json, "max_latency_ms", &tc.max_latency_ms);

  if (eval_input_blank(tc.input)) {
    nflow_eval_grade(&tc, 400, 0.0, NFLOW_CACHE_BYPASS, "", er);
    snprintf(er->reason, sizeof(er->reason), "Eval input cannot be blank");
    return;
  }

  nflow_mutex_lock(&gw->cfg_mu);
  nflow_config_t cfg_snap = gw->cfg;
  nflow_mutex_unlock(&gw->cfg_mu);
  const nflow_provider_t *prov = nflow_config_match_provider(&cfg_snap, tc.model);

  char esc_model[384];
  char esc_input[4096];
  if (!nflow_json_escape_exact(tc.model, esc_model, sizeof(esc_model)) ||
      !nflow_json_escape_exact(tc.input, esc_input, sizeof(esc_input))) {
    nflow_eval_grade(&tc, 400, 0.0, NFLOW_CACHE_BYPASS, "", er);
    snprintf(er->reason, sizeof(er->reason), "Eval payload too large");
    return;
  }
  char req_body[4608];
  int rlen = snprintf(
      req_body,
      sizeof(req_body),
      "{\"model\":\"%s\",\"messages\":[{\"role\":\"user\",\"content\":\"%s\"}]}",
      esc_model,
      esc_input);
  if (rlen < 0 || (size_t)rlen >= sizeof(req_body)) {
    nflow_eval_grade(&tc, 400, 0.0, NFLOW_CACHE_BYPASS, "", er);
    snprintf(er->reason, sizeof(er->reason), "Eval request payload too large");
    return;
  }

  const int up_timeout = (cfg_snap.upstream_timeout_ms > 0) ? cfg_snap.upstream_timeout_ms : 30000;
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
                                 up_timeout,
                                 &up)
                           : NFLOW_ERR_UPSTREAM;
  double lat = (double)(nflow_now_ms() - t0);
  char content[2048] = {0};
  if (st == NFLOW_OK && up.body) {
    (void)nflow_json_extract_last_content(up.body, content, sizeof(content));
  }
  nflow_eval_grade(&tc, st == NFLOW_OK ? up.status_code : 502, lat, NFLOW_CACHE_BYPASS, content, er);
  nflow_http_response_free(&up);
}

static int format_eval_result_json(const nflow_eval_result_t *er, char *buf, size_t cap) {
  char esc_id[384];
  char esc_reason[512];
  char esc_prev[768];
  nflow_json_escape(er->case_id, esc_id, sizeof(esc_id));
  nflow_json_escape(er->reason, esc_reason, sizeof(esc_reason));
  nflow_json_escape(er->response_preview, esc_prev, sizeof(esc_prev));
  return snprintf(
      buf,
      cap,
      "{\"case_id\":\"%s\",\"passed\":%s,\"http_status\":%d,\"latency_ms\":%.3f,"
      "\"reason\":\"%s\",\"response_preview\":\"%s\"}",
      esc_id,
      er->passed ? "true" : "false",
      er->http_status,
      er->latency_ms,
      esc_reason,
      esc_prev);
}

static void handle_eval_compare(nflow_gateway_t *gw, int fd, const char *body) {
  char model_a[64] = "default";
  char model_b[64] = "default";
  char input[1024] = {0};
  char exp[256] = {0};
  (void)nflow_json_get_string(body, "model_a", model_a, sizeof(model_a));
  (void)nflow_json_get_string(body, "model_b", model_b, sizeof(model_b));
  (void)nflow_json_get_string(body, "input", input, sizeof(input));
  (void)nflow_json_get_string(body, "expected_contains", exp, sizeof(exp));

  if (eval_input_blank(input)) {
    const char *err = "{\"error\":\"eval compare requires non-empty input\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }

  char esc_a[384], esc_b[384], esc_in[2048], esc_exp[512];
  if (!nflow_json_escape_exact(model_a, esc_a, sizeof(esc_a)) ||
      !nflow_json_escape_exact(model_b, esc_b, sizeof(esc_b)) ||
      !nflow_json_escape_exact(input, esc_in, sizeof(esc_in)) ||
      !nflow_json_escape_exact(exp, esc_exp, sizeof(esc_exp))) {
    const char *err = "{\"error\":\"eval compare payload too large\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  char ca[3072], cb[3072];
  int na = snprintf(ca, sizeof(ca), "{\"case_id\":\"A\",\"model\":\"%s\",\"input\":\"%s\",\"expected_contains\":\"%s\"}", esc_a, esc_in, esc_exp);
  int nb = snprintf(cb, sizeof(cb), "{\"case_id\":\"B\",\"model\":\"%s\",\"input\":\"%s\",\"expected_contains\":\"%s\"}", esc_b, esc_in, esc_exp);
  if (na < 0 || (size_t)na >= sizeof(ca) || nb < 0 || (size_t)nb >= sizeof(cb)) {
    const char *err = "{\"error\":\"eval compare payload too large\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }

  nflow_eval_result_t ea, eb;
  run_single_eval(gw, ca, &ea);
  run_single_eval(gw, cb, &eb);
  const char *winner = "tie";
  if (ea.passed && !eb.passed) winner = "A";
  else if (!ea.passed && eb.passed) winner = "B";
  else if (ea.passed == eb.passed) {
    if (ea.latency_ms + 0.5 < eb.latency_ms) winner = "A";
    else if (eb.latency_ms + 0.5 < ea.latency_ms) winner = "B";
  }
  char resp[1536];
  int n = snprintf(
      resp,
      sizeof(resp),
      "{\"winner\":\"%s\",\"delta_ms\":%.3f,"
      "\"a\":{\"model\":\"%s\",\"passed\":%s,\"latency_ms\":%.3f},"
      "\"b\":{\"model\":\"%s\",\"passed\":%s,\"latency_ms\":%.3f}}",
      winner,
      eb.latency_ms - ea.latency_ms,
      esc_a,
      ea.passed ? "true" : "false",
      ea.latency_ms,
      esc_b,
      eb.passed ? "true" : "false",
      eb.latency_ms);
  if (n < 0 || (size_t)n >= sizeof(resp)) {
    n = (int)(sizeof(resp) - 1U);
  }
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, resp, (size_t)n);
}

static void handle_eval_run(nflow_gateway_t *gw, int fd, const char *body) {
  nflow_eval_result_t er;
  run_single_eval(gw, body, &er);
  char resp[1792];
  int n = format_eval_result_json(&er, resp, sizeof(resp));
  if (n < 0 || (size_t)n >= sizeof(resp)) {
    n = (int)(sizeof(resp) - 1U);
  }
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, resp, (size_t)n);
}

/* Splits top-level objects in [...] or {"cases":[{...},{...}]} cleanly. */
static void handle_eval_batch(nflow_gateway_t *gw, int fd, const char *body) {
  const char *arr = find_eval_batch_array(body);
  if (!arr) {
    const char *err = "{\"error\":\"expected JSON array or cases array of eval objects\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  size_t total = 0;
  size_t passed = 0;
  char results_buf[16384];
  results_buf[0] = '\0';
  size_t roff = 0;
  const char *p = arr + 1;
  bool seen_comma = false;
  bool arr_closed = false;
  while (*p != '\0') {
    p = skip_json_ws(p);
    if (*p == ']') {
      arr_closed = true;
      break;
    }
    if (*p == ',') {
      if (total == 0U || seen_comma) {
        const char *err = "{\"error\":\"malformed comma in eval cases array\"}";
        nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
        return;
      }
      seen_comma = true;
      p++;
      continue;
    }
    if (*p != '{') {
      const char *err = "{\"error\":\"eval batch cases must contain JSON objects\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
      return;
    }
    if (total > 0U && !seen_comma) {
      const char *err = "{\"error\":\"missing comma between eval cases\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
      return;
    }
    if (total >= 32U) {
      const char *err = "{\"error\":\"too many eval cases (max 32)\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
      return;
    }
    seen_comma = false;
    const char *start = p;
    int depth = 0;
    bool in_str = false;
    while (*p != '\0') {
      if (*p == '\\' && in_str && p[1] != '\0') {
        p += 2;
        continue;
      }
      if (*p == '"') {
        in_str = !in_str;
      } else if (!in_str) {
        if (*p == '{') depth++;
        else if (*p == '}') {
          depth--;
          if (depth == 0) {
            p++;
            break;
          }
        }
      }
      p++;
    }
    if (depth != 0 || in_str) {
      const char *err = "{\"error\":\"unterminated eval case object\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
      return;
    }
    size_t clen = (size_t)(p - start);
    char case_buf[4096];
    if (clen >= sizeof(case_buf)) {
      const char *err = "{\"error\":\"eval case payload too large\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
      return;
    }
    memcpy(case_buf, start, clen);
    case_buf[clen] = '\0';

    nflow_eval_result_t er;
    run_single_eval(gw, case_buf, &er);
    total++;
    if (er.passed) passed++;
    char item_json[1792];
    int item_len = format_eval_result_json(&er, item_json, sizeof(item_json));
    if (item_len > 0 && (size_t)item_len < sizeof(item_json)) {
      nflow_buf_append(results_buf, sizeof(results_buf), &roff, "%s%s", total > 1 ? "," : "", item_json);
    }
  }
  if (!arr_closed || total == 0U || seen_comma) {
    const char *err = "{\"error\":\"eval suite must contain a closed array of 1..32 case objects\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  double rate = (double)passed / (double)total;
  char resp[20480];
  int n = snprintf(
      resp,
      sizeof(resp),
      "{\"total\":%llu,\"passed\":%llu,\"failed\":%llu,\"pass_rate\":%.3f,\"results\":[%.*s]}",
      (unsigned long long)total,
      (unsigned long long)passed,
      (unsigned long long)(total - passed),
      rate,
      (int)roff,
      results_buf);
  if (n < 0 || (size_t)n >= sizeof(resp)) {
    n = (int)(sizeof(resp) - 1U);
  }
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, resp, (size_t)n);
}

static const char *studio_mime_for_path(const char *path) {
  size_t len = strlen(path);
  if (len >= 5 && strcmp(path + len - 5, ".html") == 0) return "text/html; charset=utf-8";
  if (len >= 3 && strcmp(path + len - 3, ".js") == 0) return "application/javascript; charset=utf-8";
  if (len >= 4 && strcmp(path + len - 4, ".css") == 0) return "text/css; charset=utf-8";
  if (len >= 4 && strcmp(path + len - 4, ".svg") == 0) return "image/svg+xml";
  if (len >= 4 && strcmp(path + len - 4, ".png") == 0) return "image/png";
  if (len >= 4 && strcmp(path + len - 4, ".ttf") == 0) return "font/ttf";
  return NULL;
}

static bool handle_embedded_studio(int fd, const char *path) {
  if (!path || path[0] != '/' || strstr(path, "..") != NULL || strchr(path, '\\') != NULL) {
    return false;
  }
  const char *rel = (strcmp(path, "/") == 0) ? "index.html" : (path + 1);
  const char *mime = studio_mime_for_path(rel);
  if (!mime) return false;

  const char *roots[4];
  char win_pf[512] = "";
  size_t nr = 0;
#ifdef _WIN32
  const char *pf = getenv("ProgramFiles");
  if (pf && pf[0] != '\0') {
    snprintf(win_pf, sizeof(win_pf), "%s\\nflow\\share\\nflow\\studio", pf);
    roots[nr++] = win_pf;
  }
  roots[nr++] = "..\\share\\nflow\\studio";
  roots[nr++] = "share\\nflow\\studio";
  roots[nr++] = "studio";
#else
  (void)win_pf;
  roots[nr++] = "/usr/share/nflow/studio";
  roots[nr++] = "/usr/local/share/nflow/studio";
  roots[nr++] = "share/nflow/studio";
  roots[nr++] = "studio-web/dist";
#endif

  for (size_t i = 0; i < nr; i++) {
    char full[1024];
#ifdef _WIN32
    snprintf(full, sizeof(full), "%s\\%s", roots[i], rel);
#else
    snprintf(full, sizeof(full), "%s/%s", roots[i], rel);
#endif
    FILE *fp = fopen(full, "rb");
    if (!fp) continue;
    if (fseek(fp, 0, SEEK_END) != 0) {
      fclose(fp);
      continue;
    }
    long sz = ftell(fp);
    if (sz < 0 || sz > 8 * 1024 * 1024 || fseek(fp, 0, SEEK_SET) != 0) {
      fclose(fp);
      continue;
    }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
      fclose(fp);
      return false;
    }
    size_t nread = sz > 0 ? fread(buf, 1, (size_t)sz, fp) : 0;
    fclose(fp);
    if (nread != (size_t)sz) {
      free(buf);
      continue;
    }
    nflow_http_send_response(fd, 200, "OK", mime, NULL, buf, nread);
    free(buf);
    return true;
  }
  return false;
}

static void handle_memory_recall(nflow_gateway_t *gw, int fd, const char *body, size_t body_len) {
  nflow_mutex_lock(&gw->cfg_mu);
  char host[128];
  uint16_t port = gw->cfg.nbase_port;
  snprintf(host, sizeof(host), "%s", gw->cfg.nbase_host[0] ? gw->cfg.nbase_host : "127.0.0.1");
  nflow_mutex_unlock(&gw->cfg_mu);
  if (port == 0) port = 1307;

  char q[512] = {0};
  int64_t k = 5;
  (void)nflow_json_get_string(body, "query", q, sizeof(q));
  if (q[0] == '\0') {
    const char *err = "{\"error\":\"missing query\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  (void)nflow_json_get_i64(body, "k", &k);
  if (k <= 0 || k > 50) k = 5;
  char esc_q[3072];
  if (!nflow_json_escape_exact(q, esc_q, sizeof(esc_q))) {
    const char *err = "{\"error\":\"query too long\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  char req[3328];
  int rlen = snprintf(
      req, sizeof(req),
      "{\"query\":\"%s\",\"k\":%lld,\"filters\":{\"kind\":\"agent_memory\"},\"include_meta\":true,\"include_text\":true}",
      esc_q, (long long)k);
  if (rlen < 0 || (size_t)rlen >= sizeof(req)) {
    const char *err = "{\"error\":\"query too long\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  (void)body_len;
  nflow_http_response_t res;
  nflow_status_t st = nflow_http_request(
      host, port, "POST", "/api/search/text", NULL, NULL, "application/json",
      req, rlen > 0 ? (size_t)rlen : 0, 5000, &res);
  if (st != NFLOW_OK) {
    const char *err = "{\"error\":\"nbase unreachable\"}";
    nflow_http_send_response(fd, 502, "Bad Gateway", "application/json", NULL, err, strlen(err));
  } else {
    nflow_http_send_response(fd, res.status_code, res.status_code == 200 ? "OK" : "Upstream",
                             "application/json", NULL, res.body ? res.body : "{}", res.body_len);
  }
  nflow_http_response_free(&res);
}

static void handle_dashboard(int fd) {
  if (handle_embedded_studio(fd, "/index.html")) return;
  size_t l1 = strlen(DASHBOARD_HTML_PART1);
  size_t l2 = strlen(DASHBOARD_HTML_PART2);
  size_t l3 = strlen(DASHBOARD_HTML_PART3);
  size_t l3b = strlen(DASHBOARD_HTML_PART3B);
  size_t l4 = strlen(DASHBOARD_HTML_PART4);
  size_t l4b = strlen(DASHBOARD_HTML_PART4B);
  size_t l5 = strlen(DASHBOARD_HTML_PART5);
  size_t total = l1 + l2 + l3 + l3b + l4 + l4b + l5;
  char *full = (char *)malloc(total + 1);
  if (!full) {
    nflow_http_send_response(fd, 500, "ERR", "text/plain", NULL, "OOM", 3);
    return;
  }
  memcpy(full, DASHBOARD_HTML_PART1, l1);
  memcpy(full + l1, DASHBOARD_HTML_PART2, l2);
  memcpy(full + l1 + l2, DASHBOARD_HTML_PART3, l3);
  memcpy(full + l1 + l2 + l3, DASHBOARD_HTML_PART3B, l3b);
  memcpy(full + l1 + l2 + l3 + l3b, DASHBOARD_HTML_PART4, l4);
  memcpy(full + l1 + l2 + l3 + l3b + l4, DASHBOARD_HTML_PART4B, l4b);
  memcpy(full + l1 + l2 + l3 + l3b + l4 + l4b, DASHBOARD_HTML_PART5, l5);
  full[total] = '\0';
  nflow_http_send_response(fd, 200, "OK", "text/html; charset=utf-8", NULL, full, total);
  free(full);
}

static void handle_nbase_status(nflow_gateway_t *gw, int fd) {
  nflow_mutex_lock(&gw->cfg_mu);
  char host[128];
  uint16_t port = gw->cfg.nbase_port;
  bool enabled = gw->cfg.enable_semantic_cache;
  snprintf(host, sizeof(host), "%s", gw->cfg.nbase_host);
  nflow_mutex_unlock(&gw->cfg_mu);

  nflow_http_response_t res;
  nflow_status_t st = nflow_http_request(host, port, "GET", "/health", NULL, NULL, "application/json", NULL, 0, 1500, &res);
  bool reachable = (st == NFLOW_OK && res.status_code == 200);
  nflow_http_response_free(&res);

  char esc_host[256];
  nflow_json_escape(host, esc_host, sizeof(esc_host));
  char buf[384];
  int n = snprintf(
      buf,
      sizeof(buf),
      "{\"enabled\":%s,\"host\":\"%s\",\"port\":%u,\"reachable\":%s}",
      enabled ? "true" : "false",
      esc_host,
      (unsigned int)port,
      reachable ? "true" : "false");
  size_t out_n = (n > 0 && (size_t)n < sizeof(buf)) ? (size_t)n : (sizeof(buf) - 1U);
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, out_n);
}

static size_t clamp_snprintf_len(int n, size_t cap) {
  if (n <= 0 || cap == 0U) {
    return 0U;
  }
  return ((size_t)n >= cap) ? (cap - 1U) : (size_t)n;
}

static void handle_check_update(int fd) {
  nflow_update_info_t info;
  memset(&info, 0, sizeof(info));
  char err_buf[256] = {0};
  if (!nflow_updater_check(&info, err_buf, sizeof(err_buf))) {
    char esc_err[512] = {0};
    nflow_json_escape(err_buf[0] ? err_buf : "update check failed", esc_err, sizeof(esc_err));
    char eb[640];
    int en = snprintf(eb, sizeof(eb), "{\"success\":false,\"error\":\"%s\"}", esc_err);
    nflow_http_send_response(fd, 502, "Bad Gateway", "application/json", NULL, eb, clamp_snprintf_len(en, sizeof(eb)));
    return;
  }
  char esc_cur[128] = {0}, esc_lat[128] = {0}, esc_tag[128] = {0};
  char esc_asset[256] = {0}, esc_dl[1024] = {0}, esc_rel[1024] = {0};
  nflow_json_escape(info.current, esc_cur, sizeof(esc_cur));
  nflow_json_escape(info.latest, esc_lat, sizeof(esc_lat));
  nflow_json_escape(info.tag, esc_tag, sizeof(esc_tag));
  nflow_json_escape(info.asset_name, esc_asset, sizeof(esc_asset));
  nflow_json_escape(info.download_url, esc_dl, sizeof(esc_dl));
  nflow_json_escape(info.release_url, esc_rel, sizeof(esc_rel));
  char buf[4096];
  int out_n = snprintf(
      buf, sizeof(buf),
      "{\"success\":true,\"current\":\"%s\",\"latest\":\"%s\",\"tag\":\"%s\","
      "\"update_available\":%s,\"asset_name\":\"%s\",\"download_url\":\"%s\","
      "\"release_url\":\"%s\",\"url\":\"%s\"}",
      esc_cur, esc_lat, esc_tag,
      info.update_available ? "true" : "false",
      esc_asset, esc_dl, esc_rel, esc_rel);
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, clamp_snprintf_len(out_n, sizeof(buf)));
}

static void handle_install_update(int fd) {
  nflow_update_info_t info;
  memset(&info, 0, sizeof(info));
  char err_buf[640] = {0};
  if (!nflow_updater_check(&info, err_buf, sizeof(err_buf))) {
    char esc_err[1280] = {0};
    nflow_json_escape(err_buf[0] ? err_buf : "update check failed", esc_err, sizeof(esc_err));
    char eb[1408];
    int en = snprintf(eb, sizeof(eb), "{\"success\":false,\"error\":\"%s\"}", esc_err);
    nflow_http_send_response(fd, 502, "Bad Gateway", "application/json", NULL, eb, clamp_snprintf_len(en, sizeof(eb)));
    return;
  }
  if (!nflow_updater_install(&info, err_buf, sizeof(err_buf))) {
    char esc_err[1280] = {0}, esc_asset[256] = {0};
    nflow_json_escape(err_buf[0] ? err_buf : "update install failed", esc_err, sizeof(esc_err));
    nflow_json_escape(info.asset_name, esc_asset, sizeof(esc_asset));
    char eb[1664];
    int en = snprintf(eb, sizeof(eb), "{\"success\":false,\"error\":\"%s\",\"asset_name\":\"%s\"}",
                      esc_err, esc_asset);
    nflow_http_send_response(
        fd, 500, "Internal Server Error", "application/json", NULL, eb, clamp_snprintf_len(en, sizeof(eb)));
    return;
  }
  char saved_path[512] = {0};
  const char *sp = strstr(err_buf, "saved to ");
  if (sp) {
    sp += 9;
    const char *end = strchr(sp, ';');
    size_t len = end ? (size_t)(end - sp) : strlen(sp);
    if (len >= sizeof(saved_path)) len = sizeof(saved_path) - 1U;
    memcpy(saved_path, sp, len);
    saved_path[len] = '\0';
  }
  char esc_lat[128] = {0}, esc_asset[256] = {0}, esc_msg[1280] = {0}, esc_path[1024] = {0};
  nflow_json_escape(info.latest, esc_lat, sizeof(esc_lat));
  nflow_json_escape(info.asset_name, esc_asset, sizeof(esc_asset));
  nflow_json_escape(err_buf, esc_msg, sizeof(esc_msg));
  nflow_json_escape(saved_path, esc_path, sizeof(esc_path));
  char buf[3072];
  int out_n = snprintf(
      buf, sizeof(buf),
      "{\"success\":true,\"installed\":\"%s\",\"asset_name\":\"%s\",\"sha256_verified\":true,"
      "\"manual_install\":%s,\"saved_path\":\"%s\",\"message\":\"%s\"}",
      esc_lat, esc_asset, saved_path[0] ? "true" : "false", esc_path, esc_msg);
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, clamp_snprintf_len(out_n, sizeof(buf)));
}

static void handle_info(nflow_gateway_t *gw, int fd) {
  nflow_mutex_lock(&gw->cfg_mu);
  size_t pcnt = gw->cfg.provider_count;
  bool sem_on = gw->cfg.enable_semantic_cache;
  uint32_t rps = gw->cfg.rate_limit_rps;
  uint32_t cb = gw->cfg.cb_cooldown_sec;
  nflow_mutex_unlock(&gw->cfg_mu);
  int64_t up = (nflow_now_ms() - gw->started_ms) / 1000LL;
  char buf[512];
  int n = snprintf(
      buf,
      sizeof(buf),
      "{\"name\":\"nflow\",\"version\":\"%s\",\"standard\":\"C11\",\"uptime_sec\":%lld,"
      "\"provider_count\":%llu,\"semantic_cache\":%s,\"rate_limit_rps\":%u,\"cb_cooldown_sec\":%u}",
      NFLOW_VERSION_STR,
      (long long)(up > 0 ? up : 0),
      (unsigned long long)pcnt,
      sem_on ? "true" : "false",
      rps,
      cb);
  size_t blen = (n > 0) ? (((size_t)n >= sizeof(buf)) ? (sizeof(buf) - 1) : (size_t)n) : 0;
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, blen);
}

static void handle_providers_health(nflow_gateway_t *gw, int fd) {
  nflow_mutex_lock(&gw->cfg_mu);
  size_t count = gw->cfg.provider_count;
  nflow_provider_t snap[NFLOW_MAX_PROVIDERS];
  memcpy(snap, gw->cfg.providers, sizeof(nflow_provider_t) * count);
  nflow_mutex_unlock(&gw->cfg_mu);

  char buf[4096];
  size_t off = 0;
  nflow_buf_append(buf, sizeof(buf), &off, "{\"items\":[");
  for (size_t i = 0; i < count; i++) {
    char up_path[192];
    build_upstream_path(&snap[i], "/models", up_path, sizeof(up_path));
    int64_t t0 = nflow_now_ms();
    nflow_http_response_t res;
    nflow_status_t st = nflow_http_request(
        snap[i].host, snap[i].port, "GET", up_path, snap[i].api_key, NULL, "application/json", NULL, 0, 1500, &res);
    double lat = (double)(nflow_now_ms() - t0);
    bool ok = (st == NFLOW_OK && res.status_code > 0 && res.status_code < 500);
    int code = st == NFLOW_OK ? res.status_code : 0;
    nflow_http_response_free(&res);
    char esc_name[192];
    nflow_json_escape(snap[i].name, esc_name, sizeof(esc_name));
    nflow_buf_append(
        buf,
        sizeof(buf),
        &off,
        "%s{\"name\":\"%s\",\"reachable\":%s,\"http_status\":%d,\"latency_ms\":%.1f}",
        i > 0 ? "," : "",
        esc_name,
        ok ? "true" : "false",
        code,
        lat);
  }
  nflow_buf_append(buf, sizeof(buf), &off, "]}");
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, off);
}

static void handle_providers_save(nflow_gateway_t *gw, int fd, const char *body) {
  char path[256] = {0};
  (void)nflow_json_get_string(body, "path", path, sizeof(path));
  nflow_mutex_lock(&gw->cfg_mu);
  if (path[0] == '\0') {
    snprintf(
        path,
        sizeof(path),
        "%s",
        gw->cfg.providers_file[0] != '\0' ? gw->cfg.providers_file : "providers.conf");
  }
  nflow_status_t st = nflow_config_save_file(&gw->cfg, path);
  nflow_mutex_unlock(&gw->cfg_mu);
  if (st == NFLOW_OK) {
    const char *ok = "{\"saved\":true}";
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, ok, strlen(ok));
  } else if (st == NFLOW_ERR_INVALID) {
    const char *err = "{\"error\":\"invalid providers save path or metadata\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
  } else {
    const char *err = "{\"error\":\"failed to save providers file\"}";
    nflow_http_send_response(fd, 500, "ERR", "application/json", NULL, err, strlen(err));
  }
}

static void handle_traces_search(nflow_gateway_t *gw, int fd, const char *raw_path) {
  char q[256];
  char k_str[16];
  query_param(raw_path, "q", q, sizeof(q));
  query_param(raw_path, "k", k_str, sizeof(k_str));
  if (q[0] == '\0') {
    const char *err = "{\"error\":\"missing query parameter q\"}";
    nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, err, strlen(err));
    return;
  }
  uint32_t k = k_str[0] != '\0' ? (uint32_t)atoi(k_str) : 20U;
  nflow_mutex_lock(&gw->cfg_mu);
  nflow_config_t cfg_snap = gw->cfg;
  nflow_mutex_unlock(&gw->cfg_mu);

  char *json = NULL;
  size_t jlen = 0;
  nflow_status_t st = nflow_storage_search_traces_nbase(&cfg_snap, q, k, &json, &jlen);
  if (st != NFLOW_OK || !json) {
    const char *err = "{\"error\":\"nbase trace search unavailable\"}";
    nflow_http_send_response(fd, 502, "Bad Gateway", "application/json", NULL, err, strlen(err));
    return;
  }
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, json, jlen);
  free(json);
}

static void handle_traces_export(nflow_gateway_t *gw, int fd) {
  nflow_trace_t items[200];
  size_t n = nflow_tracer_recent_filtered(&gw->tracer, NULL, NULL, items, 200);
  size_t cap = 65536;
  char *buf = (char *)malloc(cap);
  if (!buf) {
    nflow_http_send_response(fd, 500, "ERR", "text/plain", NULL, "OOM", 3);
    return;
  }
  size_t off = 0;
  for (size_t i = 0; i < n; i++) {
    append_trace_json(buf, cap, &off, &items[i], false, true);
  }
  nflow_http_send_response(
      fd,
      200,
      "OK",
      "application/x-ndjson",
      "Content-Disposition: attachment; filename=\"nflow-traces.jsonl\"\r\n",
      buf,
      off);
  free(buf);
}

static void handle_prompt_delete(nflow_gateway_t *gw, int fd, const char *name) {
  size_t removed = nflow_prompts_delete(&gw->prompts, name);
  nflow_mutex_lock(&gw->cfg_mu);
  char pf[256];
  snprintf(pf, sizeof(pf), "%s", gw->cfg.prompts_file);
  nflow_mutex_unlock(&gw->cfg_mu);
  if (removed > 0 && pf[0] != '\0') {
    (void)nflow_prompts_save_file(&gw->prompts, pf);
  }
  if (removed > 0) {
    char resp[128];
    int n = snprintf(resp, sizeof(resp), "{\"deleted\":%llu}", (unsigned long long)removed);
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, resp, (size_t)n);
  } else {
    const char *nf = "{\"error\":\"prompt not found\"}";
    nflow_http_send_response(fd, 404, "Not Found", "application/json", NULL, nf, strlen(nf));
  }
}

static void handle_health_full(nflow_gateway_t *gw, int fd) {
  nflow_mutex_lock(&gw->cfg_mu);
  char nb_host[128];
  uint16_t nb_port = gw->cfg.nbase_port;
  bool sem_on = gw->cfg.enable_semantic_cache;
  size_t pcnt = gw->cfg.provider_count;
  size_t open_cb = 0;
  int64_t now_ms = nflow_now_ms();
  for (size_t i = 0; i < pcnt; i++) {
    if (gw->cfg.providers[i].open_until_ms > now_ms) open_cb++;
  }
  snprintf(nb_host, sizeof(nb_host), "%s", gw->cfg.nbase_host);
  nflow_mutex_unlock(&gw->cfg_mu);

  nflow_http_response_t res;
  nflow_status_t st = nflow_http_request(nb_host, nb_port, "GET", "/health", NULL, NULL, "application/json", NULL, 0, 1200, &res);
  bool nb_ok = (st == NFLOW_OK && res.status_code == 200);
  nflow_http_response_free(&res);

  char buf[512];
  int n = snprintf(
      buf,
      sizeof(buf),
      "{\"status\":\"ok\",\"version\":\"%s\",\"providers\":%llu,\"open_circuits\":%llu,"
      "\"semantic_cache\":%s,\"nbase_reachable\":%s,\"sqlite_enabled\":%s}",
      NFLOW_VERSION_STR,
      (unsigned long long)pcnt,
      (unsigned long long)open_cb,
      sem_on ? "true" : "false",
      nb_ok ? "true" : "false",
      nflow_storage_is_enabled(gw->storage) ? "true" : "false");
  size_t blen = (n > 0) ? (((size_t)n >= sizeof(buf)) ? (sizeof(buf) - 1) : (size_t)n) : 0;
  nflow_http_send_response(fd, 200, "OK", "application/json", NULL, buf, blen);
}

static void handle_provider_reset_circuit(nflow_gateway_t *gw, int fd, const char *name) {
  bool found = false;
  nflow_mutex_lock(&gw->cfg_mu);
  for (size_t i = 0; i < gw->cfg.provider_count; i++) {
    if (strcmp(gw->cfg.providers[i].name, name) == 0) {
      gw->cfg.providers[i].consec_errors = 0;
      gw->cfg.providers[i].open_until_ms = 0;
      found = true;
      break;
    }
  }
  nflow_mutex_unlock(&gw->cfg_mu);
  if (found) {
    const char *ok = "{\"reset\":true}";
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, ok, strlen(ok));
  } else {
    const char *nf = "{\"error\":\"provider not found\"}";
    nflow_http_send_response(fd, 404, "Not Found", "application/json", NULL, nf, strlen(nf));
  }
}

static void handle_providers_delete(nflow_gateway_t *gw, int fd, const char *name) {
  nflow_mutex_lock(&gw->cfg_mu);
  nflow_status_t st = nflow_config_remove_provider(&gw->cfg, name);
  if (st == NFLOW_OK && gw->cfg.providers_file[0] != '\0') {
    (void)nflow_config_save_file(&gw->cfg, gw->cfg.providers_file);
  }
  nflow_mutex_unlock(&gw->cfg_mu);
  if (st == NFLOW_OK) {
    const char *ok = "{\"deleted\":true}";
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, ok, strlen(ok));
  } else {
    const char *nf = "{\"error\":\"provider not found\"}";
    nflow_http_send_response(fd, 404, "Not Found", "application/json", NULL, nf, strlen(nf));
  }
}

static bool requires_auth(const char *method, const char *path) {
  if (strncmp(path, "/v1/", 4) == 0) {
    return true;
  }
  if ((strcmp(method, "POST") == 0 || strcmp(method, "DELETE") == 0) &&
      strncmp(path, "/api/", 5) == 0) {
    return true;
  }
  return false;
}

static void handle_client(nflow_gateway_t *gw, int fd) {
  char method[16];
  char raw_path[512];
  char path[512];
  char auth_tok[256];
  char *body = NULL;
  size_t body_len = 0;

  if (!nflow_http_read_request_ex(
          fd, method, sizeof(method), raw_path, sizeof(raw_path), auth_tok, sizeof(auth_tok), &body, &body_len)) {
    nflow_close_sock(fd);
    return;
  }
  strip_query(raw_path, path, sizeof(path));

  if (strcmp(method, "OPTIONS") == 0) {
    nflow_http_send_response(fd, 204, "No Content", "text/plain", NULL, "", 0);
    free(body);
    nflow_close_sock(fd);
    return;
  }

  /* Optional API key auth guard */
  nflow_mutex_lock(&gw->cfg_mu);
  char expected_key[256];
  uint32_t rps = gw->cfg.rate_limit_rps;
  snprintf(expected_key, sizeof(expected_key), "%s", gw->cfg.api_key);
  nflow_mutex_unlock(&gw->cfg_mu);
  if (expected_key[0] != '\0' && requires_auth(method, path) && strcmp(auth_tok, expected_key) != 0) {
    const char *unauth = "{\"error\":\"unauthorized\"}";
    nflow_http_send_response(fd, 401, "Unauthorized", "application/json", NULL, unauth, strlen(unauth));
    free(body);
    nflow_close_sock(fd);
    return;
  }

  /* Optional fixed-window rate limiter on v1 proxy endpoints */
  if (strncmp(path, "/v1/", 4) == 0 && !allow_rate_limit(gw, rps)) {
    nflow_tracer_bump_rate_limited(&gw->tracer);
    const char *rl_err = "{\"error\":{\"message\":\"rate limit exceeded\"}}";
    nflow_http_send_response(
        fd, 429, "Too Many Requests", "application/json", "Retry-After: 1\r\n", rl_err, strlen(rl_err));
    free(body);
    nflow_close_sock(fd);
    return;
  }

  if (strcmp(method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
    handle_dashboard(fd);
  } else if (strcmp(method, "GET") == 0 && handle_embedded_studio(fd, path)) {
    /* served embedded studio-web asset */
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/memory/recall") == 0) {
    handle_memory_recall(gw, fd, body ? body : "", body_len);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/health") == 0) {
    const char *ok = "{\"status\":\"ok\",\"service\":\"nflow\",\"version\":\"" NFLOW_VERSION_STR "\"}";
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, ok, strlen(ok));
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/health/full") == 0) {
    handle_health_full(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/info") == 0) {
    handle_info(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/admin/update") == 0) {
    handle_check_update(fd);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/admin/update") == 0) {
    handle_install_update(fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/nbase/status") == 0) {
    handle_nbase_status(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/stats") == 0) {
    handle_stats(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/config") == 0) {
    handle_config_get(gw, fd);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/config") == 0) {
    handle_config_post(gw, fd, body ? body : "");
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/providers/health") == 0) {
    handle_providers_health(gw, fd);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/providers/save") == 0) {
    handle_providers_save(gw, fd, body ? body : "");
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/providers") == 0) {
    handle_providers_get(gw, fd);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/providers") == 0) {
    handle_providers_post(gw, fd, body ? body : "");
  } else if (strcmp(method, "POST") == 0 && strncmp(path, "/api/providers/", 15) == 0 &&
             strlen(path) > 29 && strcmp(path + strlen(path) - 14, "/reset-circuit") == 0) {
    char pname[64];
    size_t plen = strlen(path) - 15 - 14;
    if (nflow_url_decode_component(path + 15, plen, pname, sizeof(pname), false)) {
      handle_provider_reset_circuit(gw, fd, pname);
    } else {
      const char *bad = "{\"error\":\"invalid provider name\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, bad, strlen(bad));
    }
  } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/providers/", 15) == 0) {
    char pname[64];
    if (nflow_url_decode_component(path + 15, strlen(path + 15), pname, sizeof(pname), false)) {
      handle_providers_delete(gw, fd, pname);
    } else {
      const char *bad = "{\"error\":\"invalid provider name\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, bad, strlen(bad));
    }
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/v1/models") == 0) {
    handle_v1_models(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/traces/search") == 0) {
    handle_traces_search(gw, fd, raw_path);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/traces/export") == 0) {
    handle_traces_export(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/traces") == 0) {
    handle_traces(gw, fd, raw_path);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/traces/clear") == 0) {
    nflow_tracer_clear(&gw->tracer);
    const char *ok = "{\"cleared\":true}";
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, ok, strlen(ok));
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/metrics") == 0) {
    char pbuf[2048];
    size_t pn = nflow_tracer_format_prometheus(&gw->tracer, nflow_cache_count(&gw->cache), pbuf, sizeof(pbuf));
    nflow_http_send_response(fd, 200, "OK", "text/plain; version=0.0.4", NULL, pbuf, pn);
  } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/prompts") == 0) {
    handle_prompts_get(gw, fd);
  } else if (strcmp(method, "GET") == 0 && strncmp(path, "/api/prompts/", 13) == 0) {
    char pname[128];
    if (nflow_url_decode_component(path + 13, strlen(path + 13), pname, sizeof(pname), false)) {
      handle_prompt_latest(gw, fd, pname);
    } else {
      const char *bad = "{\"error\":\"invalid prompt name\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, bad, strlen(bad));
    }
  } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/prompts/", 13) == 0) {
    char pname[128];
    if (nflow_url_decode_component(path + 13, strlen(path + 13), pname, sizeof(pname), false)) {
      handle_prompt_delete(gw, fd, pname);
    } else {
      const char *bad = "{\"error\":\"invalid prompt name\"}";
      nflow_http_send_response(fd, 400, "Bad Request", "application/json", NULL, bad, strlen(bad));
    }
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/prompts") == 0) {
    handle_prompts_post(gw, fd, body ? body : "");
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/evals/run") == 0) {
    handle_eval_run(gw, fd, body ? body : "");
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/evals/compare") == 0) {
    handle_eval_compare(gw, fd, body ? body : "");
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/evals/batch") == 0) {
    handle_eval_batch(gw, fd, body ? body : "");
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/cache/clear") == 0) {
    nflow_cache_clear(&gw->cache);
    const char *ok = "{\"cleared\":true}";
    nflow_http_send_response(fd, 200, "OK", "application/json", NULL, ok, strlen(ok));
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/v1/chat/completions") == 0) {
    handle_proxy_chat(gw, fd, "/v1/chat/completions", body ? body : "", body_len);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/v1/completions") == 0) {
    handle_proxy_chat(gw, fd, "/v1/completions", body ? body : "", body_len);
  } else if (strcmp(method, "POST") == 0 && strcmp(path, "/v1/embeddings") == 0) {
    handle_proxy_chat(gw, fd, "/v1/embeddings", body ? body : "", body_len);
  } else {
    const char *nf = "{\"error\":\"not found\"}";
    nflow_http_send_response(fd, 404, "Not Found", "application/json", NULL, nf, strlen(nf));
  }

  free(body);
  nflow_close_sock(fd);
}

static void *pool_worker(void *raw) {
  nflow_gateway_t *gw = (nflow_gateway_t *)raw;
  while (1) {
    nflow_mutex_lock(&gw->q_mu);
    while (gw->q_count == 0 && !gw->pool_stop) {
      nflow_cond_wait(&gw->q_not_empty, &gw->q_mu);
    }
    if (gw->q_count == 0 && gw->pool_stop) {
      nflow_mutex_unlock(&gw->q_mu);
      break;
    }
    int cfd = gw->q_fds[gw->q_head];
    gw->q_head = (gw->q_head + 1) % NFLOW_POOL_QUEUE;
    gw->q_count--;
    nflow_mutex_unlock(&gw->q_mu);
    handle_client(gw, cfd);
  }
  return NULL;
}

nflow_status_t nflow_gateway_serve(nflow_gateway_t *gw) {
  if (!gw) {
    return NFLOW_ERR_INVALID;
  }
  const char *host = gw->cfg.bind_host[0] ? gw->cfg.bind_host : "127.0.0.1";
  struct sockaddr_storage ss;
  memset(&ss, 0, sizeof(ss));
  nflow_socklen_t ss_len = 0;
  int family = AF_INET;

  struct sockaddr_in addr4;
  memset(&addr4, 0, sizeof(addr4));
  struct sockaddr_in6 addr6;
  memset(&addr6, 0, sizeof(addr6));

  if (inet_pton(AF_INET, host, &addr4.sin_addr) == 1) {
    addr4.sin_family = AF_INET;
    addr4.sin_port = htons(gw->cfg.listen_port);
    memcpy(&ss, &addr4, sizeof(addr4));
    ss_len = (nflow_socklen_t)sizeof(addr4);
    family = AF_INET;
  } else if (inet_pton(AF_INET6, host, &addr6.sin6_addr) == 1) {
    addr6.sin6_family = AF_INET6;
    addr6.sin6_port = htons(gw->cfg.listen_port);
    memcpy(&ss, &addr6, sizeof(addr6));
    ss_len = (nflow_socklen_t)sizeof(addr6);
    family = AF_INET6;
  } else {
    return NFLOW_ERR_INVALID;
  }

  int fd = (int)socket(family, SOCK_STREAM, 0);
  if (fd < 0) {
    return NFLOW_ERR_IO;
  }
  int opt = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

  if (bind(fd, (struct sockaddr *)&ss, ss_len) < 0) {
    nflow_close_sock(fd);
    return NFLOW_ERR_IO;
  }
  if (listen(fd, 64) < 0) {
    nflow_close_sock(fd);
    return NFLOW_ERR_IO;
  }

  if (!gw->pool_started) {
    gw->pool_stop = false;
    for (size_t i = 0; i < NFLOW_POOL_WORKERS; i++) {
      nflow_thread_create(&gw->workers[i], pool_worker, gw);
    }
    gw->pool_started = true;
  }

  gw->listen_fd = fd;
  atomic_store(&gw->running, true);
  while (atomic_load(&gw->running)) {
    struct sockaddr_storage cli;
    nflow_socklen_t clen = sizeof(cli);
    int cfd = (int)accept(fd, (struct sockaddr *)&cli, &clen);
    if (cfd < 0) {
      if (!atomic_load(&gw->running)) {
        break;
      }
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    nflow_mutex_lock(&gw->q_mu);
    if (gw->q_count < NFLOW_POOL_QUEUE) {
      gw->q_fds[gw->q_tail] = cfd;
      gw->q_tail = (gw->q_tail + 1) % NFLOW_POOL_QUEUE;
      gw->q_count++;
      nflow_cond_signal(&gw->q_not_empty);
      nflow_mutex_unlock(&gw->q_mu);
    } else {
      nflow_mutex_unlock(&gw->q_mu);
      const char *busy = "{\"error\":{\"message\":\"server overloaded\"}}";
      nflow_http_send_response(cfd, 503, "Service Unavailable", "application/json", NULL, busy, strlen(busy));
      nflow_close_sock(cfd);
    }
  }
  return NFLOW_OK;
}
