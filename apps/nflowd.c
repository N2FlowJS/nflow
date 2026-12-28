#include "nflow.h"
#include "http.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#else
#include <signal.h>
#include <stdio.h>
#endif
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static nflow_gateway_t *g_gw = NULL;

#ifndef _WIN32
static void on_sig(int sig) {
  (void)sig;
  if (g_gw) {
    nflow_gateway_stop(g_gw);
  }
}
#endif

#ifdef _WIN32
static void win_redirect_logs(void) {
  const char *base = getenv("LOCALAPPDATA");
  char dir[512];
  char log_path[560];
  if (base && base[0]) {
    snprintf(dir, sizeof(dir), "%s\\nflow", base);
    CreateDirectoryA(dir, NULL);
    snprintf(dir, sizeof(dir), "%s\\nflow\\data", base);
    CreateDirectoryA(dir, NULL);
    snprintf(log_path, sizeof(log_path), "%s\\nflowd.log", dir);
  } else {
    snprintf(log_path, sizeof(log_path), "nflowd.log");
  }
  (void)freopen(log_path, "a", stdout);
  (void)freopen(log_path, "a", stderr);
}
#endif

static void print_usage(const char *prog) {
  printf(
      "nflowd v%s — Pure C11 AI Gateway, Semantic Cache & Eval Control Plane\n"
      "Usage: %s [options]\n"
      "  --port <port>               Listen port (default: 8787)\n"
      "  --host <ip>                 Bind IP (default: 127.0.0.1)\n"
      "  --config <path>             Load providers.conf (name|prefix|url|key|pcost|ccost|default)\n"
      "  --upstream <url>            Default OpenAI-compatible upstream (default: http://127.0.0.1:11434/v1)\n"
      "  --nbase-url <url>           Enable nbase semantic cache (e.g. http://127.0.0.1:1307)\n"
      "  --nbase-key <key>           Optional nbase X-API-Key header\n"
      "  --embed-model <name>        Embedding model for semantic cache (default: qwen3-embedding:0.6b)\n"
      "  --semantic-threshold <f>    Cosine similarity threshold 0..1 (default: 0.92)\n"
      "  --cache-ttl <sec>           Exact cache TTL in seconds (default: 3600)\n"
      "  --cache-max <n>             Max exact cache entries (default: 256)\n"
      "  --prompts-file <path>       Load/persist prompt registry to TSV file\n"
      "  --db-path <path>            SQLite WAL trace DB (when built with NFLOW_ENABLE_SQLITE)\n"
      "  --daily-budget-usd <f>      Daily spend cap in USD (0 = unlimited)\n"
      "  --no-pii-redact             Disable PII/secret redaction in traces\n"
      "  --rate-limit <rps>          Max requests/sec on /v1/* (0 = unlimited)\n"
      "  --timeout-ms <ms>           Upstream HTTP timeout (default: 30000)\n"
      "  --cb-cooldown <sec>         Circuit breaker cooldown (default: 30)\n"
      "  --trace-log <path>          Append JSONL request traces to file\n"
      "  --api-key <key>             Require Bearer/X-API-Key on /v1/* and /api/* writes\n"
      "  --no-exact-cache            Disable in-memory exact response cache\n"
      "  --service                   Run as a Windows Service (SCM)\n"
      "  --install-service           Install & start nflowd as a Windows Service (Admin)\n"
      "  --uninstall-service         Stop & remove the nflowd Windows Service (Admin)\n"
      "  -h, --help                  Show this help\n",
      NFLOW_VERSION_STR,
      prog);
}

static bool parse_u32_arg(const char *s, uint32_t min_v, uint32_t max_v, uint32_t *out) {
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

static bool parse_double_arg(const char *s, double min_v, double max_v, double *out) {
  if (!s || s[0] == '\0') {
    return false;
  }
  errno = 0;
  char *end = NULL;
  double val = strtod(s, &end);
  if (errno != 0 || !end || *end != '\0' || !isfinite(val) || val < min_v || val > max_v) {
    return false;
  }
  *out = val;
  return true;
}

static const char *next_opt_val(int *idx, int argc, char **argv) {
  if (*idx + 1 >= argc) {
    fprintf(stderr, "Missing value for %s\n", argv[*idx]);
    return NULL;
  }
  return argv[++(*idx)];
}

int main(int argc, char **argv) {
#ifdef _WIN32
  WSADATA wsa;
  (void)WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
      print_usage(argv[0]);
      return 0;
    }
  }

#ifdef _WIN32
  win_redirect_logs();
#endif

  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  (void)nflow_config_load_env(&cfg);

  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--port") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      uint32_t p = 0U;
      if (!v || !parse_u32_arg(v, 1U, 65535U, &p)) {
        if (v) fprintf(stderr, "Invalid --port (expected 1..65535): %s\n", v);
        return 1;
      }
      cfg.listen_port = (uint16_t)p;
    } else if (strcmp(argv[i], "--host") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v || v[0] == '\0') {
        if (v) fprintf(stderr, "Empty --host is not allowed\n");
        return 1;
      }
      snprintf(cfg.bind_host, sizeof(cfg.bind_host), "%s", v);
    } else if (strcmp(argv[i], "--config") == 0) {
      const char *cfg_path = next_opt_val(&i, argc, argv);
      if (!cfg_path) return 1;
      nflow_status_t lst = nflow_config_load_file(&cfg, cfg_path);
      if (lst != NFLOW_OK) {
        fprintf(stderr, "Warning: could not load config file '%s' (%d); using defaults and auto-saving on change.\n",
                cfg_path, (int)lst);
        snprintf(cfg.providers_file, sizeof(cfg.providers_file), "%s", cfg_path);
      }
    } else if (strcmp(argv[i], "--upstream") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v) return 1;
      if (cfg.provider_count == 0 ||
          !nflow_parse_http_url(
              v,
              cfg.providers[0].host,
              sizeof(cfg.providers[0].host),
              &cfg.providers[0].port,
              cfg.providers[0].base_path,
              sizeof(cfg.providers[0].base_path))) {
        fprintf(stderr, "Invalid --upstream URL: %s\n", v);
        return 1;
      }
      cfg.providers[0].use_tls = (strncmp(v, "https://", 8) == 0);
    } else if (strcmp(argv[i], "--nbase-url") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v) return 1;
      if (!nflow_parse_http_url(v, cfg.nbase_host, sizeof(cfg.nbase_host), &cfg.nbase_port, NULL, 0)) {
        fprintf(stderr, "Invalid --nbase-url URL: %s\n", v);
        return 1;
      }
      cfg.enable_semantic_cache = true;
    } else if (strcmp(argv[i], "--nbase-key") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v) return 1;
      snprintf(cfg.nbase_api_key, sizeof(cfg.nbase_api_key), "%s", v);
    } else if (strcmp(argv[i], "--embed-model") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v) return 1;
      snprintf(cfg.embed_model, sizeof(cfg.embed_model), "%s", v);
    } else if (strcmp(argv[i], "--semantic-threshold") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      double thr = 0.0;
      if (!v || !parse_double_arg(v, 0.0, 1.0, &thr)) {
        if (v) fprintf(stderr, "Invalid --semantic-threshold (expected 0..1): %s\n", v);
        return 1;
      }
      cfg.semantic_threshold = thr;
    } else if (strcmp(argv[i], "--cache-ttl") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      uint32_t ttl = 0U;
      if (!v || !parse_u32_arg(v, 0U, 315360000U, &ttl)) {
        if (v) fprintf(stderr, "Invalid --cache-ttl: %s\n", v);
        return 1;
      }
      cfg.cache_ttl_sec = ttl;
    } else if (strcmp(argv[i], "--cache-max") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      uint32_t mx = 0U;
      if (!v || !parse_u32_arg(v, 0U, 10000000U, &mx)) {
        if (v) fprintf(stderr, "Invalid --cache-max: %s\n", v);
        return 1;
      }
      cfg.cache_max_entries = mx;
    } else if (strcmp(argv[i], "--prompts-file") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v) return 1;
      snprintf(cfg.prompts_file, sizeof(cfg.prompts_file), "%s", v);
    } else if (strcmp(argv[i], "--db-path") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v) return 1;
      snprintf(cfg.storage_db_path, sizeof(cfg.storage_db_path), "%s", v);
    } else if (strcmp(argv[i], "--daily-budget-usd") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      double bdg = 0.0;
      if (!v || !parse_double_arg(v, 0.0, 1e9, &bdg)) {
        if (v) fprintf(stderr, "Invalid --daily-budget-usd: %s\n", v);
        return 1;
      }
      cfg.daily_budget_usd = bdg;
    } else if (strcmp(argv[i], "--no-pii-redact") == 0) {
      cfg.enable_pii_redact = false;
    } else if (strcmp(argv[i], "--rate-limit") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      uint32_t rps = 0U;
      if (!v || !parse_u32_arg(v, 0U, 1000000U, &rps)) {
        if (v) fprintf(stderr, "Invalid --rate-limit: %s\n", v);
        return 1;
      }
      cfg.rate_limit_rps = rps;
    } else if (strcmp(argv[i], "--timeout-ms") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      uint32_t ms = 0U;
      if (!v || !parse_u32_arg(v, 1U, 3600000U, &ms)) {
        if (v) fprintf(stderr, "Invalid --timeout-ms: %s\n", v);
        return 1;
      }
      cfg.upstream_timeout_ms = ms;
    } else if (strcmp(argv[i], "--cb-cooldown") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      uint32_t cd = 0U;
      if (!v || !parse_u32_arg(v, 0U, 86400U, &cd)) {
        if (v) fprintf(stderr, "Invalid --cb-cooldown: %s\n", v);
        return 1;
      }
      cfg.cb_cooldown_sec = cd;
    } else if (strcmp(argv[i], "--trace-log") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v) return 1;
      snprintf(cfg.trace_log_path, sizeof(cfg.trace_log_path), "%s", v);
    } else if (strcmp(argv[i], "--api-key") == 0) {
      const char *v = next_opt_val(&i, argc, argv);
      if (!v) return 1;
      snprintf(cfg.api_key, sizeof(cfg.api_key), "%s", v);
    } else if (strcmp(argv[i], "--no-exact-cache") == 0) {
      cfg.enable_exact_cache = false;
    } else {
      fprintf(stderr, "Unknown argument: %s\n", argv[i]);
      print_usage(argv[0]);
      return 1;
    }
  }

  nflow_status_t st = nflow_gateway_create(&cfg, &g_gw);
  if (st != NFLOW_OK) {
    fprintf(stderr, "Failed to initialize nflow gateway (%d)\n", (int)st);
    return 1;
  }

#ifndef _WIN32
  signal(SIGINT, on_sig);
  signal(SIGTERM, on_sig);
#endif

  printf(
      "nflowd v%s listening on http://%s:%u (providers=%llu, semantic_cache=%s)\n",
      NFLOW_VERSION_STR,
      cfg.bind_host,
      (unsigned int)cfg.listen_port,
      (unsigned long long)cfg.provider_count,
      cfg.enable_semantic_cache ? "on" : "off");
  fflush(stdout);

  st = nflow_gateway_serve(g_gw);
  nflow_gateway_destroy(g_gw);
  g_gw = NULL;
#ifdef _WIN32
  WSACleanup();
#endif
  return st == NFLOW_OK ? 0 : 1;
}
