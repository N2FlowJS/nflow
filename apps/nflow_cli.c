#include "nflow.h"
#include "http.h"
#include "json.h"

#ifdef _WIN32
#include <winsock2.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *prog) {
  printf(
      "nflow-cli v%s — CLI client for nflow AI Gateway & Eval Control Plane\n"
      "Usage:\n"
      "  %s health [--url <url>]\n"
      "  %s health-full [--url <url>]\n"
      "  %s info [--url <url>]\n"
      "  %s config [--url <url>]\n"
      "  %s stats [--url <url>]\n"
      "  %s providers [--url <url>]\n"
      "  %s reset-circuit <name> [--url <url>] [--api-key <key>]\n"
      "  %s prompts [--url <url>]\n"
      "  %s traces [--url <url>]\n"
      "  %s search-traces <query> [--url <url>]\n"
      "  %s export-traces [--url <url>]\n"
      "  %s clear-traces [--url <url>] [--api-key <key>]\n"
      "  %s clear-cache [--url <url>] [--api-key <key>]\n"
      "  %s eval <suite.json> [--url <url>] [--api-key <key>] [--min-pass-rate <0..1>]\n"
      "  %s compare <model_a> <model_b> <input> <expected> [--url <url>] [--api-key <key>]\n",
      NFLOW_VERSION_STR,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog,
      prog);
}

static char *read_entire_file(const char *path, size_t *out_len) {
  FILE *fp = fopen(path, "rb");
  if (!fp) return NULL;
  fseek(fp, 0, SEEK_END);
  long sz = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  if (sz < 0 || sz > 1024 * 1024) {
    fclose(fp);
    return NULL;
  }
  char *buf = (char *)malloc((size_t)sz + 1);
  if (!buf) {
    fclose(fp);
    return NULL;
  }
  size_t n = fread(buf, 1, (size_t)sz, fp);
  fclose(fp);
  buf[n] = '\0';
  if (out_len) *out_len = n;
  return buf;
}

int main(int argc, char **argv) {
#ifdef _WIN32
  WSADATA wsa;
  (void)WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  if (argc < 2 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
    usage(argv[0]);
    return argc < 2 ? 1 : 0;
  }
  if (strcmp(argv[1], "-v") == 0 || strcmp(argv[1], "--version") == 0) {
    printf("nflow-cli %s\n", NFLOW_VERSION_STR);
    return 0;
  }

  const char *cmd = argv[1];
  const char *url = "http://127.0.0.1:8787";
  const char *api_key = "";
  double min_pass = 0.0;

  for (int i = 2; i < argc; i++) {
    if (strcmp(argv[i], "--url") == 0 && i + 1 < argc) {
      url = argv[++i];
    } else if (strcmp(argv[i], "--api-key") == 0 && i + 1 < argc) {
      api_key = argv[++i];
    } else if (strcmp(argv[i], "--min-pass-rate") == 0 && i + 1 < argc) {
      min_pass = strtod(argv[++i], NULL);
    }
  }

  char host[128] = "127.0.0.1";
  uint16_t port = 8787;
  if (!nflow_parse_http_url(url, host, sizeof(host), &port, NULL, 0)) {
    fprintf(stderr, "Invalid --url: %s\n", url);
    return 1;
  }

  nflow_http_response_t res;
  memset(&res, 0, sizeof(res));
  int exit_code = 0;

  if (strcmp(cmd, "health") == 0) {
    if (nflow_http_request(host, port, "GET", "/health", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/health\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "health-full") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/health/full", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/health/full\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "reset-circuit") == 0 && argc >= 3) {
    char path[160];
    snprintf(path, sizeof(path), "/api/providers/%s/reset-circuit", argv[2]);
    if (nflow_http_request(host, port, "POST", path, api_key, NULL, "application/json", "{}", 2, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s%s\n", url, path);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "info") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/info", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/info\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "config") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/config", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/config\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "prompts") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/prompts", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/prompts\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "traces") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/traces", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/traces\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "search-traces") == 0 && argc >= 3) {
    char path[384];
    snprintf(path, sizeof(path), "/api/traces/search?q=%s", argv[2]);
    if (nflow_http_request(host, port, "GET", path, api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s%s\n", url, path);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "stats") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/stats", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/stats\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "providers") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/providers", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/providers\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "export-traces") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/traces/export", api_key, NULL, "application/json", NULL, 0, 10000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/traces/export\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "clear-traces") == 0) {
    if (nflow_http_request(host, port, "POST", "/api/traces/clear", api_key, NULL, "application/json", "{}", 2, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/traces/clear\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "clear-cache") == 0) {
    if (nflow_http_request(host, port, "POST", "/api/cache/clear", api_key, NULL, "application/json", "{}", 2, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/cache/clear\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "eval") == 0 && argc >= 3) {
    size_t flen = 0;
    char *suite = read_entire_file(argv[2], &flen);
    if (!suite) {
      fprintf(stderr, "Cannot read eval suite: %s\n", argv[2]);
      exit_code = 1;
    } else if (nflow_http_request(host, port, "POST", "/api/evals/batch", api_key, NULL, "application/json", suite, flen, 60000, &res) != NFLOW_OK) {
      fprintf(stderr, "Eval request failed\n");
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      double rate = 0.0;
      (void)nflow_json_get_double(res.body ? res.body : "", "pass_rate", &rate);
      if (res.status_code != 200 || (min_pass > 0.0 && rate < min_pass)) {
        fprintf(stderr, "Eval gate failed: pass_rate=%.3f < %.3f\n", rate, min_pass);
        exit_code = 1;
      }
    }
    free(suite);
  } else if (strcmp(cmd, "compare") == 0 && argc >= 6) {
    char ein[1024], eexp[512], body[2048];
    nflow_json_escape(argv[4], ein, sizeof(ein));
    nflow_json_escape(argv[5], eexp, sizeof(eexp));
    int n = snprintf(
        body,
        sizeof(body),
        "{\"model_a\":\"%s\",\"model_b\":\"%s\",\"input\":\"%s\",\"expected_contains\":\"%s\"}",
        argv[2],
        argv[3],
        ein,
        eexp);
    if (nflow_http_request(host, port, "POST", "/api/evals/compare", api_key, NULL, "application/json", body, (size_t)n, 60000, &res) != NFLOW_OK) {
      fprintf(stderr, "Compare request failed\n");
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else {
    usage(argv[0]);
    exit_code = 1;
  }

  nflow_http_response_free(&res);
#ifdef _WIN32
  WSACleanup();
#endif
  return exit_code;
}
