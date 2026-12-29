#include "nflow.h"
#include "http.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

const char *nflow_cache_status_str(nflow_cache_status_t st) {
  switch (st) {
    case NFLOW_CACHE_HIT_EXACT:
      return "HIT-EXACT";
    case NFLOW_CACHE_HIT_SEMANTIC:
      return "HIT-SEMANTIC";
    case NFLOW_CACHE_BYPASS:
      return "BYPASS";
    case NFLOW_CACHE_MISS:
    default:
      return "MISS";
  }
}

int64_t nflow_now_ms(void) {
#ifdef _WIN32
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER ui;
  ui.LowPart = ft.dwLowDateTime;
  ui.HighPart = ft.dwHighDateTime;
  return (int64_t)((ui.QuadPart - 116444736000000000ULL) / 10000ULL);
#else
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
#endif
}

uint64_t nflow_fnv1a64(const void *data, size_t len) {
  const uint8_t *p = (const uint8_t *)data;
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0; i < len; i++) {
    h ^= (uint64_t)p[i];
    h *= 1099511628211ULL;
  }
  return h;
}

void nflow_config_init_default(nflow_config_t *cfg) {
  if (!cfg) {
    return;
  }
  memset(cfg, 0, sizeof(*cfg));
  cfg->listen_port = 8787;
  strncpy(cfg->bind_host, "127.0.0.1", sizeof(cfg->bind_host) - 1);
  strncpy(cfg->nbase_host, "127.0.0.1", sizeof(cfg->nbase_host) - 1);
  cfg->nbase_port = 1307;
  cfg->semantic_threshold = 0.92;
  cfg->cache_ttl_sec = 3600;
  cfg->cache_max_entries = 256;
  cfg->enable_exact_cache = true;
  cfg->enable_semantic_cache = false;
  cfg->upstream_timeout_ms = 30000;
  cfg->rate_limit_rps = 0;
  cfg->cb_cooldown_sec = 30;
  cfg->daily_budget_usd = 0.0;
  cfg->enable_pii_redact = true;
  strncpy(cfg->embed_model, "qwen3-embedding:0.6b", sizeof(cfg->embed_model) - 1);

  nflow_provider_t ollama;
  memset(&ollama, 0, sizeof(ollama));
  strncpy(ollama.name, "ollama", sizeof(ollama.name) - 1);
  strncpy(ollama.model_prefix, "", sizeof(ollama.model_prefix) - 1);
  strncpy(ollama.host, "127.0.0.1", sizeof(ollama.host) - 1);
  ollama.port = 11434;
  strncpy(ollama.base_path, "/v1", sizeof(ollama.base_path) - 1);
  ollama.cost_per_1k_prompt = 0.0;
  ollama.cost_per_1k_completion = 0.0;
  ollama.is_default = true;
  (void)nflow_config_add_provider(cfg, &ollama);
}

nflow_status_t nflow_config_add_provider(nflow_config_t *cfg, const nflow_provider_t *p) {
  if (!cfg || !p || cfg->provider_count >= NFLOW_MAX_PROVIDERS) {
    return NFLOW_ERR_FULL;
  }
  cfg->providers[cfg->provider_count++] = *p;
  return NFLOW_OK;
}

nflow_status_t nflow_config_remove_provider(nflow_config_t *cfg, const char *name) {
  if (!cfg || !name || name[0] == '\0') {
    return NFLOW_ERR_INVALID;
  }
  for (size_t i = 0; i < cfg->provider_count; i++) {
    if (strcmp(cfg->providers[i].name, name) == 0) {
      for (size_t j = i + 1; j < cfg->provider_count; j++) {
        cfg->providers[j - 1] = cfg->providers[j];
      }
      cfg->provider_count--;
      return NFLOW_OK;
    }
  }
  return NFLOW_ERR_NOT_FOUND;
}

const nflow_provider_t *nflow_config_match_provider(const nflow_config_t *cfg, const char *model) {
  if (!cfg || cfg->provider_count == 0) {
    return NULL;
  }
  const nflow_provider_t *fallback = &cfg->providers[0];
  size_t best_prefix_len = 0;
  const nflow_provider_t *best = NULL;

  for (size_t i = 0; i < cfg->provider_count; i++) {
    const nflow_provider_t *p = &cfg->providers[i];
    if (p->is_default) {
      fallback = p;
    }
    if (model && p->model_prefix[0] != '\0') {
      size_t plen = strlen(p->model_prefix);
      if (strncmp(model, p->model_prefix, plen) == 0 && plen > best_prefix_len) {
        best = p;
        best_prefix_len = plen;
      }
    }
  }
  return best ? best : fallback;
}

static bool parse_env_u32(const char *s, uint32_t min_v, uint32_t max_v, uint32_t *out) {
  if (!s || s[0] == '\0' || !isdigit((unsigned char)s[0])) {
    return false;
  }
  errno = 0;
  char *end = NULL;
  unsigned long val = strtoul(s, &end, 10);
  if (errno != 0 || !end || *end != '\0' || val < (unsigned long)min_v || val > (unsigned long)max_v) {
    return false;
  }
  *out = (uint32_t)val;
  return true;
}

nflow_status_t nflow_config_load_env(nflow_config_t *cfg) {
  if (!cfg) {
    return NFLOW_ERR_INVALID;
  }
  const char *port = getenv("NFLOW_PORT");
  uint32_t parsed_u32 = 0U;
  if (parse_env_u32(port, 1U, 65535U, &parsed_u32)) {
    cfg->listen_port = (uint16_t)parsed_u32;
  }
  const char *host = getenv("NFLOW_HOST");
  if (host && host[0] != '\0') {
    strncpy(cfg->bind_host, host, sizeof(cfg->bind_host) - 1);
  }
  const char *nbase_url = getenv("NFLOW_NBASE_URL");
  if (nbase_url && nbase_url[0] != '\0') {
    if (nflow_parse_http_url(nbase_url, cfg->nbase_host, sizeof(cfg->nbase_host), &cfg->nbase_port, NULL, 0)) {
      cfg->enable_semantic_cache = true;
    }
  }
  const char *nbase_key = getenv("NFLOW_NBASE_API_KEY");
  if (nbase_key && nbase_key[0] != '\0') {
    strncpy(cfg->nbase_api_key, nbase_key, sizeof(cfg->nbase_api_key) - 1);
  }
  const char *up = getenv("NFLOW_UPSTREAM_URL");
  if (up && up[0] != '\0' && cfg->provider_count > 0) {
    if (nflow_parse_http_url(
            up,
            cfg->providers[0].host,
            sizeof(cfg->providers[0].host),
            &cfg->providers[0].port,
            cfg->providers[0].base_path,
            sizeof(cfg->providers[0].base_path))) {
      cfg->providers[0].use_tls = (strncmp(up, "https://", 8) == 0);
    }
  }
  const char *log_path = getenv("NFLOW_TRACE_LOG");
  if (log_path && log_path[0] != '\0') {
    strncpy(cfg->trace_log_path, log_path, sizeof(cfg->trace_log_path) - 1);
  }
  const char *ak = getenv("NFLOW_API_KEY");
  if (ak && ak[0] != '\0') {
    strncpy(cfg->api_key, ak, sizeof(cfg->api_key) - 1);
  }
  const char *rl = getenv("NFLOW_RATE_LIMIT_RPS");
  if (parse_env_u32(rl, 1U, 1000000U, &parsed_u32)) {
    cfg->rate_limit_rps = parsed_u32;
  }
  const char *pf = getenv("NFLOW_PROMPTS_FILE");
  if (pf && pf[0] != '\0') {
    snprintf(cfg->prompts_file, sizeof(cfg->prompts_file), "%s", pf);
  }
  const char *dbp = getenv("NFLOW_DB_PATH");
  if (dbp && dbp[0] != '\0') {
    snprintf(cfg->storage_db_path, sizeof(cfg->storage_db_path), "%s", dbp);
  }
  const char *bdg = getenv("NFLOW_DAILY_BUDGET_USD");
  if (bdg && bdg[0] != '\0') {
    errno = 0;
    char *end = NULL;
    double dv = strtod(bdg, &end);
    if (errno == 0 && end && *end == '\0' && isfinite(dv) && dv > 0.0) {
      cfg->daily_budget_usd = dv;
    }
  }
  return NFLOW_OK;
}

static void trim_crlf(char *s) {
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
    s[--n] = '\0';
  }
}

/* Format per line: name|model_prefix|url|api_key|prompt_cost_1k|completion_cost_1k|default(0/1) */
static bool has_pipe_or_ctrl(const char *s) {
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

static bool parse_nonneg_double(const char *s, double max_v, double *out) {
  if (!s || s[0] == '\0' || !out) {
    return false;
  }
  errno = 0;
  char *end = NULL;
  double v = strtod(s, &end);
  if (errno == ERANGE || !end || end == s || *end != '\0' || !isfinite(v) || v < 0.0 || v > max_v) {
    return false;
  }
  *out = v;
  return true;
}

nflow_status_t nflow_config_load_file(nflow_config_t *cfg, const char *path) {
  if (!cfg || !path || path[0] == '\0') {
    return NFLOW_ERR_INVALID;
  }
  FILE *fp = fopen(path, "r");
  if (!fp) {
    return NFLOW_ERR_IO;
  }
  char line[1024];
  bool cleared_default = false;
  while (fgets(line, sizeof(line), fp) != NULL) {
    size_t raw_len = strlen(line);
    if (raw_len > 0 && line[raw_len - 1] != '\n' && !feof(fp)) {
      int ch;
      while ((ch = fgetc(fp)) != EOF && ch != '\n') {
      }
      continue;
    }
    trim_crlf(line);
    if (line[0] == '\0' || line[0] == '#') {
      continue;
    }
    char *fields[7] = {0};
    size_t fcount = 0;
    char *p = line;
    fields[fcount++] = p;
    while (*p != '\0' && fcount < 7) {
      if (*p == '|') {
        *p = '\0';
        fields[fcount++] = p + 1;
      }
      p++;
    }
    if (fcount < 3 || fields[0][0] == '\0') {
      continue;
    }
    nflow_provider_t prov;
    memset(&prov, 0, sizeof(prov));
    snprintf(prov.name, sizeof(prov.name), "%s", fields[0]);
    snprintf(prov.model_prefix, sizeof(prov.model_prefix), "%s", fields[1]);
    if (!nflow_parse_http_url(
            fields[2], prov.host, sizeof(prov.host), &prov.port, prov.base_path, sizeof(prov.base_path))) {
      continue;
    }
    prov.use_tls = (strncmp(fields[2], "https://", 8) == 0);
    if (prov.base_path[0] == '\0') {
      snprintf(prov.base_path, sizeof(prov.base_path), "/v1");
    }
    if (fcount >= 4) {
      snprintf(prov.api_key, sizeof(prov.api_key), "%s", fields[3]);
    }
    if (fcount >= 5 && fields[4][0] != '\0') {
      if (!parse_nonneg_double(fields[4], 1e6, &prov.cost_per_1k_prompt)) {
        continue;
      }
    }
    if (fcount >= 6 && fields[5][0] != '\0') {
      if (!parse_nonneg_double(fields[5], 1e6, &prov.cost_per_1k_completion)) {
        continue;
      }
    }
    if (fcount >= 7) {
      prov.is_default = (strcmp(fields[6], "1") == 0 || strcmp(fields[6], "true") == 0);
    }
    if (!cleared_default) {
      cfg->provider_count = 0;
      cleared_default = true;
    }
    (void)nflow_config_add_provider(cfg, &prov);
  }
  bool read_err = (ferror(fp) != 0);
  fclose(fp);
  if (read_err) {
    return NFLOW_ERR_IO;
  }
  snprintf(cfg->providers_file, sizeof(cfg->providers_file), "%s", path);
  return NFLOW_OK;
}

nflow_status_t nflow_config_save_file(const nflow_config_t *cfg, const char *path) {
  if (!cfg || !path || path[0] == '\0') {
    return NFLOW_ERR_INVALID;
  }
  for (size_t i = 0; i < cfg->provider_count; i++) {
    const nflow_provider_t *p = &cfg->providers[i];
    if (p->name[0] == '\0' || p->host[0] == '\0' || p->port == 0 ||
        has_pipe_or_ctrl(p->name) || has_pipe_or_ctrl(p->model_prefix) ||
        has_pipe_or_ctrl(p->host) || has_pipe_or_ctrl(p->base_path) ||
        has_pipe_or_ctrl(p->api_key) ||
        !isfinite(p->cost_per_1k_prompt) || p->cost_per_1k_prompt < 0.0 || p->cost_per_1k_prompt > 1e6 ||
        !isfinite(p->cost_per_1k_completion) || p->cost_per_1k_completion < 0.0 || p->cost_per_1k_completion > 1e6) {
      return NFLOW_ERR_INVALID;
    }
  }
  FILE *fp = fopen(path, "w");
  if (!fp) {
    return NFLOW_ERR_IO;
  }
  bool io_ok = (fprintf(fp, "# Generated by nflowd v%s\n", NFLOW_VERSION_STR) >= 0);
  for (size_t i = 0; io_ok && i < cfg->provider_count; i++) {
    const nflow_provider_t *p = &cfg->providers[i];
    bool is_ipv6 = (strchr(p->host, ':') != NULL && p->host[0] != '[');
    int nw = fprintf(
        fp,
        is_ipv6 ? "%s|%s|%s://[%s]:%u%s|%s|%.6f|%.6f|%d\n"
                : "%s|%s|%s://%s:%u%s|%s|%.6f|%.6f|%d\n",
        p->name,
        p->model_prefix,
        p->use_tls ? "https" : "http",
        p->host,
        (unsigned int)p->port,
        p->base_path,
        p->api_key,
        p->cost_per_1k_prompt,
        p->cost_per_1k_completion,
        p->is_default ? 1 : 0);
    if (nw < 0) {
      io_ok = false;
    }
  }
  if (ferror(fp) != 0) {
    io_ok = false;
  }
  if (fclose(fp) != 0) {
    io_ok = false;
  }
  return io_ok ? NFLOW_OK : NFLOW_ERR_IO;
}
