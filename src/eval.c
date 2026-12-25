#include "eval.h"

#include <stdio.h>
#include <string.h>

void nflow_prompts_init(nflow_prompt_store_t *s) {
  memset(s, 0, sizeof(*s));
  pthread_mutex_init(&s->mu, NULL);
}

void nflow_prompts_destroy(nflow_prompt_store_t *s) {
  pthread_mutex_destroy(&s->mu);
}

nflow_status_t nflow_prompts_put(
    nflow_prompt_store_t *s,
    const char *name,
    const char *system_prompt,
    const char *user_template,
    nflow_prompt_t *out) {
  if (!s || !name || name[0] == '\0') {
    return NFLOW_ERR_INVALID;
  }
  pthread_mutex_lock(&s->mu);
  uint32_t next_ver = 1;
  for (size_t i = 0; i < s->count; i++) {
    if (strcmp(s->prompts[i].name, name) == 0 && s->prompts[i].version >= next_ver) {
      next_ver = s->prompts[i].version + 1;
    }
  }
  if (s->count >= NFLOW_MAX_PROMPTS) {
    pthread_mutex_unlock(&s->mu);
    return NFLOW_ERR_FULL;
  }
  nflow_prompt_t *dst = &s->prompts[s->count++];
  memset(dst, 0, sizeof(*dst));
  strncpy(dst->name, name, sizeof(dst->name) - 1);
  dst->version = next_ver;
  if (system_prompt) {
    strncpy(dst->system_prompt, system_prompt, sizeof(dst->system_prompt) - 1);
  }
  if (user_template) {
    strncpy(dst->user_template, user_template, sizeof(dst->user_template) - 1);
  }
  dst->created_at_ms = nflow_now_ms();
  if (out) {
    *out = *dst;
  }
  pthread_mutex_unlock(&s->mu);
  return NFLOW_OK;
}

size_t nflow_prompts_list(nflow_prompt_store_t *s, nflow_prompt_t *out, size_t max_items) {
  if (!s || !out || max_items == 0) {
    return 0;
  }
  pthread_mutex_lock(&s->mu);
  size_t n = s->count < max_items ? s->count : max_items;
  for (size_t i = 0; i < n; i++) {
    out[i] = s->prompts[s->count - 1 - i];
  }
  pthread_mutex_unlock(&s->mu);
  return n;
}

void nflow_eval_grade(
    const nflow_eval_case_t *tc,
    int http_status,
    double latency_ms,
    nflow_cache_status_t cache_status,
    const char *response_text,
    nflow_eval_result_t *out) {
  memset(out, 0, sizeof(*out));
  snprintf(out->case_id, sizeof(out->case_id), "%s", tc->case_id);
  out->http_status = http_status;
  out->latency_ms = latency_ms;
  out->cache_status = cache_status;
  if (response_text) {
    strncpy(out->response_preview, response_text, sizeof(out->response_preview) - 1);
  }

  if (http_status < 200 || http_status >= 300) {
    snprintf(out->reason, sizeof(out->reason), "HTTP %d from gateway", http_status);
    out->passed = false;
    return;
  }
  const char *txt = response_text ? response_text : "";
  if (tc->expected_exact[0] != '\0' && strcmp(txt, tc->expected_exact) != 0) {
    snprintf(out->reason, sizeof(out->reason), "Exact match failed");
    out->passed = false;
    return;
  }
  if (tc->expected_contains[0] != '\0' && strstr(txt, tc->expected_contains) == NULL) {
    snprintf(out->reason, sizeof(out->reason), "Missing substring: %.80s", tc->expected_contains);
    out->passed = false;
    return;
  }
  if (tc->expected_not_contains[0] != '\0' && strstr(txt, tc->expected_not_contains) != NULL) {
    snprintf(out->reason, sizeof(out->reason), "Forbidden substring found: %.80s", tc->expected_not_contains);
    out->passed = false;
    return;
  }
  if (tc->max_latency_ms > 0.0 && latency_ms > tc->max_latency_ms) {
    snprintf(out->reason, sizeof(out->reason), "Latency %.1fms > %.1fms", latency_ms, tc->max_latency_ms);
    out->passed = false;
    return;
  }
  strncpy(out->reason, "OK", sizeof(out->reason) - 1);
  out->passed = true;
}

bool nflow_prompts_get_latest(nflow_prompt_store_t *s, const char *name, nflow_prompt_t *out) {
  if (!s || !name || name[0] == '\0' || !out) {
    return false;
  }
  bool found = false;
  uint32_t best_ver = 0;
  pthread_mutex_lock(&s->mu);
  for (size_t i = 0; i < s->count; i++) {
    if (strcmp(s->prompts[i].name, name) == 0 && s->prompts[i].version >= best_ver) {
      *out = s->prompts[i];
      best_ver = s->prompts[i].version;
      found = true;
    }
  }
  pthread_mutex_unlock(&s->mu);
  return found;
}
