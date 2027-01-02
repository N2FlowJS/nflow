#include "trace.h"
#include "json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void nflow_tracer_init(nflow_tracer_t *t, const char *log_path) {
  if (!t) {
    return;
  }
  memset(t, 0, sizeof(*t));
  t->next_id = 1;
  if (log_path && log_path[0] != '\0') {
    strncpy(t->log_path, log_path, sizeof(t->log_path) - 1);
  }
  nflow_mutex_init(&t->mu);
}

void nflow_tracer_destroy(nflow_tracer_t *t) {
  if (!t) {
    return;
  }
  nflow_mutex_destroy(&t->mu);
}

void nflow_tracer_clear(nflow_tracer_t *t) {
  if (!t) {
    return;
  }
  nflow_mutex_lock(&t->mu);
  memset(t->items, 0, sizeof(t->items));
  t->head = 0;
  t->count = 0;
  t->next_id = 1;
  t->total_requests = 0;
  t->cache_hits_exact = 0;
  t->cache_hits_semantic = 0;
  t->cache_misses = 0;
  t->upstream_errors = 0;
  t->rate_limited = 0;
  t->total_prompt_tokens = 0;
  t->total_completion_tokens = 0;
  t->total_cost_usd = 0.0;
  nflow_mutex_unlock(&t->mu);
}

static int cmp_double(const void *a, const void *b) {
  double da = *(const double *)a;
  double db = *(const double *)b;
  if (da < db) return -1;
  if (da > db) return 1;
  return 0;
}

void nflow_tracer_bump_rate_limited(nflow_tracer_t *t) {
  if (!t) {
    return;
  }
  nflow_mutex_lock(&t->mu);
  t->rate_limited++;
  nflow_mutex_unlock(&t->mu);
}

void nflow_tracer_record(nflow_tracer_t *t, const nflow_trace_t *tr) {
  if (!t || !tr) {
    return;
  }
  nflow_mutex_lock(&t->mu);
  nflow_trace_t entry = *tr;
  if (!isfinite(entry.latency_ms) || entry.latency_ms < 0.0) {
    entry.latency_ms = 0.0;
  }
  if (!isfinite(entry.est_cost_usd) || entry.est_cost_usd < 0.0) {
    entry.est_cost_usd = 0.0;
  }
  entry.id = t->next_id++;
  t->items[t->head] = entry;
  t->head = (t->head + 1) % NFLOW_MAX_TRACES;
  if (t->count < NFLOW_MAX_TRACES) {
    t->count++;
  }
  t->total_requests++;
  if (entry.cache_status == NFLOW_CACHE_HIT_EXACT) {
    t->cache_hits_exact++;
  } else if (entry.cache_status == NFLOW_CACHE_HIT_SEMANTIC) {
    t->cache_hits_semantic++;
  } else if (entry.cache_status == NFLOW_CACHE_MISS) {
    t->cache_misses++;
  }
  if (entry.http_status >= 500 || entry.http_status == 0) {
    t->upstream_errors++;
  }
  t->total_prompt_tokens += entry.prompt_tokens;
  t->total_completion_tokens += entry.completion_tokens;
  t->total_cost_usd += entry.est_cost_usd;

  if (t->log_path[0] != '\0') {
    FILE *fp = fopen(t->log_path, "a");
    if (fp) {
      char esc_ep[256];
      char esc_model[256];
      char esc_prov[192];
      char esc_preview[400];
      nflow_json_escape(entry.endpoint, esc_ep, sizeof(esc_ep));
      nflow_json_escape(entry.model, esc_model, sizeof(esc_model));
      nflow_json_escape(entry.provider, esc_prov, sizeof(esc_prov));
      nflow_json_escape(entry.prompt_preview, esc_preview, sizeof(esc_preview));
      fprintf(
          fp,
          "{\"id\":%llu,\"ts\":%lld,\"endpoint\":\"%s\",\"model\":\"%s\","
          "\"provider\":\"%s\",\"cache\":\"%s\",\"status\":%d,\"latency_ms\":%.3f,"
          "\"prompt_tokens\":%u,\"completion_tokens\":%u,\"cost_usd\":%.6f,\"preview\":\"%s\"}\n",
          (unsigned long long)entry.id,
          (long long)entry.timestamp_ms,
          esc_ep,
          esc_model,
          esc_prov,
          nflow_cache_status_str(entry.cache_status),
          entry.http_status,
          entry.latency_ms,
          entry.prompt_tokens,
          entry.completion_tokens,
          entry.est_cost_usd,
          esc_preview);
      fclose(fp);
    }
  }
  nflow_mutex_unlock(&t->mu);
}

void nflow_tracer_get_stats(nflow_tracer_t *t, size_t cache_entries, nflow_stats_t *out) {
  if (!out) {
    return;
  }
  memset(out, 0, sizeof(*out));
  if (!t) {
    return;
  }
  nflow_mutex_lock(&t->mu);
  out->total_requests = t->total_requests;
  out->cache_hits_exact = t->cache_hits_exact;
  out->cache_hits_semantic = t->cache_hits_semantic;
  out->cache_misses = t->cache_misses;
  out->upstream_errors = t->upstream_errors;
  out->rate_limited = t->rate_limited;
  out->total_prompt_tokens = t->total_prompt_tokens;
  out->total_completion_tokens = t->total_completion_tokens;
  out->total_cost_usd = t->total_cost_usd;
  out->cache_entries = cache_entries;
  out->trace_count = t->count;

  if (t->count > 0) {
    double lats[NFLOW_MAX_TRACES];
    double sum = 0.0;
    for (size_t i = 0; i < t->count; i++) {
      lats[i] = t->items[i].latency_ms;
      sum += lats[i];
    }
    out->avg_latency_ms = sum / (double)t->count;
    qsort(lats, t->count, sizeof(double), cmp_double);
    out->min_latency_ms = lats[0];
    out->max_latency_ms = lats[t->count - 1];
    size_t idx95 = (size_t)((double)(t->count - 1) * 0.95);
    out->p95_latency_ms = lats[idx95];
  }
  nflow_mutex_unlock(&t->mu);
}

size_t nflow_tracer_recent_filtered(
    nflow_tracer_t *t,
    const char *cache_filter,
    const char *model_filter,
    nflow_trace_t *out,
    size_t max_items) {
  if (!t || !out || max_items == 0) {
    return 0;
  }
  nflow_mutex_lock(&t->mu);
  size_t found = 0;
  for (size_t i = 0; i < t->count && found < max_items; i++) {
    size_t pos = (t->head + NFLOW_MAX_TRACES - 1 - i) % NFLOW_MAX_TRACES;
    const nflow_trace_t *it = &t->items[pos];
    if (cache_filter && cache_filter[0] != '\0' &&
        strcmp(nflow_cache_status_str(it->cache_status), cache_filter) != 0) {
      continue;
    }
    if (model_filter && model_filter[0] != '\0' &&
        strstr(it->model, model_filter) == NULL) {
      continue;
    }
    out[found++] = *it;
  }
  nflow_mutex_unlock(&t->mu);
  return found;
}

size_t nflow_tracer_format_prometheus(nflow_tracer_t *t, size_t cache_entries, char *buf, size_t cap) {
  if (!t || !buf || cap == 0) {
    return 0;
  }
  nflow_stats_t s;
  nflow_tracer_get_stats(t, cache_entries, &s);
  double safe_cost = isfinite(s.total_cost_usd) ? s.total_cost_usd : 0.0;
  double safe_avg = isfinite(s.avg_latency_ms) ? s.avg_latency_ms : 0.0;
  double safe_min = isfinite(s.min_latency_ms) ? s.min_latency_ms : 0.0;
  double safe_max = isfinite(s.max_latency_ms) ? s.max_latency_ms : 0.0;
  double safe_p95 = isfinite(s.p95_latency_ms) ? s.p95_latency_ms : 0.0;
  int n = snprintf(
      buf,
      cap,
      "# HELP nflow_requests_total Total AI gateway requests handled.\n"
      "# TYPE nflow_requests_total counter\n"
      "nflow_requests_total %llu\n"
      "# HELP nflow_cache_hits_total Cache hits by tier.\n"
      "# TYPE nflow_cache_hits_total counter\n"
      "nflow_cache_hits_total{tier=\"exact\"} %llu\n"
      "nflow_cache_hits_total{tier=\"semantic\"} %llu\n"
      "# HELP nflow_cache_misses_total Cache misses.\n"
      "# TYPE nflow_cache_misses_total counter\n"
      "nflow_cache_misses_total %llu\n"
      "# HELP nflow_upstream_errors_total Upstream errors.\n"
      "# TYPE nflow_upstream_errors_total counter\n"
      "nflow_upstream_errors_total %llu\n"
      "# HELP nflow_rate_limited_total Requests rejected by rate limiter.\n"
      "# TYPE nflow_rate_limited_total counter\n"
      "nflow_rate_limited_total %llu\n"
      "# HELP nflow_tokens_total Total tokens processed.\n"
      "# TYPE nflow_tokens_total counter\n"
      "nflow_tokens_total{type=\"prompt\"} %llu\n"
      "nflow_tokens_total{type=\"completion\"} %llu\n"
      "# HELP nflow_cost_usd_total Estimated upstream cost in USD.\n"
      "# TYPE nflow_cost_usd_total counter\n"
      "nflow_cost_usd_total %.6f\n"
      "# HELP nflow_latency_ms_avg Rolling average request latency in ms.\n"
      "# TYPE nflow_latency_ms_avg gauge\n"
      "nflow_latency_ms_avg %.3f\n"
      "# HELP nflow_latency_ms_min Rolling minimum request latency in ms.\n"
      "# TYPE nflow_latency_ms_min gauge\n"
      "nflow_latency_ms_min %.3f\n"
      "# HELP nflow_latency_ms_max Rolling maximum request latency in ms.\n"
      "# TYPE nflow_latency_ms_max gauge\n"
      "nflow_latency_ms_max %.3f\n"
      "# HELP nflow_latency_ms_p95 Rolling p95 request latency in ms.\n"
      "# TYPE nflow_latency_ms_p95 gauge\n"
      "nflow_latency_ms_p95 %.3f\n"
      "# HELP nflow_cache_entries Current exact cache entries.\n"
      "# TYPE nflow_cache_entries gauge\n"
      "nflow_cache_entries %llu\n",
      (unsigned long long)s.total_requests,
      (unsigned long long)s.cache_hits_exact,
      (unsigned long long)s.cache_hits_semantic,
      (unsigned long long)s.cache_misses,
      (unsigned long long)s.upstream_errors,
      (unsigned long long)s.rate_limited,
      (unsigned long long)s.total_prompt_tokens,
      (unsigned long long)s.total_completion_tokens,
      safe_cost,
      safe_avg,
      safe_min,
      safe_max,
      safe_p95,
      (unsigned long long)s.cache_entries);
  if (n <= 0) {
    buf[0] = '\0';
    return 0;
  }
  return ((size_t)n >= cap) ? (cap - 1) : (size_t)n;
}
