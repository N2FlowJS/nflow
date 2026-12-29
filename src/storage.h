#ifndef NFLOW_STORAGE_H
#define NFLOW_STORAGE_H

#include "nflow.h"

typedef struct nflow_storage nflow_storage_t;

nflow_status_t nflow_storage_open(const char *db_path, nflow_storage_t **out);
void nflow_storage_close(nflow_storage_t *st);
void nflow_storage_save_trace(nflow_storage_t *st, const nflow_trace_t *tr);
int nflow_storage_format_trace_nbase_json(
    uint64_t trace_id,
    const nflow_trace_t *tr,
    char *out_buf,
    size_t out_cap);
void nflow_storage_save_trace_nbase(const nflow_config_t *cfg, uint64_t trace_id, const nflow_trace_t *tr);
nflow_status_t nflow_storage_search_traces_nbase(
    const nflow_config_t *cfg,
    const char *query,
    uint32_t k,
    char **out_json,
    size_t *out_len);
uint64_t nflow_storage_trace_count(nflow_storage_t *st);
bool nflow_storage_is_enabled(const nflow_storage_t *st);

#endif /* NFLOW_STORAGE_H */
