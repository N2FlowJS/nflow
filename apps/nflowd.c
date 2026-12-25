#include "nflow.h"
#include "http.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static nflow_gateway_t *g_gw = NULL;

static void on_sig(int sig) {
  (void)sig;
  if (g_gw) {
    nflow_gateway_stop(g_gw);
  }
}

static void print_usage(const char *prog) {
  printf(
      "nflowd v%s — Pure C11 AI Gateway, Semantic Cache & Eval Control Plane\n"
      "Usage: %s [options]\n"
      "  --port <port>          Listen port (default: 8787)\n"
      "  --host <ip>            Bind IP (default: 127.0.0.1)\n"
      "  --upstream <url>       Default OpenAI-compatible upstream (default: http://127.0.0.1:11434/v1)\n"
      "  --nbase-url <url>      Enable nbase semantic cache (e.g. http://127.0.0.1:1307)\n"
      "  --nbase-key <key>      Optional nbase X-API-Key header\n"
      "  --trace-log <path>     Append JSONL request traces to file\n"
      "  --no-exact-cache       Disable in-memory exact response cache\n"
      "  -h, --help             Show this help\n",
      NFLOW_VERSION_STR,
      prog);
}

int main(int argc, char **argv) {
  nflow_config_t cfg;
  nflow_config_init_default(&cfg);
  (void)nflow_config_load_env(&cfg);

  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
      cfg.listen_port = (uint16_t)atoi(argv[++i]);
    } else if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) {
      strncpy(cfg.bind_host, argv[++i], sizeof(cfg.bind_host) - 1);
    } else if (strcmp(argv[i], "--upstream") == 0 && i + 1 < argc && cfg.provider_count > 0) {
      (void)nflow_parse_http_url(
          argv[++i],
          cfg.providers[0].host,
          sizeof(cfg.providers[0].host),
          &cfg.providers[0].port,
          cfg.providers[0].base_path,
          sizeof(cfg.providers[0].base_path));
    } else if (strcmp(argv[i], "--nbase-url") == 0 && i + 1 < argc) {
      if (nflow_parse_http_url(
              argv[++i], cfg.nbase_host, sizeof(cfg.nbase_host), &cfg.nbase_port, NULL, 0)) {
        cfg.enable_semantic_cache = true;
      }
    } else if (strcmp(argv[i], "--nbase-key") == 0 && i + 1 < argc) {
      strncpy(cfg.nbase_api_key, argv[++i], sizeof(cfg.nbase_api_key) - 1);
    } else if (strcmp(argv[i], "--trace-log") == 0 && i + 1 < argc) {
      strncpy(cfg.trace_log_path, argv[++i], sizeof(cfg.trace_log_path) - 1);
    } else if (strcmp(argv[i], "--no-exact-cache") == 0) {
      cfg.enable_exact_cache = false;
    } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
      print_usage(argv[0]);
      return 0;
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

  signal(SIGINT, on_sig);
  signal(SIGTERM, on_sig);

  printf(
      "nflowd v%s listening on http://%s:%u (upstream=%s:%u%s, semantic_cache=%s)\n",
      NFLOW_VERSION_STR,
      cfg.bind_host,
      (unsigned int)cfg.listen_port,
      cfg.providers[0].host,
      (unsigned int)cfg.providers[0].port,
      cfg.providers[0].base_path,
      cfg.enable_semantic_cache ? "on" : "off");
  fflush(stdout);

  st = nflow_gateway_serve(g_gw);
  nflow_gateway_destroy(g_gw);
  g_gw = NULL;
  return st == NFLOW_OK ? 0 : 1;
}
