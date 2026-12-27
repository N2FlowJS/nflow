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
      "  %s metrics [--url <url>]\n"
      "  %s providers [--url <url>]\n"
      "  %s providers-health [--url <url>]\n"
      "  %s reset-circuit <name> [--url <url>] [--api-key <key>]\n"
      "  %s prompts [--url <url>]\n"
      "  %s prompt-set <name> <system> [--url <url>] [--api-key <key>]\n"
      "  %s prompt-get <name> [--url <url>]\n"
      "  %s prompt-delete <name> [--url <url>] [--api-key <key>]\n"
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
      prog,
      prog,
      prog,
      prog,
      prog,
      prog);
}

static bool url_encode_component(const char *src, char *dst, size_t dst_cap) {
  static const char k_hex[] = "0123456789ABCDEF";
  if (!src || !dst || dst_cap == 0U) {
    return false;
  }
  size_t pos = 0U;
  for (const unsigned char *p = (const unsigned char *)src; *p != '\0'; p++) {
    unsigned char ch = *p;
    bool unreserved = ((ch >= 'A' && ch <= 'Z') ||
                       (ch >= 'a' && ch <= 'z') ||
                       (ch >= '0' && ch <= '9') ||
                       ch == '-' || ch == '_' || ch == '.' || ch == '~');
    if (unreserved) {
      if (pos + 2U > dst_cap) {
        return false;
      }
      dst[pos++] = (char)ch;
    } else {
      if (pos + 4U > dst_cap) {
        return false;
      }
      dst[pos++] = '%';
      dst[pos++] = k_hex[(ch >> 4U) & 0x0FU];
      dst[pos++] = k_hex[ch & 0x0FU];
    }
  }
  dst[pos] = '\0';
  return true;
}

static bool json_escape_exact(const char *src, char *dst, size_t dst_cap) {
  if (!src || !dst || dst_cap <= 7U) {
    return false;
  }
  size_t need = 0U;
  for (const unsigned char *p = (const unsigned char *)src; *p != '\0'; p++) {
    unsigned char c = *p;
    if (c == '"' || c == '\\' || c == '\b' || c == '\f' ||
        c == '\n' || c == '\r' || c == '\t') {
      need += 2U;
    } else if (c < 0x20U) {
      need += 6U;
    } else {
      need += 1U;
    }
    if (need + 6U >= dst_cap) {
      return false;
    }
  }
  (void)nflow_json_escape(src, dst, dst_cap);
  return true;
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
    char enc[256];
    char path[320];
    if (argv[2][0] == '\0' || !url_encode_component(argv[2], enc, sizeof(enc))) {
      fprintf(stderr, "Invalid or too-long provider name: %s\n", argv[2]);
      exit_code = 1;
    } else {
      snprintf(path, sizeof(path), "/api/providers/%s/reset-circuit", enc);
      if (nflow_http_request(host, port, "POST", path, api_key, NULL, "application/json", "{}", 2, 5000, &res) != NFLOW_OK) {
        fprintf(stderr, "Failed to reach %s%s\n", url, path);
        exit_code = 1;
      } else {
        printf("%s\n", res.body ? res.body : "");
        exit_code = res.status_code == 200 ? 0 : 1;
      }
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
  } else if (strcmp(cmd, "prompt-set") == 0 && argc >= 4) {
    char ename[256], esys[2048], body[2400];
    size_t name_len = strlen(argv[2]);
    size_t sys_len = strlen(argv[3]);
    int n = -1;
    bool ok = (name_len > 0U && name_len < 64U && sys_len < 1024U &&
               json_escape_exact(argv[2], ename, sizeof(ename)) &&
               json_escape_exact(argv[3], esys, sizeof(esys)));
    if (ok) {
      n = snprintf(body, sizeof(body), "{\"name\":\"%s\",\"system\":\"%s\"}", ename, esys);
    }
    if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
      fprintf(stderr, "Invalid or too-large prompt payload\n");
      exit_code = 1;
    } else if (nflow_http_request(host, port, "POST", "/api/prompts", api_key, NULL, "application/json", body, (size_t)n, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/prompts\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = (res.status_code == 200 || res.status_code == 201) ? 0 : 1;
    }
  } else if (strcmp(cmd, "prompt-get") == 0 && argc >= 3) {
    char enc[256];
    char path[320];
    if (argv[2][0] == '\0' || !url_encode_component(argv[2], enc, sizeof(enc))) {
      fprintf(stderr, "Invalid or too-long prompt name: %s\n", argv[2]);
      exit_code = 1;
    } else {
      snprintf(path, sizeof(path), "/api/prompts/%s", enc);
      if (nflow_http_request(host, port, "GET", path, api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
        fprintf(stderr, "Failed to reach %s%s\n", url, path);
        exit_code = 1;
      } else {
        printf("%s\n", res.body ? res.body : "");
        exit_code = res.status_code == 200 ? 0 : 1;
      }
    }
  } else if (strcmp(cmd, "prompt-delete") == 0 && argc >= 3) {
    char enc[256];
    char path[320];
    if (argv[2][0] == '\0' || !url_encode_component(argv[2], enc, sizeof(enc))) {
      fprintf(stderr, "Invalid or too-long prompt name: %s\n", argv[2]);
      exit_code = 1;
    } else {
      snprintf(path, sizeof(path), "/api/prompts/%s", enc);
      if (nflow_http_request(host, port, "DELETE", path, api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
        fprintf(stderr, "Failed to reach %s%s\n", url, path);
        exit_code = 1;
      } else {
        printf("%s\n", res.body ? res.body : "");
        exit_code = res.status_code == 200 ? 0 : 1;
      }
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
    char enc[512];
    char path[576];
    if (!url_encode_component(argv[2], enc, sizeof(enc))) {
      fprintf(stderr, "Search query too long\n");
      exit_code = 1;
    } else {
      snprintf(path, sizeof(path), "/api/traces/search?q=%s", enc);
      if (nflow_http_request(host, port, "GET", path, api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
        fprintf(stderr, "Failed to reach %s%s\n", url, path);
        exit_code = 1;
      } else {
        printf("%s\n", res.body ? res.body : "");
        exit_code = res.status_code == 200 ? 0 : 1;
      }
    }
  } else if (strcmp(cmd, "metrics") == 0) {
    if (nflow_http_request(host, port, "GET", "/metrics", api_key, NULL, "text/plain", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/metrics\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "providers-health") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/providers/health", api_key, NULL, "application/json", NULL, 0, 10000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/providers/health\n", url);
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
    char ema[256], emb[256], ein[1024], eexp[512], body[2304];
    int n = -1;
    bool ok = (argv[2][0] != '\0' && argv[3][0] != '\0' &&
               json_escape_exact(argv[2], ema, sizeof(ema)) &&
               json_escape_exact(argv[3], emb, sizeof(emb)) &&
               json_escape_exact(argv[4], ein, sizeof(ein)) &&
               json_escape_exact(argv[5], eexp, sizeof(eexp)));
    if (ok) {
      n = snprintf(
          body,
          sizeof(body),
          "{\"model_a\":\"%s\",\"model_b\":\"%s\",\"input\":\"%s\",\"expected_contains\":\"%s\"}",
          ema,
          emb,
          ein,
          eexp);
    }
    if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
      fprintf(stderr, "Compare payload invalid or too large\n");
      exit_code = 1;
    } else if (nflow_http_request(host, port, "POST", "/api/evals/compare", api_key, NULL, "application/json", body, (size_t)n, 60000, &res) != NFLOW_OK) {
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
