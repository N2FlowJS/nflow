#include "cache.h"
#include "http.h"
#include "json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void nflow_cache_init(nflow_cache_t *c, size_t max_entries, uint32_t ttl_sec) {
  if (!c) {
    return;
  }
  memset(c, 0, sizeof(*c));
  c->max_entries = (max_entries > 0 && max_entries <= NFLOW_MAX_CACHE_ENTRIES)
                       ? max_entries
                       : NFLOW_MAX_CACHE_ENTRIES;
  c->ttl_sec = ttl_sec;
  nflow_mutex_init(&c->mu);
}

void nflow_cache_destroy(nflow_cache_t *c) {
  if (!c) {
    return;
  }
  nflow_cache_clear(c);
  nflow_mutex_destroy(&c->mu);
}

void nflow_cache_clear(nflow_cache_t *c) {
  if (!c) {
    return;
  }
  nflow_mutex_lock(&c->mu);
  for (size_t i = 0; i < NFLOW_MAX_CACHE_ENTRIES; i++) {
    free(c->entries[i].response_body);
    c->entries[i].response_body = NULL;
    c->entries[i].response_len = 0;
    c->entries[i].used = false;
  }
  nflow_mutex_unlock(&c->mu);
}

size_t nflow_cache_count(nflow_cache_t *c) {
  if (!c) {
    return 0;
  }
  size_t count = 0;
  nflow_mutex_lock(&c->mu);
  for (size_t i = 0; i < c->max_entries; i++) {
    if (c->entries[i].used) {
      count++;
    }
  }
  nflow_mutex_unlock(&c->mu);
  return count;
}

uint64_t nflow_cache_hash_request(const char *model, const char *body, size_t body_len) {
  uint64_t h = nflow_fnv1a64(model ? model : "", model ? strlen(model) : 0);
  h ^= nflow_fnv1a64("|", 1);
  h ^= nflow_fnv1a64(body ? body : "", body_len);
  return h;
}

bool nflow_cache_get_exact(
    nflow_cache_t *c,
    uint64_t key_hash,
    const char *model,
    int64_t now_ms,
    char **out_body,
    size_t *out_len) {
  if (out_body) *out_body = NULL;
  if (out_len) *out_len = 0;
  if (!c || !out_body || !out_len) {
    return false;
  }
  bool hit = false;
  nflow_mutex_lock(&c->mu);
  for (size_t i = 0; i < c->max_entries; i++) {
    nflow_cache_entry_t *e = &c->entries[i];
    if (!e->used) {
      continue;
    }
    if (e->expires_ms > 0 && now_ms > e->expires_ms) {
      free(e->response_body);
      e->response_body = NULL;
      e->response_len = 0;
      e->used = false;
      continue;
    }
    if (e->key_hash == key_hash && strcmp(e->model, model ? model : "") == 0) {
      char *copy = (char *)malloc(e->response_len + 1);
      if (copy) {
        memcpy(copy, e->response_body, e->response_len);
        copy[e->response_len] = '\0';
        *out_body = copy;
        *out_len = e->response_len;
        e->hits++;
        hit = true;
      }
      break;
    }
  }
  nflow_mutex_unlock(&c->mu);
  return hit;
}

void nflow_cache_put_exact(
    nflow_cache_t *c,
    uint64_t key_hash,
    const char *model,
    const char *body,
    size_t body_len,
    int64_t now_ms) {
  if (!c || !body || body_len == 0 || body_len >= SIZE_MAX) {
    return;
  }
  char *copy = (char *)malloc(body_len + 1);
  if (!copy) {
    return;
  }
  memcpy(copy, body, body_len);
  copy[body_len] = '\0';

  const char *eff_model = model ? model : "";
  nflow_mutex_lock(&c->mu);
  size_t match_slot = SIZE_MAX;
  size_t free_slot = SIZE_MAX;
  size_t oldest_slot = 0;
  int64_t oldest = INT64_MAX;
  for (size_t i = 0; i < c->max_entries; i++) {
    nflow_cache_entry_t *e = &c->entries[i];
    if (e->used && e->expires_ms > 0 && now_ms > e->expires_ms) {
      free(e->response_body);
      e->response_body = NULL;
      e->response_len = 0;
      e->used = false;
    }
    if (e->used && e->key_hash == key_hash && strcmp(e->model, eff_model) == 0) {
      match_slot = i;
      break;
    }
    if (!e->used) {
      if (free_slot == SIZE_MAX) {
        free_slot = i;
      }
      continue;
    }
    if (e->created_ms < oldest) {
      oldest = e->created_ms;
      oldest_slot = i;
    }
  }
  size_t slot = (match_slot != SIZE_MAX) ? match_slot
              : (free_slot != SIZE_MAX)  ? free_slot
                                         : oldest_slot;
  nflow_cache_entry_t *dst = &c->entries[slot];
  free(dst->response_body);
  dst->key_hash = key_hash;
  strncpy(dst->model, eff_model, sizeof(dst->model) - 1);
  dst->model[sizeof(dst->model) - 1] = '\0';
  dst->response_body = copy;
  dst->response_len = body_len;
  dst->created_ms = now_ms;
  if (c->ttl_sec > 0) {
    const int64_t ttl_ms = (int64_t)c->ttl_sec * 1000LL;
    dst->expires_ms = (now_ms > INT64_MAX - ttl_ms) ? INT64_MAX : (now_ms + ttl_ms);
  } else {
    dst->expires_ms = 0;
  }
  dst->hits = 0;
  dst->used = true;
  nflow_mutex_unlock(&c->mu);
}

static bool append_json_vector(
    char *req,
    size_t cap,
    size_t *off,
    const float *embedding,
    size_t dim) {
  for (size_t i = 0; i < dim; i++) {
    double val = (double)embedding[i];
    if (!isfinite(val)) {
      return false;
    }
    if (!nflow_buf_append(req, cap, off, "%s%.6g", i > 0 ? "," : "", val)) {
      return false;
    }
  }
  return true;
}

bool nflow_cache_semantic_get(
    const nflow_config_t *cfg,
    const float *embedding,
    size_t dim,
    const char *model,
    char **out_body,
    size_t *out_len) {
  if (out_body) *out_body = NULL;
  if (out_len) *out_len = 0;
  if (!cfg || !cfg->enable_semantic_cache || !embedding || dim == 0 || !out_body || !out_len) {
    return false;
  }
  if (dim > (SIZE_MAX - 512U) / 24U) {
    return false;
  }
  size_t cap = dim * 24U + 512U;
  char *req = (char *)malloc(cap);
  if (!req) {
    return false;
  }
  size_t off = 0;
  bool built = nflow_buf_append(req, cap, &off, "{\"vector\":[") &&
               append_json_vector(req, cap, &off, embedding, dim) &&
               nflow_buf_append(req, cap, &off, "],\"k\":1,\"include_meta\":true}");
  if (!built) {
    free(req);
    return false;
  }

  nflow_http_response_t res;
  nflow_status_t st = nflow_http_request(
      cfg->nbase_host,
      cfg->nbase_port,
      "POST",
      "/api/search",
      NULL,
      cfg->nbase_api_key,
      "application/json",
      req,
      off,
      2000,
      &res);
  free(req);
  if (st != NFLOW_OK || res.status_code != 200 || !res.body) {
    nflow_http_response_free(&res);
    return false;
  }

  double distance = 99.0;
  bool has_dist = nflow_json_get_double(res.body, "distance", &distance);
  /* For cosine distance in nbase: similarity = 1.0 - distance */
  double similarity = has_dist ? (1.0 - distance) : 0.0;
  char cached_model[96] = {0};
  nflow_json_get_string(res.body, "model", cached_model, sizeof(cached_model));

  bool hit = false;
  if (similarity >= cfg->semantic_threshold &&
      (cached_model[0] == '\0' || !model || strcmp(cached_model, model) == 0)) {
    char *cached_resp = (char *)malloc(res.body_len + 1);
    if (cached_resp && nflow_json_get_string(res.body, "response", cached_resp, res.body_len + 1)) {
      *out_body = cached_resp;
      *out_len = strlen(cached_resp);
      hit = true;
    } else {
      free(cached_resp);
    }
  }
  nflow_http_response_free(&res);
  return hit;
}

void nflow_cache_semantic_put(
    const nflow_config_t *cfg,
    uint64_t doc_id,
    const float *embedding,
    size_t dim,
    const char *model,
    const char *prompt_preview,
    const char *response_body) {
  if (!cfg || !cfg->enable_semantic_cache || !embedding || dim == 0 || !response_body) {
    return;
  }
  const char *eff_model = model ? model : "";
  size_t mlen = strlen(eff_model);
  size_t rlen = strlen(response_body);
  if (dim > (SIZE_MAX - 1024U) / 24U || mlen > (SIZE_MAX - 1024U) / 6U ||
      rlen > (SIZE_MAX - 1024U) / 6U) {
    return;
  }
  size_t vec_bytes = dim * 24U;
  size_t esc_model_cap = mlen * 6U + 8U;
  size_t esc_resp_cap = rlen * 6U + 8U;
  char *esc_model = (char *)malloc(esc_model_cap);
  char *esc_resp = (char *)malloc(esc_resp_cap);
  char esc_prompt[512];
  if (!esc_model || !esc_resp) {
    free(esc_model);
    free(esc_resp);
    return;
  }
  nflow_json_escape(eff_model, esc_model, esc_model_cap);
  nflow_json_escape(response_body, esc_resp, esc_resp_cap);
  nflow_json_escape(prompt_preview ? prompt_preview : "", esc_prompt, sizeof(esc_prompt));

  size_t elen = strlen(esc_model) + strlen(esc_prompt) + strlen(esc_resp);
  if (vec_bytes > SIZE_MAX - 512U - elen) {
    free(esc_model);
    free(esc_resp);
    return;
  }
  size_t cap = vec_bytes + elen + 512U;
  char *req = (char *)malloc(cap);
  if (!req) {
    free(esc_model);
    free(esc_resp);
    return;
  }

  size_t off = 0;
  bool built =
      nflow_buf_append(req, cap, &off, "{\"id\":%llu,\"vector\":[", (unsigned long long)doc_id) &&
      append_json_vector(req, cap, &off, embedding, dim) &&
      nflow_buf_append(
          req,
          cap,
          &off,
          "],\"text\":\"%s\",\"meta\":{\"model\":\"%s\",\"response\":\"%s\"}}",
          esc_prompt,
          esc_model,
          esc_resp);
  free(esc_model);
  free(esc_resp);
  if (!built) {
    free(req);
    return;
  }

  nflow_http_response_t res;
  (void)nflow_http_request(
      cfg->nbase_host,
      cfg->nbase_port,
      "POST",
      "/api/vectors",
      NULL,
      cfg->nbase_api_key,
      "application/json",
      req,
      off,
      2000,
      &res);
  nflow_http_response_free(&res);
  free(req);
}
