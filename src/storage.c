#include "storage.h"

#include <stdlib.h>

#ifdef NFLOW_USE_SQLITE
#include <sqlite3.h>
#include <stdio.h>
#include "compat_thread.h"

struct nflow_storage {
  sqlite3 *db;
  nflow_mutex_t mu;
};

nflow_status_t nflow_storage_open(const char *db_path, nflow_storage_t **out) {
  if (!db_path || db_path[0] == '\0' || !out) {
    return NFLOW_ERR_INVALID;
  }
  nflow_storage_t *s = (nflow_storage_t *)calloc(1, sizeof(*s));
  if (!s) return NFLOW_ERR_NOMEM;
  if (sqlite3_open(db_path, &s->db) != SQLITE_OK) {
    if (s->db) sqlite3_close(s->db);
    free(s);
    return NFLOW_ERR_IO;
  }
  nflow_mutex_init(&s->mu);
  const char *ddl =
      "PRAGMA journal_mode=WAL;"
      "CREATE TABLE IF NOT EXISTS traces ("
      "id INTEGER PRIMARY KEY AUTOINCREMENT,"
      "ts INTEGER, endpoint TEXT, model TEXT, provider TEXT,"
      "cache TEXT, status INTEGER, latency_ms REAL,"
      "prompt_tokens INTEGER, completion_tokens INTEGER,"
      "cost_usd REAL, preview TEXT);";
  char *err = NULL;
  if (sqlite3_exec(s->db, ddl, NULL, NULL, &err) != SQLITE_OK) {
    sqlite3_free(err);
    nflow_storage_close(s);
    return NFLOW_ERR_IO;
  }
  *out = s;
  return NFLOW_OK;
}

void nflow_storage_close(nflow_storage_t *st) {
  if (!st) return;
  if (st->db) sqlite3_close(st->db);
  nflow_mutex_destroy(&st->mu);
  free(st);
}

void nflow_storage_save_trace(nflow_storage_t *st, const nflow_trace_t *tr) {
  if (!st || !st->db || !tr) return;
  const char *sql =
      "INSERT INTO traces(ts,endpoint,model,provider,cache,status,latency_ms,"
      "prompt_tokens,completion_tokens,cost_usd,preview) VALUES(?,?,?,?,?,?,?,?,?,?,?);";
  nflow_mutex_lock(&st->mu);
  sqlite3_stmt *stmt = NULL;
  if (sqlite3_prepare_v2(st->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
    sqlite3_bind_int64(stmt, 1, tr->timestamp_ms);
    sqlite3_bind_text(stmt, 2, tr->endpoint, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, tr->model, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, tr->provider, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, nflow_cache_status_str(tr->cache_status), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 6, tr->http_status);
    sqlite3_bind_double(stmt, 7, tr->latency_ms);
    sqlite3_bind_int(stmt, 8, (int)tr->prompt_tokens);
    sqlite3_bind_int(stmt, 9, (int)tr->completion_tokens);
    sqlite3_bind_double(stmt, 10, tr->est_cost_usd);
    sqlite3_bind_text(stmt, 11, tr->prompt_preview, -1, SQLITE_TRANSIENT);
    (void)sqlite3_step(stmt);
    sqlite3_finalize(stmt);
  }
  nflow_mutex_unlock(&st->mu);
}

uint64_t nflow_storage_trace_count(nflow_storage_t *st) {
  if (!st || !st->db) return 0;
  uint64_t cnt = 0;
  nflow_mutex_lock(&st->mu);
  sqlite3_stmt *stmt = NULL;
  if (sqlite3_prepare_v2(st->db, "SELECT COUNT(*) FROM traces;", -1, &stmt, NULL) == SQLITE_OK) {
    if (sqlite3_step(stmt) == SQLITE_ROW) {
      cnt = (uint64_t)sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);
  }
  nflow_mutex_unlock(&st->mu);
  return cnt;
}

bool nflow_storage_is_enabled(const nflow_storage_t *st) {
  return st != NULL && st->db != NULL;
}

#else

struct nflow_storage {
  int unused;
};

nflow_status_t nflow_storage_open(const char *db_path, nflow_storage_t **out) {
  (void)db_path;
  if (out) *out = NULL;
  return NFLOW_ERR_NOT_FOUND;
}

void nflow_storage_close(nflow_storage_t *st) { (void)st; }
void nflow_storage_save_trace(nflow_storage_t *st, const nflow_trace_t *tr) {
  (void)st;
  (void)tr;
}
uint64_t nflow_storage_trace_count(nflow_storage_t *st) {
  (void)st;
  return 0;
}
bool nflow_storage_is_enabled(const nflow_storage_t *st) {
  (void)st;
  return false;
}

#endif

#include "http.h"
#include "json.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

int nflow_storage_format_trace_nbase_json(
    uint64_t trace_id,
    const nflow_trace_t *tr,
    char *out_buf,
    size_t out_cap) {
  if (!tr || !out_buf || out_cap == 0) {
    return -1;
  }
  char esc_prev[512];
  char esc_ep[256];
  char esc_model[192];
  char esc_prov[192];
  if (!nflow_json_escape_exact(tr->prompt_preview, esc_prev, sizeof(esc_prev)) ||
      !nflow_json_escape_exact(tr->endpoint, esc_ep, sizeof(esc_ep)) ||
      !nflow_json_escape_exact(tr->model, esc_model, sizeof(esc_model)) ||
      !nflow_json_escape_exact(tr->provider, esc_prov, sizeof(esc_prov))) {
    return -1;
  }
  const double lat_ms = isfinite(tr->latency_ms) ? tr->latency_ms : 0.0;
  const double cost_usd = isfinite(tr->est_cost_usd) ? tr->est_cost_usd : 0.0;
  /* Use high-bit namespace IDs so trace docs never collide with semantic cache entries. */
  uint64_t doc_id = (0xF100000000000000ULL) | (trace_id & 0x00FFFFFFFFFFFFFFULL);
  int n = snprintf(
      out_buf,
      out_cap,
      "{\"id\":%llu,\"text\":\"nflow trace %s %s %s %s\","
      "\"meta\":{\"kind\":\"nflow_trace\",\"endpoint\":\"%s\",\"model\":\"%s\","
      "\"provider\":\"%s\",\"cache\":\"%s\",\"status\":%d,"
      "\"latency_ms\":%.3f,\"prompt_tokens\":%u,\"completion_tokens\":%u,"
      "\"cost_usd\":%.6f,\"ts\":%lld}}",
      (unsigned long long)doc_id,
      esc_model,
      esc_prov,
      nflow_cache_status_str(tr->cache_status),
      esc_prev,
      esc_ep,
      esc_model,
      esc_prov,
      nflow_cache_status_str(tr->cache_status),
      tr->http_status,
      lat_ms,
      tr->prompt_tokens,
      tr->completion_tokens,
      cost_usd,
      (long long)tr->timestamp_ms);
  if (n <= 0 || (size_t)n >= out_cap) {
    out_buf[0] = '\0';
    return -1;
  }
  return n;
}

/* Persists a redacted trace record directly into nbase (searchable via BM25/metadata in nbase Studio). */
void nflow_storage_save_trace_nbase(const nflow_config_t *cfg, uint64_t trace_id, const nflow_trace_t *tr) {
  if (!cfg || !tr || !cfg->enable_semantic_cache || cfg->nbase_host[0] == '\0' || cfg->nbase_port == 0) {
    return;
  }
  char body[2048];
  int n = nflow_storage_format_trace_nbase_json(trace_id, tr, body, sizeof(body));
  if (n <= 0) {
    return;
  }
  nflow_http_response_t res;
  memset(&res, 0, sizeof(res));
  (void)nflow_http_request(
      cfg->nbase_host,
      cfg->nbase_port,
      "POST",
      "/api/vectors",
      NULL,
      cfg->nbase_api_key,
      "application/json",
      body,
      (size_t)n,
      1500,
      &res);
  nflow_http_response_free(&res);
}

nflow_status_t nflow_storage_search_traces_nbase(
    const nflow_config_t *cfg,
    const char *query,
    uint32_t k,
    char **out_json,
    size_t *out_len) {
  if (!cfg || !query || query[0] == '\0' || !out_json || !out_len) {
    return NFLOW_ERR_INVALID;
  }
  *out_json = NULL;
  *out_len = 0;
  if (cfg->nbase_host[0] == '\0' || cfg->nbase_port == 0) {
    return NFLOW_ERR_UPSTREAM;
  }
  char esc_q[512];
  if (!nflow_json_escape_exact(query, esc_q, sizeof(esc_q))) {
    return NFLOW_ERR_INVALID;
  }
  char body[768];
  int n = snprintf(
      body,
      sizeof(body),
      "{\"query\":\"%s\",\"k\":%u,\"include_meta\":true,\"include_text\":true}",
      esc_q,
      (unsigned int)(k > 0 && k <= 100 ? k : 20));
  if (n <= 0 || (size_t)n >= sizeof(body)) {
    return NFLOW_ERR_INVALID;
  }
  nflow_http_response_t res;
  memset(&res, 0, sizeof(res));
  nflow_status_t st = nflow_http_request(
      cfg->nbase_host,
      cfg->nbase_port,
      "POST",
      "/api/search/text",
      NULL,
      cfg->nbase_api_key,
      "application/json",
      body,
      (size_t)n,
      3000,
      &res);
  if (st != NFLOW_OK || res.status_code != 200 || !res.body) {
    nflow_http_response_free(&res);
    return NFLOW_ERR_UPSTREAM;
  }
  *out_json = res.body;
  *out_len = res.body_len;
  return NFLOW_OK;
}
