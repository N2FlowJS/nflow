#ifndef NFLOW_CACHE_H
#define NFLOW_CACHE_H

#include "nflow.h"

#include "compat_thread.h"

typedef struct {
  uint64_t key_hash;
  char model[96];
  char *response_body;
  size_t response_len;
  int64_t created_ms;
  int64_t expires_ms;
  uint64_t hits;
  bool used;
} nflow_cache_entry_t;

typedef struct {
  nflow_cache_entry_t entries[NFLOW_MAX_CACHE_ENTRIES];
  size_t max_entries;
  uint32_t ttl_sec;
  nflow_mutex_t mu;
} nflow_cache_t;

void nflow_cache_init(nflow_cache_t *c, size_t max_entries, uint32_t ttl_sec);
void nflow_cache_destroy(nflow_cache_t *c);
void nflow_cache_clear(nflow_cache_t *c);
size_t nflow_cache_count(nflow_cache_t *c);

uint64_t nflow_cache_hash_request(const char *model, const char *body, size_t body_len);

/* Caller frees *out_body on hit. */
bool nflow_cache_get_exact(
    nflow_cache_t *c,
    uint64_t key_hash,
    const char *model,
    int64_t now_ms,
    char **out_body,
    size_t *out_len);

void nflow_cache_put_exact(
    nflow_cache_t *c,
    uint64_t key_hash,
    const char *model,
    const char *body,
    size_t body_len,
    int64_t now_ms);

/* Semantic cache lookup/store via nbased HTTP API (POST /api/search, POST /api/vectors). */
bool nflow_cache_semantic_get(
    const nflow_config_t *cfg,
    const float *embedding,
    size_t dim,
    const char *model,
    char **out_body,
    size_t *out_len);

void nflow_cache_semantic_put(
    const nflow_config_t *cfg,
    uint64_t doc_id,
    const float *embedding,
    size_t dim,
    const char *model,
    const char *prompt_preview,
    const char *response_body);

#endif /* NFLOW_CACHE_H */
