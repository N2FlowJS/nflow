#ifndef NFLOW_EVAL_H
#define NFLOW_EVAL_H

#include "nflow.h"

#include "compat_thread.h"

typedef struct {
  nflow_prompt_t prompts[NFLOW_MAX_PROMPTS];
  size_t count;
  nflow_mutex_t mu;
} nflow_prompt_store_t;

void nflow_prompts_init(nflow_prompt_store_t *s);
void nflow_prompts_destroy(nflow_prompt_store_t *s);
nflow_status_t nflow_prompts_put(
    nflow_prompt_store_t *s,
    const char *name,
    const char *system_prompt,
    const char *user_template,
    nflow_prompt_t *out);
size_t nflow_prompts_list(nflow_prompt_store_t *s, nflow_prompt_t *out, size_t max_items);
bool nflow_prompts_get_latest(nflow_prompt_store_t *s, const char *name, nflow_prompt_t *out);
size_t nflow_prompts_delete(nflow_prompt_store_t *s, const char *name);
nflow_status_t nflow_prompts_save_file(nflow_prompt_store_t *s, const char *path);
nflow_status_t nflow_prompts_load_file(nflow_prompt_store_t *s, const char *path);

/* Evaluates a single case response against expected assertions. */
void nflow_eval_grade(
    const nflow_eval_case_t *tc,
    int http_status,
    double latency_ms,
    nflow_cache_status_t cache_status,
    const char *response_text,
    nflow_eval_result_t *out);

#endif /* NFLOW_EVAL_H */
