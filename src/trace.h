#ifndef NFLOW_TRACE_H
#define NFLOW_TRACE_H

#include "nflow.h"

#include "compat_thread.h"

typedef struct {
  nflow_trace_t items[NFLOW_MAX_TRACES];
  size_t head;
  size_t count;
  uint64_t next_id;
  uint64_t total_requests;
  uint64_t cache_hits_exact;
  uint64_t cache_hits_semantic;
  uint64_t cache_misses;
  uint64_t upstream_errors;
  uint64_t rate_limited;
  uint64_t total_prompt_tokens;
  uint64_t total_completion_tokens;
  double total_cost_usd;
  char log_path[256];
  nflow_mutex_t mu;
} nflow_tracer_t;

void nflow_tracer_init(nflow_tracer_t *t, const char *log_path);
void nflow_tracer_destroy(nflow_tracer_t *t);
void nflow_tracer_clear(nflow_tracer_t *t);
void nflow_tracer_bump_rate_limited(nflow_tracer_t *t);
void nflow_tracer_record(nflow_tracer_t *t, const nflow_trace_t *tr);
void nflow_tracer_get_stats(nflow_tracer_t *t, size_t cache_entries, nflow_stats_t *out);
size_t nflow_tracer_recent_filtered(
    nflow_tracer_t *t,
    const char *cache_filter,
    const char *model_filter,
    nflow_trace_t *out,
    size_t max_items);
size_t nflow_tracer_format_prometheus(nflow_tracer_t *t, size_t cache_entries, char *buf, size_t cap);

#endif /* NFLOW_TRACE_H */
