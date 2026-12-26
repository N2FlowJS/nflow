#ifndef NFLOW_H
#define NFLOW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef NFLOW_VERSION_STR
#define NFLOW_VERSION_STR "0.0.0"
#endif

#define NFLOW_MAX_PROVIDERS 16
#define NFLOW_MAX_PROMPTS 64
#define NFLOW_MAX_TRACES 1024
#define NFLOW_MAX_CACHE_ENTRIES 512

typedef enum {
  NFLOW_OK = 0,
  NFLOW_ERR_INVALID = -1,
  NFLOW_ERR_NOMEM = -2,
  NFLOW_ERR_IO = -3,
  NFLOW_ERR_NOT_FOUND = -4,
  NFLOW_ERR_UPSTREAM = -5,
  NFLOW_ERR_FULL = -6
} nflow_status_t;

typedef enum {
  NFLOW_CACHE_MISS = 0,
  NFLOW_CACHE_HIT_EXACT = 1,
  NFLOW_CACHE_HIT_SEMANTIC = 2,
  NFLOW_CACHE_BYPASS = 3
} nflow_cache_status_t;

typedef struct {
  char name[64];
  char model_prefix[64];
  char host[128];
  uint16_t port;
  char base_path[64];
  char api_key[256];
  double cost_per_1k_prompt;
  double cost_per_1k_completion;
  bool is_default;
  bool use_tls;
  uint64_t req_count;
  uint64_t err_count;
  uint32_t consec_errors;
  int64_t open_until_ms;
} nflow_provider_t;

typedef struct {
  uint16_t listen_port;
  char bind_host[64];
  char nbase_host[128];
  uint16_t nbase_port;
  char nbase_api_key[256];
  double semantic_threshold;
  uint32_t cache_ttl_sec;
  uint32_t cache_max_entries;
  bool enable_exact_cache;
  bool enable_semantic_cache;
  nflow_provider_t providers[NFLOW_MAX_PROVIDERS];
  size_t provider_count;
  char trace_log_path[256];
  char storage_db_path[256];
  char prompts_file[256];
  char providers_file[256];
  char api_key[256];
  char embed_model[64];
  uint32_t upstream_timeout_ms;
  uint32_t rate_limit_rps;
  uint32_t cb_cooldown_sec;
  double daily_budget_usd;
  bool enable_pii_redact;
} nflow_config_t;

typedef struct {
  uint64_t id;
  int64_t timestamp_ms;
  char endpoint[64];
  char model[96];
  char provider[64];
  nflow_cache_status_t cache_status;
  int http_status;
  double latency_ms;
  uint32_t prompt_tokens;
  uint32_t completion_tokens;
  double est_cost_usd;
  char prompt_preview[160];
} nflow_trace_t;

typedef struct {
  uint64_t total_requests;
  uint64_t cache_hits_exact;
  uint64_t cache_hits_semantic;
  uint64_t cache_misses;
  uint64_t upstream_errors;
  uint64_t rate_limited;
  uint64_t total_prompt_tokens;
  uint64_t total_completion_tokens;
  double total_cost_usd;
  double avg_latency_ms;
  double min_latency_ms;
  double max_latency_ms;
  double p95_latency_ms;
  size_t cache_entries;
  size_t trace_count;
} nflow_stats_t;

typedef struct {
  char name[64];
  uint32_t version;
  char system_prompt[1024];
  char user_template[1024];
  int64_t created_at_ms;
} nflow_prompt_t;

typedef struct {
  char case_id[64];
  char model[64];
  char input[1024];
  char expected_contains[256];
  char expected_not_contains[256];
  char expected_exact[512];
  double max_latency_ms;
} nflow_eval_case_t;

typedef struct {
  char case_id[64];
  bool passed;
  int http_status;
  double latency_ms;
  nflow_cache_status_t cache_status;
  char reason[160];
  char response_preview[256];
} nflow_eval_result_t;

typedef struct nflow_gateway nflow_gateway_t;

/* Config helpers */
void nflow_config_init_default(nflow_config_t *cfg);
nflow_status_t nflow_config_add_provider(nflow_config_t *cfg, const nflow_provider_t *p);
nflow_status_t nflow_config_remove_provider(nflow_config_t *cfg, const char *name);
const nflow_provider_t *nflow_config_match_provider(const nflow_config_t *cfg, const char *model);
nflow_status_t nflow_config_load_env(nflow_config_t *cfg);
nflow_status_t nflow_config_load_file(nflow_config_t *cfg, const char *path);
nflow_status_t nflow_config_save_file(const nflow_config_t *cfg, const char *path);

/* Gateway lifecycle */
nflow_status_t nflow_gateway_create(const nflow_config_t *cfg, nflow_gateway_t **out_gw);
void nflow_gateway_destroy(nflow_gateway_t *gw);
nflow_status_t nflow_gateway_serve(nflow_gateway_t *gw);
void nflow_gateway_stop(nflow_gateway_t *gw);

/* Introspection & utilities */
const char *nflow_cache_status_str(nflow_cache_status_t st);
int64_t nflow_now_ms(void);
uint64_t nflow_fnv1a64(const void *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* NFLOW_H */
