#include "nflow.h"
#include "http.h"
#include "json.h"

#ifdef _WIN32
#include <winsock2.h>
#endif
#include <errno.h>
#include <math.h>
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
      "  %s config-set [--exact-cache <bool>] [--semantic-cache <bool>]\n"
      "               [--semantic-threshold <0..1>] [--cache-ttl <sec>]\n"
      "               [--rate-limit <rps>] [--timeout-ms <ms>]\n"
      "               [--daily-budget-usd <usd>] [--embed-model <name>]\n"
      "               [--url <url>] [--api-key <key>]\n"
      "  %s stats [--url <url>]\n"
      "  %s metrics [--url <url>]\n"
      "  %s providers [--url <url>]\n"
      "  %s providers-health [--url <url>]\n"
      "  %s provider-add <name> <url> [--prefix <pfx>] [--provider-key <key>]\n"
      "                 [--prompt-cost <usd>] [--completion-cost <usd>] [--default]\n"
      "                 [--url <url>] [--api-key <key>]\n"
      "  %s provider-delete <name> [--url <url>] [--api-key <key>]\n"
      "  %s providers-save [path] [--url <url>] [--api-key <key>]\n"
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
      "  %s eval-batch <suite.json> [--url <url>] [--api-key <key>] [--min-pass-rate <0..1>]\n"
      "  %s compare <model_a> <model_b> <input> <expected> [--url <url>] [--api-key <key>]\n"
      "  %s nbase-status [--url <url>]\n"
      "  %s check-update [--url <url>]\n"
      "  %s memory-recall <query> [--k <1..50>] [--url <url>]\n",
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

static bool parse_bool_flag(const char *s, bool *out) {
  if (!s || !out) return false;
  if (strcmp(s, "true") == 0 || strcmp(s, "1") == 0) {
    *out = true;
    return true;
  }
  if (strcmp(s, "false") == 0 || strcmp(s, "0") == 0) {
    *out = false;
    return true;
  }
  return false;
}

static bool parse_i64_range(const char *s, long long lo, long long hi, long long *out) {
  if (!s || s[0] == '\0' || !out) return false;
  errno = 0;
  char *end = NULL;
  long long v = strtoll(s, &end, 10);
  if (errno != 0 || end == s || *end != '\0' || v < lo || v > hi) {
    return false;
  }
  *out = v;
  return true;
}

static bool parse_double_range(const char *s, double lo, double hi, double *out) {
  if (!s || s[0] == '\0' || !out) return false;
  errno = 0;
  char *end = NULL;
  double v = strtod(s, &end);
  if (errno != 0 || end == s || *end != '\0' || !isfinite(v) || v < lo || v > hi) {
    return false;
  }
  *out = v;
  return true;
}

static int run_config_set(
    int argc,
    char **argv,
    const char *host,
    uint16_t port,
    const char *url,
    const char *api_key,
    nflow_http_response_t *res) {
  char body[1024];
  size_t off = 1U;
  body[0] = '{';
  int updates = 0;

  for (int i = 2; i < argc; i++) {
    const char *flag = argv[i];
    if (strcmp(flag, "--url") == 0 || strcmp(flag, "--api-key") == 0) {
      i++;
      continue;
    }
    if (i + 1 >= argc) {
      fprintf(stderr, "Missing value for %s\n", flag);
      return 1;
    }
    const char *val = argv[++i];
    char kv[512];
    int n = -1;

    if (strcmp(flag, "--exact-cache") == 0 || strcmp(flag, "--semantic-cache") == 0) {
      bool b = false;
      if (!parse_bool_flag(val, &b)) {
        fprintf(stderr, "Invalid boolean for %s: %s\n", flag, val);
        return 1;
      }
      const char *key = (strcmp(flag, "--exact-cache") == 0) ? "enable_exact_cache" : "enable_semantic_cache";
      n = snprintf(kv, sizeof(kv), "%s\"%s\":%s", updates > 0 ? "," : "", key, b ? "true" : "false");
    } else if (strcmp(flag, "--semantic-threshold") == 0) {
      double d = 0.0;
      if (!parse_double_range(val, 0.0, 1.0, &d)) {
        fprintf(stderr, "Invalid --semantic-threshold (must be 0..1): %s\n", val);
        return 1;
      }
      n = snprintf(kv, sizeof(kv), "%s\"semantic_threshold\":%.6f", updates > 0 ? "," : "", d);
    } else if (strcmp(flag, "--cache-ttl") == 0) {
      long long iv = 0;
      if (!parse_i64_range(val, 0LL, 315360000LL, &iv)) {
        fprintf(stderr, "Invalid --cache-ttl (must be 0..315360000): %s\n", val);
        return 1;
      }
      n = snprintf(kv, sizeof(kv), "%s\"cache_ttl_sec\":%lld", updates > 0 ? "," : "", iv);
    } else if (strcmp(flag, "--rate-limit") == 0) {
      long long iv = 0;
      if (!parse_i64_range(val, 0LL, 1000000LL, &iv)) {
        fprintf(stderr, "Invalid --rate-limit (must be 0..1000000): %s\n", val);
        return 1;
      }
      n = snprintf(kv, sizeof(kv), "%s\"rate_limit_rps\":%lld", updates > 0 ? "," : "", iv);
    } else if (strcmp(flag, "--timeout-ms") == 0) {
      long long iv = 0;
      if (!parse_i64_range(val, 1LL, 3600000LL, &iv)) {
        fprintf(stderr, "Invalid --timeout-ms (must be 1..3600000): %s\n", val);
        return 1;
      }
      n = snprintf(kv, sizeof(kv), "%s\"upstream_timeout_ms\":%lld", updates > 0 ? "," : "", iv);
    } else if (strcmp(flag, "--daily-budget-usd") == 0) {
      double d = 0.0;
      if (!parse_double_range(val, 0.0, 1e9, &d)) {
        fprintf(stderr, "Invalid --daily-budget-usd (must be 0..1e9): %s\n", val);
        return 1;
      }
      n = snprintf(kv, sizeof(kv), "%s\"daily_budget_usd\":%.6f", updates > 0 ? "," : "", d);
    } else if (strcmp(flag, "--embed-model") == 0) {
      char escaped[256];
      if (val[0] == '\0' || strlen(val) >= 64U || !nflow_json_escape_exact(val, escaped, sizeof(escaped))) {
        fprintf(stderr, "Invalid or too-long --embed-model\n");
        return 1;
      }
      n = snprintf(kv, sizeof(kv), "%s\"embed_model\":\"%s\"", updates > 0 ? "," : "", escaped);
    } else {
      fprintf(stderr, "Unknown config-set flag: %s\n", flag);
      return 1;
    }

    if (n < 0 || (size_t)n >= sizeof(kv) || off + (size_t)n + 2U > sizeof(body)) {
      fprintf(stderr, "Config update payload too large\n");
      return 1;
    }
    memcpy(body + off, kv, (size_t)n);
    off += (size_t)n;
    updates++;
  }

  if (updates == 0) {
    fprintf(stderr, "config-set requires at least one setting flag\n");
    return 1;
  }
  body[off++] = '}';
  body[off] = '\0';

  if (nflow_http_request(host, port, "POST", "/api/config", api_key, NULL, "application/json", body, off, 5000, res) != NFLOW_OK) {
    fprintf(stderr, "Failed to reach %s/api/config\n", url);
    return 1;
  }
  printf("%s\n", res->body ? res->body : "");
  return res->status_code == 200 ? 0 : 1;
}

static int run_provider_add(
    int argc,
    char **argv,
    const char *host,
    uint16_t port,
    const char *url,
    const char *api_key,
    nflow_http_response_t *res) {
  if (argc < 4) {
    fprintf(stderr, "Usage: provider-add <name> <url> [options]\n");
    return 1;
  }
  const char *pname = argv[2];
  const char *purl = argv[3];
  if (pname[0] == '\0' || strlen(pname) >= 64U) {
    fprintf(stderr, "Invalid provider name (1..63 chars)\n");
    return 1;
  }
  char phost[128];
  uint16_t pport = 0;
  if (!nflow_parse_http_url(purl, phost, sizeof(phost), &pport, NULL, 0)) {
    fprintf(stderr, "Invalid provider URL: %s\n", purl);
    return 1;
  }

  const char *prefix = "";
  const char *pkey = "";
  double prompt_cost = 0.0;
  double comp_cost = 0.0;
  bool is_default = false;

  for (int i = 4; i < argc; i++) {
    const char *flag = argv[i];
    if (strcmp(flag, "--url") == 0 || strcmp(flag, "--api-key") == 0) {
      i++;
      continue;
    }
    if (strcmp(flag, "--default") == 0) {
      is_default = true;
      continue;
    }
    if (i + 1 >= argc) {
      fprintf(stderr, "Missing value for %s\n", flag);
      return 1;
    }
    const char *val = argv[++i];
    if (strcmp(flag, "--prefix") == 0) {
      if (strlen(val) >= 64U) {
        fprintf(stderr, "Invalid --prefix (too long)\n");
        return 1;
      }
      prefix = val;
    } else if (strcmp(flag, "--provider-key") == 0) {
      if (strlen(val) >= 256U) {
        fprintf(stderr, "Invalid --provider-key (too long)\n");
        return 1;
      }
      pkey = val;
    } else if (strcmp(flag, "--prompt-cost") == 0) {
      if (!parse_double_range(val, 0.0, 1e6, &prompt_cost)) {
        fprintf(stderr, "Invalid --prompt-cost (must be 0..1e6): %s\n", val);
        return 1;
      }
    } else if (strcmp(flag, "--completion-cost") == 0) {
      if (!parse_double_range(val, 0.0, 1e6, &comp_cost)) {
        fprintf(stderr, "Invalid --completion-cost (must be 0..1e6): %s\n", val);
        return 1;
      }
    } else {
      fprintf(stderr, "Unknown provider-add flag: %s\n", flag);
      return 1;
    }
  }

  char ename[256], eurl[512], epfx[256], ekey[512], body[1792];
  int n = -1;
  bool ok = (nflow_json_escape_exact(pname, ename, sizeof(ename)) &&
             nflow_json_escape_exact(purl, eurl, sizeof(eurl)) &&
             nflow_json_escape_exact(prefix, epfx, sizeof(epfx)) &&
             nflow_json_escape_exact(pkey, ekey, sizeof(ekey)));
  if (ok) {
    n = snprintf(
        body,
        sizeof(body),
        "{\"name\":\"%s\",\"url\":\"%s\",\"model_prefix\":\"%s\",\"api_key\":\"%s\","
        "\"cost_per_1k_prompt\":%.6f,\"cost_per_1k_completion\":%.6f,\"is_default\":%s}",
        ename,
        eurl,
        epfx,
        ekey,
        prompt_cost,
        comp_cost,
        is_default ? "true" : "false");
  }
  if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
    fprintf(stderr, "Invalid or too-large provider payload\n");
    return 1;
  }
  if (nflow_http_request(host, port, "POST", "/api/providers", api_key, NULL, "application/json", body, (size_t)n, 5000, res) != NFLOW_OK) {
    fprintf(stderr, "Failed to reach %s/api/providers\n", url);
    return 1;
  }
  printf("%s\n", res->body ? res->body : "");
  return (res->status_code == 200 || res->status_code == 201) ? 0 : 1;
}

static int run_providers_save(
    int argc,
    char **argv,
    const char *host,
    uint16_t port,
    const char *url,
    const char *api_key,
    nflow_http_response_t *res) {
  char body[640] = "{}";
  size_t blen = 2U;
  if (argc >= 3 && (strcmp(argv[2], "--url") != 0 && strcmp(argv[2], "--api-key") != 0)) {
    const char *path_arg = argv[2];
    char epath[512];
    if (path_arg[0] == '\0' || strlen(path_arg) >= 256U ||
        !nflow_json_escape_exact(path_arg, epath, sizeof(epath))) {
      fprintf(stderr, "Invalid or too-long providers file path\n");
      return 1;
    }
    int n = snprintf(body, sizeof(body), "{\"path\":\"%s\"}", epath);
    if (n < 0 || (size_t)n >= sizeof(body)) {
      fprintf(stderr, "Invalid or too-long providers file path\n");
      return 1;
    }
    blen = (size_t)n;
  }
  if (nflow_http_request(host, port, "POST", "/api/providers/save", api_key, NULL, "application/json", body, blen, 5000, res) != NFLOW_OK) {
    fprintf(stderr, "Failed to reach %s/api/providers/save\n", url);
    return 1;
  }
  printf("%s\n", res->body ? res->body : "");
  return res->status_code == 200 ? 0 : 1;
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
    if (strcmp(argv[i], "--url") == 0) {
      if (i + 1 >= argc) {
        fprintf(stderr, "Missing value for --url\n");
        return 1;
      }
      url = argv[++i];
    } else if (strcmp(argv[i], "--api-key") == 0) {
      if (i + 1 >= argc) {
        fprintf(stderr, "Missing value for --api-key\n");
        return 1;
      }
      api_key = argv[++i];
    } else if (strcmp(argv[i], "--min-pass-rate") == 0) {
      if (i + 1 >= argc) {
        fprintf(stderr, "Missing value for --min-pass-rate\n");
        return 1;
      }
      if (!parse_double_range(argv[++i], 0.0, 1.0, &min_pass)) {
        fprintf(stderr, "Invalid --min-pass-rate (must be 0..1): %s\n", argv[i]);
        return 1;
      }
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
    if (argv[2][0] == '\0' || !nflow_url_encode_component(argv[2], enc, sizeof(enc))) {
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
  } else if (strcmp(cmd, "config-set") == 0) {
    exit_code = run_config_set(argc, argv, host, port, url, api_key, &res);
  } else if (strcmp(cmd, "provider-add") == 0) {
    exit_code = run_provider_add(argc, argv, host, port, url, api_key, &res);
  } else if (strcmp(cmd, "provider-delete") == 0 && argc >= 3) {
    char enc[256];
    char path[320];
    if (argv[2][0] == '\0' || strlen(argv[2]) >= 64U ||
        !nflow_url_encode_component(argv[2], enc, sizeof(enc))) {
      fprintf(stderr, "Invalid or too-long provider name: %s\n", argv[2]);
      exit_code = 1;
    } else {
      snprintf(path, sizeof(path), "/api/providers/%s", enc);
      if (nflow_http_request(host, port, "DELETE", path, api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
        fprintf(stderr, "Failed to reach %s%s\n", url, path);
        exit_code = 1;
      } else {
        printf("%s\n", res.body ? res.body : "");
        exit_code = res.status_code == 200 ? 0 : 1;
      }
    }
  } else if (strcmp(cmd, "providers-save") == 0) {
    exit_code = run_providers_save(argc, argv, host, port, url, api_key, &res);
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
               nflow_json_escape_exact(argv[2], ename, sizeof(ename)) &&
               nflow_json_escape_exact(argv[3], esys, sizeof(esys)));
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
    if (argv[2][0] == '\0' || !nflow_url_encode_component(argv[2], enc, sizeof(enc))) {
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
    if (argv[2][0] == '\0' || !nflow_url_encode_component(argv[2], enc, sizeof(enc))) {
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
    if (!nflow_url_encode_component(argv[2], enc, sizeof(enc))) {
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
  } else if ((strcmp(cmd, "eval") == 0 || strcmp(cmd, "eval-batch") == 0) && argc >= 3) {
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
               nflow_json_escape_exact(argv[2], ema, sizeof(ema)) &&
               nflow_json_escape_exact(argv[3], emb, sizeof(emb)) &&
               nflow_json_escape_exact(argv[4], ein, sizeof(ein)) &&
               nflow_json_escape_exact(argv[5], eexp, sizeof(eexp)));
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
  } else if (strcmp(cmd, "nbase-status") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/nbase/status", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/nbase/status\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "check-update") == 0) {
    if (nflow_http_request(host, port, "GET", "/api/admin/update", api_key, NULL, "application/json", NULL, 0, 5000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/admin/update\n", url);
      exit_code = 1;
    } else {
      printf("%s\n", res.body ? res.body : "");
      exit_code = res.status_code == 200 ? 0 : 1;
    }
  } else if (strcmp(cmd, "memory-recall") == 0 && argc >= 3) {
    const char *query = argv[2];
    long long k = 5LL;
    for (int i = 3; i < argc; i++) {
      if (strcmp(argv[i], "--url") == 0 || strcmp(argv[i], "--api-key") == 0) {
        i++;
        continue;
      }
      if (strcmp(argv[i], "--k") == 0) {
        if (i + 1 >= argc || !parse_i64_range(argv[++i], 1LL, 50LL, &k)) {
          fprintf(stderr, "Invalid --k (must be 1..50)\n");
          nflow_http_response_free(&res);
#ifdef _WIN32
          WSACleanup();
#endif
          return 1;
        }
      } else {
        fprintf(stderr, "Unknown memory-recall flag: %s\n", argv[i]);
        nflow_http_response_free(&res);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
      }
    }
    char eq[1024], body[1280];
    int n = -1;
    bool ok = (query[0] != '\0' && nflow_json_escape_exact(query, eq, sizeof(eq)));
    if (ok) {
      n = snprintf(body, sizeof(body), "{\"query\":\"%s\",\"k\":%lld}", eq, k);
    }
    if (!ok || n < 0 || (size_t)n >= sizeof(body)) {
      fprintf(stderr, "Invalid or too-large memory-recall query\n");
      exit_code = 1;
    } else if (nflow_http_request(host, port, "POST", "/api/memory/recall", api_key, NULL, "application/json", body, (size_t)n, 15000, &res) != NFLOW_OK) {
      fprintf(stderr, "Failed to reach %s/api/memory/recall\n", url);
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
