#ifndef NFLOW_STUDIO_CLI_HPP
#define NFLOW_STUDIO_CLI_HPP

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#endif

#include <array>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include <sys/stat.h>

#include "nflow.h"
extern "C" {
#include "http.h"
#include "json.h"
}

namespace nflow_studio_cli {

struct StudioCliOptions {
  std::string url = "http://127.0.0.1:8787";
  std::string host = "127.0.0.1";
  uint16_t port = 8787;
  std::string api_key;
  bool dump_status = false;
  bool show_help = false;
  bool show_version = false;
};

inline bool apply_studio_url(const char *raw_url, StudioCliOptions *opts) {
  if (!raw_url || !opts || raw_url[0] == '\0') return false;
  char h[128] = {0};
  uint16_t p = 8787;
  if (!nflow_parse_http_url(raw_url, h, sizeof(h), &p, nullptr, 0) || h[0] == '\0') {
    return false;
  }
  opts->url = raw_url;
  opts->host = h;
  opts->port = p;
  return true;
}

inline bool parse_studio_args(int argc, char **argv, StudioCliOptions *opts) {
  if (!opts) return false;
  const char *env_url = std::getenv("NFLOW_URL");
  if (env_url && env_url[0] != '\0') {
    if (!apply_studio_url(env_url, opts)) {
      std::fprintf(stderr, "Invalid NFLOW_URL: %s\n", env_url);
      return false;
    }
  }
  const char *env_key = std::getenv("NFLOW_API_KEY");
  if (env_key && env_key[0] != '\0') {
    opts->api_key = env_key;
  }

  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) {
      opts->show_help = true;
      return true;
    } else if (std::strcmp(arg, "--version") == 0 || std::strcmp(arg, "-v") == 0) {
      opts->show_version = true;
      return true;
    } else if (std::strcmp(arg, "--dump-status") == 0) {
      opts->dump_status = true;
    } else if (std::strcmp(arg, "--url") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --url\n");
        return false;
      }
      const char *val = argv[++i];
      if (!apply_studio_url(val, opts)) {
        std::fprintf(stderr, "Invalid --url: %s\n", val);
        return false;
      }
    } else if (std::strcmp(arg, "--api-key") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --api-key\n");
        return false;
      }
      const char *val = argv[++i];
      if (val[0] == '\0') {
        std::fprintf(stderr, "Empty --api-key is not allowed\n");
        return false;
      }
      opts->api_key = val;
    } else if (arg[0] == '-') {
      std::fprintf(stderr, "Unknown option: %s\n", arg);
      return false;
    } else {
      std::fprintf(stderr, "Unexpected argument: %s\n", arg);
      return false;
    }
  }
  return true;
}

inline void print_studio_version() {
  std::printf("nflow-studio %s\n", NFLOW_VERSION_STR);
}

inline void print_studio_usage(const char *prog) {
  std::printf(
      "nflow-studio v%s\n"
      "Usage: %s [--url <http://host:port>] [--api-key <key>] [--dump-status] [--version] [--help]\n",
      NFLOW_VERSION_STR,
      (prog && prog[0] != '\0') ? prog : "nflow-studio");
}

inline std::string fetch_json_object_or_null(const StudioCliOptions &opts, const char *path) {
  nflow_http_response_t res;
  std::memset(&res, 0, sizeof(res));
  nflow_status_t st = nflow_http_request(
      opts.host.c_str(),
      opts.port,
      "GET",
      path,
      opts.api_key.empty() ? nullptr : opts.api_key.c_str(),
      nullptr,
      "application/json",
      nullptr,
      0,
      1500,
      &res);
  std::string out = "null";
  if (st == NFLOW_OK && res.status_code == 200 && res.body && res.body_len >= 2U) {
    size_t start = 0U;
    size_t end = res.body_len;
    while (start < end && std::isspace(static_cast<unsigned char>(res.body[start]))) start++;
    while (end > start && std::isspace(static_cast<unsigned char>(res.body[end - 1U]))) end--;
    if (end >= start + 2U && res.body[start] == '{' && res.body[end - 1U] == '}') {
      out.assign(res.body + start, end - start);
    }
  }
  nflow_http_response_free(&res);
  return out;
}

inline void dump_studio_status_json(const StudioCliOptions &opts) {
#ifdef _WIN32
  WSADATA wsa;
  (void)WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  std::string health = fetch_json_object_or_null(opts, "/api/health/full");
  std::string stats = fetch_json_object_or_null(opts, "/api/stats");
  std::string config = (stats != "null") ? fetch_json_object_or_null(opts, "/api/config") : "null";
  bool online = (stats != "null");
#ifdef _WIN32
  WSACleanup();
#endif

  char esc_ver[64] = {0};
  char esc_url[512] = {0};
  char esc_host[256] = {0};
  nflow_json_escape(NFLOW_VERSION_STR, esc_ver, sizeof(esc_ver));
  nflow_json_escape(opts.url.c_str(), esc_url, sizeof(esc_url));
  nflow_json_escape(opts.host.c_str(), esc_host, sizeof(esc_host));
#ifdef _WIN32
  const char *platform = "windows";
#else
  const char *platform = "linux";
#endif
#ifdef NFLOW_HAS_NUI
  const char *has_nui = "true";
#else
  const char *has_nui = "false";
#endif

  std::printf(
      "{\"name\":\"nflow-studio\",\"version\":\"%s\",\"platform\":\"%s\",\"nui\":%s,"
      "\"url\":\"%s\",\"host\":\"%s\",\"port\":%u,\"auth_configured\":%s,\"online\":%s,"
      "\"health\":%s,\"stats\":%s,\"config\":%s}\n",
      esc_ver,
      platform,
      has_nui,
      esc_url,
      esc_host,
      static_cast<unsigned int>(opts.port),
      opts.api_key.empty() ? "false" : "true",
      online ? "true" : "false",
      health.c_str(),
      stats.c_str(),
      config.c_str());
}

inline bool parse_u32_range(const char *s, uint32_t min_v, uint32_t max_v, uint32_t *out) {
  if (!s || !out) return false;
  while (*s == ' ' || *s == '\t') s++;
  if (*s == '\0') return false;
  const char *p = s;
  while (*p >= '0' && *p <= '9') p++;
  if (p == s) return false;
  const char *trail = p;
  while (*trail == ' ' || *trail == '\t') trail++;
  if (*trail != '\0') return false;
  errno = 0;
  char *endp = nullptr;
  unsigned long long v = std::strtoull(s, &endp, 10);
  if (errno == ERANGE || endp != p || v < static_cast<unsigned long long>(min_v) ||
      v > static_cast<unsigned long long>(max_v)) {
    return false;
  }
  *out = static_cast<uint32_t>(v);
  return true;
}

inline bool parse_double_range(const char *s, double min_v, double max_v, double *out) {
  if (!s || !out) return false;
  while (*s == ' ' || *s == '\t') s++;
  if (*s == '\0') return false;
  errno = 0;
  char *endp = nullptr;
  double v = std::strtod(s, &endp);
  if (errno == ERANGE || !endp || endp == s) return false;
  while (*endp == ' ' || *endp == '\t') endp++;
  if (*endp != '\0' || !std::isfinite(v) || v < min_v || v > max_v) {
    return false;
  }
  *out = v;
  return true;
}

inline bool build_config_patch_json(
    bool exact_cache,
    bool semantic_cache,
    double semantic_threshold,
    const char *rate_limit_str,
    const char *timeout_ms_str,
    const char *daily_budget_str,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  if (!std::isfinite(semantic_threshold) || semantic_threshold < 0.0 || semantic_threshold > 1.0) {
    if (out_err) *out_err = "Invalid semantic_threshold (expected 0.00..1.00)";
    return false;
  }
  uint32_t rps = 0U;
  if (!parse_u32_range(rate_limit_str, 0U, 1000000U, &rps)) {
    if (out_err) *out_err = "Invalid rate_limit_rps (expected 0..1000000)";
    return false;
  }
  uint32_t timeout_ms = 0U;
  if (!parse_u32_range(timeout_ms_str, 1U, 3600000U, &timeout_ms)) {
    if (out_err) *out_err = "Invalid upstream_timeout_ms (expected 1..3600000)";
    return false;
  }
  double budget_usd = 0.0;
  if (!parse_double_range(daily_budget_str, 0.0, 1e9, &budget_usd)) {
    if (out_err) *out_err = "Invalid daily_budget_usd (expected 0..1000000000)";
    return false;
  }

  char buf[320];
  int n = std::snprintf(
      buf,
      sizeof(buf),
      "{\"enable_exact_cache\":%s,\"enable_semantic_cache\":%s,\"semantic_threshold\":%.2f,"
      "\"rate_limit_rps\":%u,\"upstream_timeout_ms\":%u,\"daily_budget_usd\":%.4f}",
      exact_cache ? "true" : "false",
      semantic_cache ? "true" : "false",
      semantic_threshold,
      static_cast<unsigned int>(rps),
      static_cast<unsigned int>(timeout_ms),
      budget_usd);
  if (n <= 0 || static_cast<size_t>(n) >= sizeof(buf)) {
    if (out_err) *out_err = "Config payload too large";
    return false;
  }
  out_json->assign(buf, static_cast<size_t>(n));
  return true;
}

inline void append_json_escaped(std::string &out, const char *s) {
  if (!s) return;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(s); *p != '\0'; ++p) {
    unsigned char c = *p;
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20U) {
          char esc[8];
          std::snprintf(esc, sizeof(esc), "\\u%04x", static_cast<unsigned int>(c));
          out += esc;
        } else {
          out.push_back(static_cast<char>(c));
        }
        break;
    }
  }
}

inline std::string url_encode_segment(const char *s) {
  static const char HEX[] = "0123456789ABCDEF";
  std::string out;
  if (!s) return out;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(s); *p != '\0'; ++p) {
    unsigned char c = *p;
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('%');
      out.push_back(HEX[(c >> 4) & 0x0FU]);
      out.push_back(HEX[c & 0x0FU]);
    }
  }
  return out;
}

inline bool build_prompt_upsert_json(
    const char *name,
    const char *system_prompt,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  if (!name || name[0] == '\0') {
    if (out_err) *out_err = "Prompt name is required";
    return false;
  }
  size_t nlen = 0U;
  bool has_non_ws = false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(name); *p != '\0'; ++p) {
    if (*p < 0x20U || *p == '/') {
      if (out_err) *out_err = "Invalid character in prompt name";
      return false;
    }
    if (*p != ' ' && *p != '\t') has_non_ws = true;
    if (++nlen >= 128U) {
      if (out_err) *out_err = "Prompt name too long (max 127 chars)";
      return false;
    }
  }
  if (!has_non_ws) {
    if (out_err) *out_err = "Prompt name cannot be blank";
    return false;
  }
  const char *sys = system_prompt ? system_prompt : "";
  if (std::strlen(sys) > 16384U) {
    if (out_err) *out_err = "System prompt exceeds 16384 bytes";
    return false;
  }
  *out_json = "{\"name\":\"";
  append_json_escaped(*out_json, name);
  *out_json += "\",\"system\":\"";
  append_json_escaped(*out_json, sys);
  *out_json += "\"}";
  return true;
}

inline bool build_eval_run_json(
    const char *case_id,
    const char *model,
    const char *input,
    const char *expected_contains,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  if (!input || input[0] == '\0') {
    if (out_err) *out_err = "Eval input is required";
    return false;
  }
  if (std::strlen(input) > 16384U) {
    if (out_err) *out_err = "Eval input exceeds 16384 bytes";
    return false;
  }
  const char *cid = (case_id && case_id[0] != '\0') ? case_id : "studio";
  const char *mdl = (model && model[0] != '\0') ? model : "default";
  const char *exp = expected_contains ? expected_contains : "";

  *out_json = "{\"case_id\":\"";
  append_json_escaped(*out_json, cid);
  *out_json += "\",\"model\":\"";
  append_json_escaped(*out_json, mdl);
  *out_json += "\",\"input\":\"";
  append_json_escaped(*out_json, input);
  *out_json += "\",\"expected_contains\":\"";
  append_json_escaped(*out_json, exp);
  *out_json += "\"}";
  return true;
}

inline bool build_eval_compare_json(
    const char *model_a,
    const char *model_b,
    const char *input,
    const char *expected_contains,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  auto check_model = [&](const char *m, const char *label) -> bool {
    if (!m || m[0] == '\0') {
      if (out_err) *out_err = std::string(label) + " is required";
      return false;
    }
    size_t len = 0U;
    bool has_non_ws = false;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(m); *p != '\0'; ++p) {
      if (*p < 0x20U) {
        if (out_err) *out_err = std::string("Invalid control character in ") + label;
        return false;
      }
      if (*p != ' ' && *p != '\t') has_non_ws = true;
      if (++len >= 64U) {
        if (out_err) *out_err = std::string(label) + " too long (max 63 chars)";
        return false;
      }
    }
    if (!has_non_ws) {
      if (out_err) *out_err = std::string(label) + " cannot be blank";
      return false;
    }
    return true;
  };

  if (!check_model(model_a, "model_a") || !check_model(model_b, "model_b")) {
    return false;
  }
  if (!input || input[0] == '\0') {
    if (out_err) *out_err = "Eval input is required";
    return false;
  }
  bool in_non_ws = false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(input); *p != '\0'; ++p) {
    if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
      in_non_ws = true;
      break;
    }
  }
  if (!in_non_ws) {
    if (out_err) *out_err = "Eval input cannot be blank";
    return false;
  }
  if (std::strlen(input) >= 1024U) {
    if (out_err) *out_err = "Eval input too long (max 1023 chars)";
    return false;
  }
  const char *exp = expected_contains ? expected_contains : "";
  if (std::strlen(exp) >= 256U) {
    if (out_err) *out_err = "expected_contains too long (max 255 chars)";
    return false;
  }

  *out_json = "{\"model_a\":\"";
  append_json_escaped(*out_json, model_a);
  *out_json += "\",\"model_b\":\"";
  append_json_escaped(*out_json, model_b);
  *out_json += "\",\"input\":\"";
  append_json_escaped(*out_json, input);
  *out_json += "\",\"expected_contains\":\"";
  append_json_escaped(*out_json, exp);
  *out_json += "\"}";
  return true;
}

inline bool extract_eval_batch_payload(
    const std::string &raw,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  size_t s = 0U;
  size_t e = raw.size();
  while (s < e && std::isspace(static_cast<unsigned char>(raw[s]))) s++;
  while (e > s && std::isspace(static_cast<unsigned char>(raw[e - 1U]))) e--;
  if (s >= e || (e - s) > 32768U) {
    if (out_err) *out_err = (s >= e) ? "Eval suite JSON is empty" : "Eval suite exceeds 32768 bytes";
    return false;
  }

  size_t arr_start = std::string::npos;
  size_t expect_end = e;
  if (raw[s] == '[') {
    arr_start = s;
  } else if (raw[s] == '{') {
    size_t pos = s + 1U;
    bool in_str = false;
    int depth = 1;
    while (pos < e && depth > 0) {
      char ch = raw[pos];
      if (ch == '\\' && in_str && pos + 1U < e) {
        pos += 2U;
        continue;
      }
      if (ch == '"') {
        if (!in_str && depth == 1 && (pos + 7U) < e &&
            std::memcmp(raw.data() + pos, "\"cases\"", 7U) == 0) {
          size_t q = pos + 7U;
          while (q < e && std::isspace(static_cast<unsigned char>(raw[q]))) q++;
          if (q < e && raw[q] == ':') {
            q++;
            while (q < e && std::isspace(static_cast<unsigned char>(raw[q]))) q++;
            if (q < e && raw[q] == '[') {
              arr_start = q;
              break;
            }
          }
        }
        in_str = !in_str;
      } else if (!in_str) {
        if (ch == '{' || ch == '[') depth++;
        else if (ch == '}' || ch == ']') depth--;
      }
      pos++;
    }
    if (arr_start == std::string::npos) {
      if (out_err) *out_err = "Eval suite object must contain a \"cases\" array";
      return false;
    }
  } else {
    if (out_err) *out_err = "Eval suite must be a JSON array or {\"cases\":[...]}";
    return false;
  }

  /* Scan balanced [...] array containing 1..32 case objects */
  size_t p = arr_start + 1U;
  size_t count = 0U;
  size_t arr_end = std::string::npos;
  while (p < expect_end) {
    while (p < expect_end && (std::isspace(static_cast<unsigned char>(raw[p])) || raw[p] == ',')) p++;
    if (p >= expect_end) break;
    if (raw[p] == ']') {
      arr_end = p + 1U;
      break;
    }
    if (raw[p] != '{') {
      if (out_err) *out_err = "Eval suite array must contain JSON objects";
      return false;
    }
    if (++count > 32U) {
      if (out_err) *out_err = "Eval suite supports at most 32 cases";
      return false;
    }
    int depth = 0;
    bool in_str = false;
    while (p < expect_end) {
      char ch = raw[p];
      if (ch == '\\' && in_str && p + 1U < expect_end) {
        p += 2U;
        continue;
      }
      if (ch == '"') {
        in_str = !in_str;
      } else if (!in_str) {
        if (ch == '{') depth++;
        else if (ch == '}') {
          depth--;
          p++;
          if (depth == 0) break;
          continue;
        }
      }
      p++;
    }
    if (depth != 0 || in_str) {
      if (out_err) *out_err = "Unterminated eval case JSON object";
      return false;
    }
    while (p < expect_end && std::isspace(static_cast<unsigned char>(raw[p]))) p++;
    if (p < expect_end && raw[p] != ',' && raw[p] != ']') {
      if (out_err) *out_err = "Unexpected token between eval suite cases";
      return false;
    }
  }
  if (arr_end == std::string::npos || count == 0U) {
    if (out_err) *out_err = (count == 0U && arr_end != std::string::npos)
                                ? "Eval suite must contain 1..32 case objects"
                                : "Unterminated eval suite JSON array";
    return false;
  }
  if (raw[s] == '[') {
    size_t tail = arr_end;
    while (tail < expect_end && std::isspace(static_cast<unsigned char>(raw[tail]))) tail++;
    if (tail != expect_end) {
      if (out_err) *out_err = "Unexpected trailing characters after eval suite array";
      return false;
    }
  }
  out_json->assign(raw.data() + arr_start, arr_end - arr_start);
  return true;
}

inline bool read_eval_batch_suite_file(
    const char *path,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  if (!path || path[0] == '\0') {
    if (out_err) *out_err = "Eval suite path is required";
    return false;
  }
#ifdef _WIN32
  struct _stat st;
  if (_stat(path, &st) != 0 || (st.st_mode & _S_IFREG) == 0) {
#else
  struct stat st;
  if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
#endif
    if (out_err) *out_err = "Eval suite must be an existing regular file";
    return false;
  }
  FILE *fp = std::fopen(path, "rb");
  if (!fp) {
    if (out_err) *out_err = "Failed to open eval suite file";
    return false;
  }
  std::string raw;
  char buf[4096];
  size_t total = 0U;
  while (true) {
    size_t n = std::fread(buf, 1U, sizeof(buf), fp);
    if (n == 0U) break;
    if (total + n > 32768U) {
      std::fclose(fp);
      if (out_err) *out_err = "Eval suite exceeds 32768 bytes";
      return false;
    }
    raw.append(buf, n);
    total += n;
  }
  bool io_err = std::ferror(fp) != 0;
  std::fclose(fp);
  if (io_err) {
    if (out_err) *out_err = "Failed reading eval suite file";
    return false;
  }
  return extract_eval_batch_payload(raw, out_json, out_err);
}

inline bool build_provider_upsert_json(
    const char *name,
    const char *model_prefix,
    const char *url,
    const char *api_key,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  if (!name || name[0] == '\0') {
    if (out_err) *out_err = "Provider name is required";
    return false;
  }
  size_t nlen = 0U;
  bool has_non_ws = false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(name); *p != '\0'; ++p) {
    if (*p < 0x20U || *p == '/') {
      if (out_err) *out_err = "Invalid character in provider name";
      return false;
    }
    if (*p != ' ' && *p != '\t') has_non_ws = true;
    if (++nlen >= 64U) {
      if (out_err) *out_err = "Provider name too long (max 63 chars)";
      return false;
    }
  }
  if (!has_non_ws) {
    if (out_err) *out_err = "Provider name cannot be blank";
    return false;
  }

  const char *pref = model_prefix ? model_prefix : "";
  size_t plen = 0U;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(pref); *p != '\0'; ++p) {
    if (*p < 0x20U) {
      if (out_err) *out_err = "Invalid character in model_prefix";
      return false;
    }
    if (++plen >= 64U) {
      if (out_err) *out_err = "model_prefix too long (max 63 chars)";
      return false;
    }
  }

  if (!url || url[0] == '\0') {
    if (out_err) *out_err = "Provider URL is required";
    return false;
  }
  if (std::strlen(url) >= 256U) {
    if (out_err) *out_err = "Provider URL too long (max 255 chars)";
    return false;
  }
  char h[128] = {0};
  uint16_t port = 0U;
  char bpath[64] = {0};
  if (!nflow_parse_http_url(url, h, sizeof(h), &port, bpath, sizeof(bpath)) || h[0] == '\0') {
    if (out_err) *out_err = "Invalid Provider URL (expected http(s)://host[:port][/path])";
    return false;
  }

  const char *key = api_key ? api_key : "";
  size_t klen = 0U;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(key); *p != '\0'; ++p) {
    if (*p < 0x20U) {
      if (out_err) *out_err = "Invalid character in provider api_key";
      return false;
    }
    if (++klen >= 256U) {
      if (out_err) *out_err = "Provider api_key too long (max 255 chars)";
      return false;
    }
  }

  *out_json = "{\"name\":\"";
  append_json_escaped(*out_json, name);
  *out_json += "\",\"model_prefix\":\"";
  append_json_escaped(*out_json, pref);
  *out_json += "\",\"url\":\"";
  append_json_escaped(*out_json, url);
  *out_json += "\",\"api_key\":\"";
  append_json_escaped(*out_json, key);
  *out_json += "\"}";
  return true;
}

inline std::string build_provider_action_path(const char *name, const char *suffix) {
  std::string path = "/api/providers/" + url_encode_segment(name);
  if (suffix && suffix[0] != '\0') path += suffix;
  return path;
}

inline std::string build_trace_search_path(const char *query) {
  return "/api/traces/search?q=" + url_encode_segment(query);
}

inline bool build_trace_search_path_checked(
    const char *query,
    std::string *out_path,
    std::string *out_err) {
  if (!out_path) return false;
  out_path->clear();
  if (out_err) out_err->clear();

  if (!query || query[0] == '\0') {
    if (out_err) *out_err = "Trace search query is empty";
    return false;
  }
  size_t len = 0U;
  bool has_non_ws = false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(query); *p != '\0'; ++p) {
    if (*p < 0x20U) {
      if (out_err) *out_err = "Invalid control character in trace search query";
      return false;
    }
    if (*p != ' ' && *p != '\t') has_non_ws = true;
    if (++len >= 256U) {
      if (out_err) *out_err = "Trace search query too long (max 255 chars)";
      return false;
    }
  }
  if (!has_non_ws) {
    if (out_err) *out_err = "Trace search query cannot be blank";
    return false;
  }
  *out_path = build_trace_search_path(query);
  return true;
}

inline bool build_providers_save_json(
    const char *path,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  if (!path || path[0] == '\0') {
    *out_json = "{}";
    return true;
  }
  size_t len = 0U;
  bool has_non_ws = false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(path); *p != '\0'; ++p) {
    if (*p < 0x20U) {
      if (out_err) *out_err = "Invalid character in providers save path";
      return false;
    }
    if (*p != ' ' && *p != '\t') has_non_ws = true;
    if (++len >= 256U) {
      if (out_err) *out_err = "Providers save path too long (max 255 chars)";
      return false;
    }
  }
  if (!has_non_ws) {
    if (out_err) *out_err = "Providers save path cannot be blank";
    return false;
  }
  *out_json = "{\"path\":\"";
  append_json_escaped(*out_json, path);
  *out_json += "\"}";
  return true;
}

inline bool build_memory_recall_json(
    const char *query,
    const char *k_str,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  if (!query || query[0] == '\0') {
    if (out_err) *out_err = "Memory recall query is empty";
    return false;
  }
  size_t len = 0U;
  bool has_non_ws = false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(query); *p != '\0'; ++p) {
    if (*p < 0x20U) {
      if (out_err) *out_err = "Invalid control character in memory recall query";
      return false;
    }
    if (*p != ' ' && *p != '\t') has_non_ws = true;
    if (++len >= 2048U) {
      if (out_err) *out_err = "Memory recall query too long (max 2047 chars)";
      return false;
    }
  }
  if (!has_non_ws) {
    if (out_err) *out_err = "Memory recall query cannot be blank";
    return false;
  }

  uint32_t k = 5U;
  if (k_str && k_str[0] != '\0') {
    if (!parse_u32_range(k_str, 1U, 50U, &k)) {
      if (out_err) *out_err = "Invalid recall k (expected 1..50)";
      return false;
    }
  }

  *out_json = "{\"query\":\"";
  append_json_escaped(*out_json, query);
  *out_json += "\",\"k\":";
  *out_json += std::to_string(k);
  *out_json += "}";
  return true;
}

inline bool write_traces_jsonl_file(
    const char *path,
    const std::string &jsonl,
    size_t *out_lines,
    std::string *out_err) {
  if (out_lines) *out_lines = 0U;
  if (out_err) out_err->clear();

  if (!path || path[0] == '\0') {
    if (out_err) *out_err = "Output path is required";
    return false;
  }
  size_t line_count = 0U;
  size_t pos = 0U;
  while (pos < jsonl.size()) {
    size_t nl = jsonl.find('\n', pos);
    size_t end = (nl == std::string::npos) ? jsonl.size() : nl;
    bool has_non_ws = false;
    for (size_t i = pos; i < end; ++i) {
      unsigned char ch = static_cast<unsigned char>(jsonl[i]);
      if (ch != ' ' && ch != '\t' && ch != '\r') {
        has_non_ws = true;
        break;
      }
    }
    if (has_non_ws) line_count++;
    if (nl == std::string::npos) break;
    pos = nl + 1U;
  }
  if (line_count == 0U) {
    if (out_err) *out_err = "No exported traces to save";
    return false;
  }

#ifdef _WIN32
  struct _stat st;
  if (_stat(path, &st) == 0 && (st.st_mode & _S_IFDIR) != 0) {
#else
  struct stat st;
  if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
#endif
    if (out_err) *out_err = "Output path cannot be a directory";
    return false;
  }

  FILE *fp = std::fopen(path, "wb");
  if (!fp) {
    if (out_err) *out_err = "Failed to open JSONL output file for writing";
    return false;
  }
  size_t n = jsonl.size();
  bool ok = (std::fwrite(jsonl.data(), 1U, n, fp) == n);
  if (ok && jsonl[n - 1U] != '\n') {
    ok = (std::fputc('\n', fp) != EOF);
  }
  if (std::ferror(fp)) ok = false;
  if (std::fclose(fp) != 0) ok = false;
  if (!ok) {
    if (out_err) *out_err = "Failed writing JSONL trace file";
    return false;
  }
  if (out_lines) *out_lines = line_count;
  return true;
}

enum class TraceFilterMode {
  ALL = 0,
  CACHED = 1,
  ERRORS = 2,
  OK_2XX = 3
};

inline const char *const *trace_filter_options(size_t *out_count) {
  static const char *const kFilters[4] = {
      "All Statuses", "Cached (HIT)", "Errors (4xx/5xx)", "2xx OK"};
  if (out_count) *out_count = 4U;
  return kFilters;
}

inline TraceFilterMode parse_trace_filter_index(int index) {
  if (index == 1) return TraceFilterMode::CACHED;
  if (index == 2) return TraceFilterMode::ERRORS;
  if (index == 3) return TraceFilterMode::OK_2XX;
  return TraceFilterMode::ALL;
}

struct TraceFilterResult {
  std::string filtered_json;
  size_t total = 0U;
  size_t matched = 0U;
};

struct TraceFilterCounts {
  size_t all = 0U;
  size_t cached = 0U;
  size_t errors = 0U;
  size_t ok_2xx = 0U;
};

inline const char *trace_filter_chip_short_label(int index) {
  if (index == 1) return "Cached";
  if (index == 2) return "Errors";
  if (index == 3) return "2xx OK";
  return "All";
}

inline const char *const *trace_filter_segmented_labels(size_t *out_count = nullptr) {
  static const char *const kLabels[4] = {
      trace_filter_chip_short_label(static_cast<int>(TraceFilterMode::ALL)),
      trace_filter_chip_short_label(static_cast<int>(TraceFilterMode::CACHED)),
      trace_filter_chip_short_label(static_cast<int>(TraceFilterMode::ERRORS)),
      trace_filter_chip_short_label(static_cast<int>(TraceFilterMode::OK_2XX))};
  if (out_count) *out_count = 4U;
  return kLabels;
}

inline bool contains_ci_ascii(const char *haystack, const std::string &needle_low) {
  if (!haystack || needle_low.empty()) return needle_low.empty();
  std::string hlow;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(haystack); *p != '\0'; ++p) {
    hlow.push_back(static_cast<char>(std::tolower(*p)));
  }
  return hlow.find(needle_low) != std::string::npos;
}

namespace detail {
inline size_t find_traces_array_start(const std::string &raw_json) {
  size_t pos = 0U;
  const size_t n = raw_json.size();
  while (pos < n && std::isspace(static_cast<unsigned char>(raw_json[pos]))) pos++;
  if (pos >= n) return std::string::npos;
  if (raw_json[pos] == '[') return pos;
  if (raw_json[pos] == '{') {
    size_t p = pos + 1U;
    bool in_str = false;
    int depth = 1;
    while (p < n && depth > 0) {
      char ch = raw_json[p];
      if (ch == '\\' && in_str && p + 1U < n) {
        p += 2U;
        continue;
      }
      if (ch == '"') {
        if (!in_str && depth == 1 && (p + 8U) < n &&
            std::memcmp(raw_json.data() + p, "\"traces\"", 8U) == 0) {
          size_t q = p + 8U;
          while (q < n && std::isspace(static_cast<unsigned char>(raw_json[q]))) q++;
          if (q < n && raw_json[q] == ':') {
            q++;
            while (q < n && std::isspace(static_cast<unsigned char>(raw_json[q]))) q++;
            if (q < n && raw_json[q] == '[') return q;
          }
        }
        in_str = !in_str;
      } else if (!in_str) {
        if (ch == '{' || ch == '[') depth++;
        else if (ch == '}' || ch == ']') depth--;
      }
      p++;
    }
  }
  return std::string::npos;
}

inline bool next_json_object_span(
    const std::string &json,
    size_t &p,
    size_t &out_start,
    size_t &out_end) {
  const size_t n = json.size();
  while (p < n && (std::isspace(static_cast<unsigned char>(json[p])) || json[p] == ',')) p++;
  if (p >= n || json[p] == ']' || json[p] != '{') return false;
  out_start = p;
  int depth = 0;
  bool in_str = false;
  while (p < n) {
    char ch = json[p];
    if (ch == '\\' && in_str && p + 1U < n) {
      p += 2U;
      continue;
    }
    if (ch == '"') {
      in_str = !in_str;
    } else if (!in_str) {
      if (ch == '{') depth++;
      else if (ch == '}') {
        depth--;
        p++;
        if (depth == 0) {
          out_end = p;
          return true;
        }
        continue;
      }
    }
    p++;
  }
  return false;
}

inline std::string normalize_trace_needle(const char *text_filter) {
  std::string needle_low;
  if (!text_filter) return needle_low;
  const char *s = text_filter;
  while (*s != '\0' && std::isspace(static_cast<unsigned char>(*s))) s++;
  const char *e = s + std::strlen(s);
  while (e > s && std::isspace(static_cast<unsigned char>(e[-1]))) e--;
  needle_low.reserve(static_cast<size_t>(e - s));
  for (const char *p = s; p < e; ++p) {
    needle_low.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
  }
  return needle_low;
}

inline bool trace_matches_text(const std::string &obj, const std::string &needle_low) {
  if (needle_low.empty()) return true;
  char prov[128] = {0}, model[128] = {0}, ep[128] = {0}, prev[512] = {0};
  (void)nflow_json_get_string(obj.c_str(), "provider", prov, sizeof(prov));
  (void)nflow_json_get_string(obj.c_str(), "model", model, sizeof(model));
  (void)nflow_json_get_string(obj.c_str(), "endpoint", ep, sizeof(ep));
  (void)nflow_json_get_string(obj.c_str(), "preview", prev, sizeof(prev));
  return contains_ci_ascii(prov, needle_low) ||
         contains_ci_ascii(model, needle_low) ||
         contains_ci_ascii(ep, needle_low) ||
         contains_ci_ascii(prev, needle_low);
}
}  // namespace detail

inline TraceFilterCounts count_trace_filter_matches(
    const std::string &raw_json,
    const char *text_filter = nullptr) {
  TraceFilterCounts counts;
  const size_t arr_start = detail::find_traces_array_start(raw_json);
  if (arr_start == std::string::npos) return counts;

  const std::string needle_low = detail::normalize_trace_needle(text_filter);
  size_t p = arr_start + 1U;
  size_t obj_start = 0U, obj_end = 0U;
  while (detail::next_json_object_span(raw_json, p, obj_start, obj_end)) {
    std::string obj = raw_json.substr(obj_start, obj_end - obj_start);
    if (!detail::trace_matches_text(obj, needle_low)) continue;
    counts.all++;
    int64_t status = 0;
    const bool has_status = nflow_json_get_i64(obj.c_str(), "status", &status);
    char cache[32] = {0};
    const bool has_cache = nflow_json_get_string(obj.c_str(), "cache", cache, sizeof(cache));
    if (has_cache && contains_ci_ascii(cache, "hit")) counts.cached++;
    if (has_status && status >= 400) counts.errors++;
    if (has_status && status >= 200 && status < 300) counts.ok_2xx++;
  }
  return counts;
}

inline TraceFilterResult filter_traces_json(
    const std::string &raw_json,
    TraceFilterMode mode,
    const char *text_filter) {
  TraceFilterResult res;
  res.filtered_json = "{\"traces\":[]}";

  const std::string needle_low = detail::normalize_trace_needle(text_filter);
  const size_t arr_start = detail::find_traces_array_start(raw_json);
  if (arr_start == std::string::npos) return res;

  std::string out = "{\"traces\":[";
  size_t p = arr_start + 1U;
  size_t obj_start = 0U, obj_end = 0U;
  while (detail::next_json_object_span(raw_json, p, obj_start, obj_end)) {
    res.total++;
    std::string obj = raw_json.substr(obj_start, obj_end - obj_start);
    bool keep = true;
    if (mode != TraceFilterMode::ALL) {
      int64_t status = 0;
      bool has_status = nflow_json_get_i64(obj.c_str(), "status", &status);
      char cache[32] = {0};
      bool has_cache = nflow_json_get_string(obj.c_str(), "cache", cache, sizeof(cache));
      if (mode == TraceFilterMode::CACHED) {
        keep = has_cache && (contains_ci_ascii(cache, "hit"));
      } else if (mode == TraceFilterMode::ERRORS) {
        keep = has_status && status >= 400;
      } else if (mode == TraceFilterMode::OK_2XX) {
        keep = has_status && status >= 200 && status < 300;
      }
    }
    if (keep && !detail::trace_matches_text(obj, needle_low)) {
      keep = false;
    }
    if (keep) {
      if (res.matched > 0U) out.push_back(',');
      out += obj;
      res.matched++;
    }
  }
  out += "]}";
  res.filtered_json = std::move(out);
  return res;
}

inline bool build_chat_completions_json(
    const char *model,
    const char *system_prompt,
    const char *user_input,
    std::string *out_json,
    std::string *out_err) {
  if (!out_json) return false;
  out_json->clear();
  if (out_err) out_err->clear();

  if (!model || model[0] == '\0') {
    if (out_err) *out_err = "Model is required for chat completion";
    return false;
  }
  size_t mlen = 0U;
  bool m_non_ws = false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(model); *p != '\0'; ++p) {
    if (*p < 0x20U) {
      if (out_err) *out_err = "Invalid control character in model";
      return false;
    }
    if (*p != ' ' && *p != '\t') m_non_ws = true;
    if (++mlen >= 64U) {
      if (out_err) *out_err = "Model too long (max 63 chars)";
      return false;
    }
  }
  if (!m_non_ws) {
    if (out_err) *out_err = "Model cannot be blank";
    return false;
  }

  bool has_sys = false;
  if (system_prompt && system_prompt[0] != '\0') {
    size_t slen = 0U;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(system_prompt); *p != '\0'; ++p) {
      if (*p < 0x20U && *p != '\n' && *p != '\r' && *p != '\t') {
        if (out_err) *out_err = "Invalid control character in system_prompt";
        return false;
      }
      if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') has_sys = true;
      if (++slen >= 4096U) {
        if (out_err) *out_err = "System prompt too long (max 4095 chars)";
        return false;
      }
    }
  }

  if (!user_input || user_input[0] == '\0') {
    if (out_err) *out_err = "Chat input is required";
    return false;
  }
  size_t ulen = 0U;
  bool u_non_ws = false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(user_input); *p != '\0'; ++p) {
    if (*p < 0x20U && *p != '\n' && *p != '\r' && *p != '\t') {
      if (out_err) *out_err = "Invalid control character in chat input";
      return false;
    }
    if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') u_non_ws = true;
    if (++ulen >= 4096U) {
      if (out_err) *out_err = "Chat input too long (max 4095 chars)";
      return false;
    }
  }
  if (!u_non_ws) {
    if (out_err) *out_err = "Chat input cannot be blank";
    return false;
  }

  *out_json = "{\"model\":\"";
  append_json_escaped(*out_json, model);
  *out_json += "\",\"messages\":[";
  if (has_sys) {
    *out_json += "{\"role\":\"system\",\"content\":\"";
    append_json_escaped(*out_json, system_prompt);
    *out_json += "\"},";
  }
  *out_json += "{\"role\":\"user\",\"content\":\"";
  append_json_escaped(*out_json, user_input);
  *out_json += "\"}]}";
  return true;
}

struct ChatCompletionSummary {
  bool parsed = false;
  std::string model;
  int64_t prompt_tokens = -1;
  int64_t completion_tokens = -1;
  int64_t total_tokens = -1;
  std::string content;
  std::string status_line;
  std::string detail_header;
};

inline ChatCompletionSummary summarize_chat_completion_response(
    const std::string &body,
    const char *fallback_model,
    double elapsed_ms) {
  ChatCompletionSummary s;
  s.model = (fallback_model && fallback_model[0] != '\0') ? fallback_model : "unknown";
  if (body.empty()) {
    s.status_line = "Chat completion succeeded (" + s.model + ").";
    return s;
  }

  char mdl[96] = {0};
  if (nflow_json_get_string(body.c_str(), "model", mdl, sizeof(mdl)) && mdl[0] != '\0') {
    s.model = mdl;
    s.parsed = true;
  }

  int64_t pt = -1;
  int64_t ct = -1;
  int64_t tt = -1;
  if (nflow_json_get_i64(body.c_str(), "prompt_tokens", &pt) && pt >= 0) {
    s.prompt_tokens = pt;
    s.parsed = true;
  }
  if (nflow_json_get_i64(body.c_str(), "completion_tokens", &ct) && ct >= 0) {
    s.completion_tokens = ct;
    s.parsed = true;
  }
  if (nflow_json_get_i64(body.c_str(), "total_tokens", &tt) && tt >= 0) {
    s.total_tokens = tt;
    s.parsed = true;
  } else if (pt >= 0 && ct >= 0) {
    s.total_tokens = pt + ct;
  }

  char cbuf[2048] = {0};
  if (nflow_json_extract_last_content(body.c_str(), cbuf, sizeof(cbuf)) && cbuf[0] != '\0') {
    s.content = cbuf;
    s.parsed = true;
  }

  std::string ms_str;
  if (std::isfinite(elapsed_ms) && elapsed_ms >= 0.0) {
    char mbuf[32];
    std::snprintf(mbuf, sizeof(mbuf), "%.1f ms", elapsed_ms);
    ms_str = mbuf;
  }

  s.status_line = "Chat OK (" + s.model;
  if (!ms_str.empty()) {
    s.status_line += ", " + ms_str;
  }
  if (s.total_tokens >= 0) {
    s.status_line += ", " + std::to_string(static_cast<long long>(s.total_tokens)) + " tok";
    if (s.prompt_tokens >= 0 && s.completion_tokens >= 0) {
      s.status_line += " [" + std::to_string(static_cast<long long>(s.prompt_tokens)) +
                       "+" + std::to_string(static_cast<long long>(s.completion_tokens)) + "]";
    }
  }
  s.status_line += ")";

  if (!s.content.empty()) {
    s.detail_header = "Assistant: " + s.content + "\n";
  }
  if (s.total_tokens >= 0 || !ms_str.empty()) {
    s.detail_header += "Stats: model=" + s.model;
    if (!ms_str.empty()) {
      s.detail_header += "  latency=" + ms_str;
    }
    if (s.total_tokens >= 0) {
      s.detail_header += "  tokens=" + std::to_string(static_cast<long long>(s.total_tokens));
      if (s.prompt_tokens >= 0 && s.completion_tokens >= 0) {
        s.detail_header += " (" + std::to_string(static_cast<long long>(s.prompt_tokens)) +
                           " in / " + std::to_string(static_cast<long long>(s.completion_tokens)) + " out)";
      }
    }
    s.detail_header += "\n";
  }
  return s;
}

struct GatewayOverviewSummary {
  bool online = false;
  int64_t requests = 0;
  int64_t exact_hits = 0;
  int64_t semantic_hits = 0;
  int64_t rate_limited = 0;
  int64_t tokens_saved = 0;
  double cache_hit_pct = 0.0;
  double avg_latency_ms = 0.0;
  double p95_latency_ms = 0.0;
  double daily_spend_usd = 0.0;
  double daily_budget_usd = 0.0;
  double budget_pct = 0.0;
  std::string reqs_text = "-";
  std::string hit_kpi_text = "-";
  std::string lat_text = "-";
  std::string spend_text = "-";
  std::string tokens_text = "-";
  std::string providers_text = "-";
  std::string cache_bar_label = "Cache Hit Rate";
  std::string budget_bar_label = "Daily Budget Usage";
  std::string kv_cache_split = "-";
  std::string kv_rate_limited = "-";
  std::string kv_tokens_saved = "-";
  std::string kv_latency = "-";
};

inline double clamp_percent_range(double pct) {
  if (!std::isfinite(pct) || pct < 0.0) return 0.0;
  if (pct > 100.0) return 100.0;
  return pct;
}

inline GatewayOverviewSummary summarize_gateway_overview(
    const std::string &stats_json,
    size_t provider_count) {
  GatewayOverviewSummary s;
  if (stats_json.empty()) return s;
  s.online = true;

  if (!nflow_json_get_i64(stats_json.c_str(), "total_requests", &s.requests)) {
    (void)nflow_json_get_i64(stats_json.c_str(), "requests_total", &s.requests);
  }
  (void)nflow_json_get_i64(stats_json.c_str(), "cache_hits_exact", &s.exact_hits);
  (void)nflow_json_get_i64(stats_json.c_str(), "cache_hits_semantic", &s.semantic_hits);
  (void)nflow_json_get_i64(stats_json.c_str(), "rate_limited", &s.rate_limited);
  if (!nflow_json_get_i64(stats_json.c_str(), "tokens_saved", &s.tokens_saved)) {
    (void)nflow_json_get_i64(stats_json.c_str(), "prompt_tokens", &s.tokens_saved);
  }

  double hit_rate = 0.0;
  (void)nflow_json_get_double(stats_json.c_str(), "cache_hit_rate", &hit_rate);
  s.cache_hit_pct = clamp_percent_range(hit_rate * 100.0);

  (void)nflow_json_get_double(stats_json.c_str(), "avg_latency_ms", &s.avg_latency_ms);
  (void)nflow_json_get_double(stats_json.c_str(), "p95_latency_ms", &s.p95_latency_ms);
  (void)nflow_json_get_double(stats_json.c_str(), "daily_spend_usd", &s.daily_spend_usd);
  (void)nflow_json_get_double(stats_json.c_str(), "daily_budget_usd", &s.daily_budget_usd);
  if (std::isfinite(s.daily_budget_usd) && s.daily_budget_usd > 0.0 && std::isfinite(s.daily_spend_usd)) {
    s.budget_pct = clamp_percent_range((s.daily_spend_usd / s.daily_budget_usd) * 100.0);
  }

  char buf[96];
  s.reqs_text = std::to_string(static_cast<long long>(s.requests));
  std::snprintf(buf, sizeof(buf), "%.1f%% (%lld/%lld)",
                s.cache_hit_pct,
                static_cast<long long>(s.exact_hits),
                static_cast<long long>(s.semantic_hits));
  s.hit_kpi_text = buf;
  std::snprintf(buf, sizeof(buf), "%.1f / %.1f ms", s.avg_latency_ms, s.p95_latency_ms);
  s.lat_text = buf;
  std::snprintf(buf, sizeof(buf), "$%.3f / $%.2f", s.daily_spend_usd, s.daily_budget_usd);
  s.spend_text = buf;
  s.tokens_text = std::to_string(static_cast<long long>(s.tokens_saved));
  s.providers_text = std::to_string(static_cast<unsigned long long>(provider_count));

  std::snprintf(buf, sizeof(buf), "Cache Hit Rate (ex=%lld / sem=%lld)",
                static_cast<long long>(s.exact_hits),
                static_cast<long long>(s.semantic_hits));
  s.cache_bar_label = buf;

  if (s.daily_budget_usd > 0.0) {
    std::snprintf(buf, sizeof(buf), "Daily Budget ($%.3f / $%.2f)", s.daily_spend_usd, s.daily_budget_usd);
  } else {
    std::snprintf(buf, sizeof(buf), "Daily Budget ($%.3f, uncapped)", s.daily_spend_usd);
  }
  s.budget_bar_label = buf;

  std::snprintf(buf, sizeof(buf), "%lld / %lld",
                static_cast<long long>(s.exact_hits),
                static_cast<long long>(s.semantic_hits));
  s.kv_cache_split = buf;
  s.kv_rate_limited = std::to_string(static_cast<long long>(s.rate_limited));
  s.kv_tokens_saved = s.tokens_text;
  s.kv_latency = s.lat_text;
  return s;
}

struct GatewayAlertCopy {
  std::string tone = "neutral";
  std::string title;
  std::string description;
};

inline GatewayAlertCopy summarize_gateway_alert(const GatewayOverviewSummary &ov) {
  GatewayAlertCopy a;
  if (!ov.online) {
    a.tone = "err";
    a.title = "Gateway Disconnected";
    a.description = "Cannot reach nflowd stats API; click Start Gateway or check URL & API key.";
    return a;
  }
  if (ov.daily_budget_usd > 0.0 && ov.budget_pct >= 90.0) {
    const bool reached = (ov.budget_pct >= 100.0);
    a.tone = reached ? "err" : "warn";
    a.title = reached ? "Daily Budget Cap Reached" : "Daily Budget Near Cap";
    a.description = ov.budget_bar_label + " - adjust daily_budget_usd in Configuration or review routing.";
    return a;
  }
  if (ov.rate_limited > 0) {
    a.tone = "warn";
    a.title = "Rate Limiting Observed";
    a.description = std::to_string(static_cast<long long>(ov.rate_limited)) +
                    " requests hit rate_limit_rps across " + ov.reqs_text + " total requests.";
    return a;
  }
  if (ov.requests == 0) {
    a.tone = "neutral";
    a.title = "Gateway Ready (Idle)";
    a.description = "Send traffic via /v1/chat/completions or open Prompts & Evals -> Test Chat.";
    return a;
  }
  a.tone = "ok";
  a.title = "Gateway Healthy";
  a.description = ov.reqs_text + " requests, " + ov.hit_kpi_text +
                  " cache hits, latency " + ov.lat_text + ".";
  return a;
}

inline const char *gateway_badge_tone(bool checked, bool online) {
  if (!checked) return "neutral";
  return online ? "ok" : "err";
}

inline const char *infer_status_tone(const std::string &msg) {
  if (msg.empty()) return "neutral";
  const char *m = msg.c_str();
  static const char *const kErrWords[] = {
      "failed", "error", "unauthorized", "cannot ",
      "invalid", "offline", "disconnected", "unreachable"};
  for (const char *kw : kErrWords) {
    if (contains_ci_ascii(m, kw)) return "err";
  }
  static const char *const kWarnWords[] = {
      "rate limit", "budget near", "no matching", "no exported",
      "no traces", "no providers", "no prompts", "missing "};
  for (const char *kw : kWarnWords) {
    if (contains_ci_ascii(m, kw)) return "warn";
  }
  static const char *const kOkWords[] = {
      "connected", "up to date", "saved", "added ",
      "deleted ", "reset circuit", "cleared", "exported",
      "recalled", "applied", "probed", "verified",
      "chat ok", "online"};
  for (const char *kw : kOkWords) {
    if (contains_ci_ascii(m, kw)) return "ok";
  }
  return "neutral";
}

struct EmptyStateCopy {
  const char *title;
  const char *description;
};

inline EmptyStateCopy tab_empty_state_copy(int active_tab, bool online) {
  if (!online) {
    return {"Gateway Offline",
            "Start nflowd or check the gateway URL in Configuration to load live telemetry."};
  }
  if (active_tab == 1) {
    return {"No Providers Configured",
            "Add an upstream provider URL and model prefix above to route traffic."};
  }
  if (active_tab == 2) {
    return {"No Traces Captured",
            "Send requests through /v1/chat/completions or adjust the trace filter."};
  }
  if (active_tab == 3) {
    return {"No Prompts Saved",
            "Create a named system prompt template above to evaluate across models."};
  }
  return {"No Items Available", "Refresh to reload data from nflowd."};
}

inline std::string build_mcp_config_snippet(
    const std::string &gateway_url,
#ifdef _WIN32
    bool win_exe = true
#else
    bool win_exe = false
#endif
) {
  const std::string eff = gateway_url.empty() ? std::string("http://127.0.0.1:8787") : gateway_url;
  std::string out;
  if (win_exe) {
    out = "{\n"
          "  \"servers\": {\n"
          "    \"nflow\": {\n"
          "      \"type\": \"stdio\",\n"
          "      \"command\": \"nflow-mcp.exe\",\n"
          "      \"args\": [\"--url\", \"";
  } else {
    out = "{\n"
          "  \"mcpServers\": {\n"
          "    \"nflow\": {\n"
          "      \"command\": \"nflow-mcp\",\n"
          "      \"args\": [\"--url\", \"";
  }
  append_json_escaped(out, eff.c_str());
  out += "\"]\n"
         "    }\n"
         "  }\n"
         "}\n";
  return out;
}

struct StudioTabMeta {
  const char *id;
  const char *short_label;
  const char *gtk_label;
  const char *title;
  const char *subtitle;
};

inline size_t studio_tab_count() { return 5U; }

inline const StudioTabMeta *studio_tab_table() {
  static const StudioTabMeta kTabs[5] = {
      {"overview",
       "Overview",
       "Overview",
       "Gateway Overview & Administration",
       "Live metrics, semantic cache status, readiness checks, and GitHub Release updates."},
      {"providers",
       "Providers",
       "Providers",
       "Providers & Circuit Breakers",
       "Select a provider from the list to inspect endpoint details and circuit-breaker state."},
      {"traces",
       "Traces",
       "Traces & nbase",
       "Traces & Observability",
       "Select a trace from the list to inspect latency, status, tokens, and model details."},
      {"prompts",
       "Prompts",
       "Prompts & Evals",
       "Prompts & Evaluations",
       "Select a versioned prompt template to inspect its system prompt and metadata."},
      {"config",
       "Config",
       "Configuration",
       "Configuration & MCP Agent",
       "Manage nflowd endpoint URL and copy VS Code / GitHub Copilot .mcp.json configuration."}};
  return kTabs;
}

inline const StudioTabMeta &studio_tab_meta(int index) {
  const size_t n = studio_tab_count();
  const int clamped = (index >= 0 && static_cast<size_t>(index) < n) ? index : 0;
  return studio_tab_table()[clamped];
}

enum class StudioButtonVariant {
  SECONDARY = 0,
  PRIMARY = 1,
  DANGER = 2
};

inline StudioButtonVariant classify_studio_button_variant(bool is_primary, bool is_danger) {
  if (is_danger) return StudioButtonVariant::DANGER;
  if (is_primary) return StudioButtonVariant::PRIMARY;
  return StudioButtonVariant::SECONDARY;
}

inline const char *studio_button_variant_name(StudioButtonVariant variant) {
  switch (variant) {
    case StudioButtonVariant::PRIMARY: return "primary";
    case StudioButtonVariant::DANGER: return "danger";
    case StudioButtonVariant::SECONDARY:
    default: return "secondary";
  }
}

struct DetailOutputMeta {
  const char *title;
  const char *empty_hint;
};

inline DetailOutputMeta tab_detail_output_meta(int tab_index) {
  static const DetailOutputMeta kOut[5] = {
      {"GATEWAY TELEMETRY & READINESS", "Connect to nflowd to inspect readiness and live gateway stats."},
      {"PROVIDER INVENTORY & CIRCUIT BREAKERS", "Select or add an upstream LLM provider to inspect JSON config."},
      {"TRACES & NBASE SEMANTIC MEMORY", "Run semantic search or filter local request traces."},
      {"PROMPT TEMPLATE & EVAL OUTPUT", "Select a prompt template or run Test Chat / Eval / Compare."},
      {"GATEWAY CONFIGURATION & DIAGNOSTICS", "Apply gateway settings or inspect runtime diagnostics."}};
  const int idx = (tab_index >= 0 && tab_index < 5) ? tab_index : 0;
  return kOut[idx];
}

struct StudioSectionCopy {
  const char *mcp_divider;
  const char *providers_toolbar;
  const char *traces_toolbar;
  const char *prompts_toolbar;
};

inline StudioSectionCopy studio_section_copy() {
  return {"MCP AGENT & CLIENT CONFIG",
          "PROVIDER ACTIONS & CIRCUIT RESET",
          "TRACE FILTER & EXPORT",
          "PROMPT ACTIONS & EVAL"};
}

struct ProviderListItemCopy {
  std::string title;
  std::string subtitle;
  std::string badge;
  const char *tone;
};

inline ProviderListItemCopy format_provider_list_item(
    const char *name,
    const char *model_prefix,
    const char *host,
    int64_t port,
    const char *base_path,
    int64_t req_count,
    int64_t err_count,
    bool is_default,
    bool circuit_open) {
  ProviderListItemCopy out;
  out.title = (name && name[0] != '\0') ? name : "provider";
  if (is_default) out.title += " [DEFAULT]";
  if (model_prefix && model_prefix[0] != '\0') {
    out.title += "  (";
    out.title += model_prefix;
    out.title += ")";
  }
  const std::string ep_host = (host && host[0] != '\0') ? host : "127.0.0.1";
  const std::string ep_path = base_path ? base_path : "";
  out.subtitle = ep_host + ":" + std::to_string(static_cast<long long>(port)) + ep_path +
                 "  \xE2\x80\xA2  reqs=" + std::to_string(static_cast<long long>(req_count)) +
                 "  \xE2\x80\xA2  errs=" + std::to_string(static_cast<long long>(err_count));
  out.badge = circuit_open ? "CIRCUIT OPEN" : "CLOSED";
  out.tone = circuit_open ? "err" : "ok";
  return out;
}

struct TracePageResult {
  std::string page_json;
  std::string info;
  size_t page = 0U;
  size_t page_size = 10U;
  size_t total_items = 0U;
  size_t total_pages = 1U;
  size_t shown_from = 0U;
  size_t shown_to = 0U;
  bool can_prev = false;
  bool can_next = false;
};

inline TracePageResult paginate_traces_json(
    const std::string &filtered_json,
    size_t page,
    size_t page_size = 10U) {
  TracePageResult pg;
  pg.page_size = (page_size == 0U) ? 10U : page_size;
  pg.page_json = "{\"traces\":[]}";
  pg.info = "Page 0 of 0  (0 traces)";

  const size_t arr_start = detail::find_traces_array_start(filtered_json);
  if (arr_start == std::string::npos) return pg;

  std::vector<std::pair<size_t, size_t>> spans;
  size_t p = arr_start + 1U;
  size_t s = 0U, e = 0U;
  while (detail::next_json_object_span(filtered_json, p, s, e)) {
    spans.emplace_back(s, e);
  }
  pg.total_items = spans.size();
  if (pg.total_items == 0U) return pg;

  pg.total_pages = (pg.total_items + pg.page_size - 1U) / pg.page_size;
  pg.page = (page >= pg.total_pages) ? (pg.total_pages - 1U) : page;
  const size_t start_idx = pg.page * pg.page_size;
  const size_t end_idx = (start_idx + pg.page_size < pg.total_items)
                             ? (start_idx + pg.page_size)
                             : pg.total_items;
  pg.shown_from = start_idx + 1U;
  pg.shown_to = end_idx;
  pg.can_prev = (pg.page > 0U);
  pg.can_next = (pg.page + 1U < pg.total_pages);

  std::string out = "{\"traces\":[";
  for (size_t i = start_idx; i < end_idx; ++i) {
    if (i > start_idx) out.push_back(',');
    out.append(filtered_json, spans[i].first, spans[i].second - spans[i].first);
  }
  out += "]}";
  pg.page_json = std::move(out);
  pg.info = "Page " + std::to_string(static_cast<unsigned long long>(pg.page + 1U)) +
            " of " + std::to_string(static_cast<unsigned long long>(pg.total_pages)) +
            "  (" + std::to_string(static_cast<unsigned long long>(pg.shown_from)) + "-" +
            std::to_string(static_cast<unsigned long long>(pg.shown_to)) + " of " +
            std::to_string(static_cast<unsigned long long>(pg.total_items)) + ")";
  return pg;
}

struct StudioConfirmCopy {
  std::string title;
  std::string message;
  const char *confirm_label = "Confirm";
};

inline StudioConfirmCopy confirm_delete_provider_copy(const std::string &name) {
  const std::string safe = name.empty() ? std::string("provider") : name;
  return {
      "Delete Provider",
      "Delete provider '" + safe + "' from gateway routing?",
      "Delete"};
}

inline StudioConfirmCopy confirm_delete_prompt_copy(const std::string &name) {
  const std::string safe = name.empty() ? std::string("prompt") : name;
  return {
      "Delete Prompt",
      "Delete prompt '" + safe + "' and its stored versions?",
      "Delete"};
}

inline StudioConfirmCopy confirm_clear_cache_copy() {
  return {
      "Clear Exact Cache",
      "Clear all cached exact-match completion responses?",
      "Clear"};
}

inline StudioConfirmCopy confirm_clear_traces_copy() {
  return {
      "Clear Gateway Traces",
      "Clear all recorded gateway request traces permanently?",
      "Clear"};
}

struct TraceListItemCopy {
  std::string label;
  std::string title;
  std::string subtitle;
  std::string badge;
  bool badge_danger = false;
  bool badge_neutral = false;
};

inline TraceListItemCopy format_trace_list_item(
    int index,
    const std::string &model,
    const std::string &status,
    const std::string &latency_ms,
    const std::string &cache = "",
    const std::string &provider = "") {
  TraceListItemCopy out;
  const std::string safe_model = model.empty() ? std::string("trace") : model;
  const std::string safe_status = status.empty() ? std::string("-") : status;
  const std::string safe_lat = latency_ms.empty() ? std::string("0") : latency_ms;
  const std::string idx_prefix = "#" + std::to_string(index) + "  ";
  out.title = idx_prefix + safe_model;
  out.label = out.title + "  (" + safe_status + ", " + safe_lat + "ms)";
  out.subtitle = "status=" + safe_status + "  \xE2\x80\xA2  latency=" + safe_lat + "ms";
  if (!cache.empty()) {
    out.subtitle += "  \xE2\x80\xA2  cache=" + cache;
  }
  if (!provider.empty()) {
    out.subtitle += "  \xE2\x80\xA2  " + provider;
  }
  out.badge = safe_status;
  out.badge_danger = (!safe_status.empty() && safe_status[0] >= '4');
  out.badge_neutral = (safe_status == "-");
  return out;
}

inline std::string format_config_toggle_status(bool exact_on, bool semantic_on) {
  return std::string("Cache policy: Exact ") + (exact_on ? "ON" : "OFF") +
         " | Semantic " + (semantic_on ? "ON" : "OFF") + " (click Apply/Save to persist)";
}

inline const char *config_toggle_status_tone(bool exact_on, bool semantic_on) {
  return (!exact_on && !semantic_on) ? "warn" : "ok";
}

struct HealthStatusIndicators {
  std::string gateway_label = "CHECKING...";
  const char *gateway_tone = "neutral";
  std::string nbase_label = "nbase: ...";
  const char *nbase_tone = "neutral";
  bool nbase_reachable = false;
  bool semantic_cache = false;
  int64_t open_circuits = 0;
};

inline HealthStatusIndicators summarize_health_indicators(
    bool checked,
    bool online,
    const std::string &health_full_json) {
  HealthStatusIndicators out;
  if (!checked) return out;
  if (!online) {
    out.gateway_label = "OFFLINE";
    out.gateway_tone = "err";
    out.nbase_label = "nbase: OFFLINE";
    out.nbase_tone = "neutral";
    return out;
  }

  bool nb_ok = false;
  bool sem_on = false;
  int64_t open_cb = 0;
  if (!health_full_json.empty()) {
    (void)nflow_json_get_bool(health_full_json.c_str(), "nbase_reachable", &nb_ok);
    (void)nflow_json_get_bool(health_full_json.c_str(), "semantic_cache", &sem_on);
    (void)nflow_json_get_i64(health_full_json.c_str(), "open_circuits", &open_cb);
  }
  out.nbase_reachable = nb_ok;
  out.semantic_cache = sem_on;
  out.open_circuits = open_cb > 0 ? open_cb : 0;

  if (out.open_circuits > 0) {
    out.gateway_label = "DEGRADED (" + std::to_string(static_cast<long long>(out.open_circuits)) + " open)";
    out.gateway_tone = "warn";
  } else {
    out.gateway_label = "GATEWAY RUNNING";
    out.gateway_tone = "ok";
  }

  if (nb_ok) {
    out.nbase_label = "nbase: ONLINE";
    out.nbase_tone = "ok";
  } else if (sem_on) {
    out.nbase_label = "nbase: UNREACHABLE";
    out.nbase_tone = "warn";
  } else {
    out.nbase_label = "nbase: STANDBY";
    out.nbase_tone = "neutral";
  }
  return out;
}

struct McpAccordionCopy {
  const char *title = "VS Code / Copilot .mcp.json";
  const char *gtk_title = "VS Code / Copilot .mcp.json  (25 MCP tools)";
  const char *summary = "25 tools  |  Open";
};

inline McpAccordionCopy format_mcp_accordion_copy(bool expanded) {
  return {
      "VS Code / Copilot .mcp.json",
      "VS Code / Copilot .mcp.json  (25 MCP tools)",
      expanded ? "25 tools  |  Open" : "25 tools  |  Closed"};
}

struct StudioBreadcrumbCopy {
  const char *root = "nflow-studio";
  const char *section = "Overview";
};

inline StudioBreadcrumbCopy format_studio_breadcrumbs(int active_tab) {
  return {"nflow-studio", studio_tab_meta(active_tab).gtk_label};
}

struct StudioUpdateStepper {
  const char *labels[3] = {"Check", "Verify SHA-256", "Install"};
  int states[3] = {0, 0, 0};  // 0=pending, 1=active, 2=done
};

inline StudioUpdateStepper format_update_stepper(const std::string &status, bool busy) {
  StudioUpdateStepper st;
  const char *m = status.c_str();
  if (busy) {
    if (contains_ci_ascii(m, "download") || contains_ci_ascii(m, "verif") ||
        contains_ci_ascii(m, "sha-256") || contains_ci_ascii(m, "sha256")) {
      st.states[0] = 2;
      st.states[1] = 1;
      st.states[2] = 0;
    } else if (contains_ci_ascii(m, "install") || contains_ci_ascii(m, "launch")) {
      st.states[0] = 2;
      st.states[1] = 2;
      st.states[2] = 1;
    } else {
      st.states[0] = 1;
      st.states[1] = 0;
      st.states[2] = 0;
    }
    return st;
  }
  if (contains_ci_ascii(m, "verified & launched") || contains_ci_ascii(m, "launched") ||
      contains_ci_ascii(m, "installed")) {
    st.states[0] = 2;
    st.states[1] = 2;
    st.states[2] = 2;
  } else if (contains_ci_ascii(m, "up to date")) {
    st.states[0] = 2;
    st.states[1] = 0;
    st.states[2] = 0;
  } else if (contains_ci_ascii(m, "update available")) {
    st.states[0] = 2;
    st.states[1] = 1;
    st.states[2] = 0;
  } else if (contains_ci_ascii(m, "failed") || contains_ci_ascii(m, "error") ||
             contains_ci_ascii(m, "could not")) {
    if (contains_ci_ascii(m, "sha-256") || contains_ci_ascii(m, "sha256") ||
        contains_ci_ascii(m, "verif") || contains_ci_ascii(m, "download")) {
      st.states[0] = 2;
      st.states[1] = 1;
      st.states[2] = 0;
    } else {
      st.states[0] = 1;
      st.states[1] = 0;
      st.states[2] = 0;
    }
  }
  return st;
}

struct StudioSpinnerState {
  bool active = false;
  int size_px = 16;
  std::string label;
};

inline StudioSpinnerState format_activity_spinner(
    bool overview_loaded,
    bool upd_busy,
    const std::string &upd_status) {
  StudioSpinnerState sp;
  if (upd_busy) {
    sp.active = true;
    sp.size_px = 16;
    sp.label = !upd_status.empty() ? upd_status : "Checking GitHub Releases...";
    return sp;
  }
  if (!overview_loaded) {
    sp.active = true;
    sp.size_px = 16;
    sp.label = "Connecting to nflowd AI Gateway...";
    return sp;
  }
  return sp;
}

enum class StudioShortcutAction {
  NONE = 0,
  TAB_OVERVIEW,
  TAB_PROVIDERS,
  TAB_TRACES,
  TAB_PROMPTS,
  TAB_CONFIG,
  REFRESH,
  TOGGLE_THEME,
  FOCUS_TRACE_SEARCH
};

struct StudioShortcutHint {
  const char *keys[2];
  size_t key_count;
  const char *label;
};

inline size_t studio_shortcut_hint_count() {
  return 4U;
}

inline const StudioShortcutHint *studio_shortcut_hints() {
  static const StudioShortcutHint kHints[4] = {
      {{"Ctrl", "1-5"}, 2U, "Tabs"},
      {{"Ctrl", "R"}, 2U, "Refresh"},
      {{"Ctrl", "F"}, 2U, "Search"},
      {{"Ctrl", "D"}, 2U, "Theme"},
  };
  return kHints;
}

inline StudioShortcutAction resolve_studio_shortcut(
    bool ctrl,
    unsigned int key_code,
    bool is_f5 = false) {
  if (is_f5) return StudioShortcutAction::REFRESH;
  if (!ctrl) return StudioShortcutAction::NONE;
  if (key_code >= 'a' && key_code <= 'z') {
    key_code -= static_cast<unsigned int>('a' - 'A');
  }
  switch (key_code) {
    case '1': return StudioShortcutAction::TAB_OVERVIEW;
    case '2': return StudioShortcutAction::TAB_PROVIDERS;
    case '3': return StudioShortcutAction::TAB_TRACES;
    case '4': return StudioShortcutAction::TAB_PROMPTS;
    case '5': return StudioShortcutAction::TAB_CONFIG;
    case 'R': return StudioShortcutAction::REFRESH;
    case 'D': return StudioShortcutAction::TOGGLE_THEME;
    case 'F': return StudioShortcutAction::FOCUS_TRACE_SEARCH;
    default: return StudioShortcutAction::NONE;
  }
}

inline int shortcut_target_tab(StudioShortcutAction action) {
  switch (action) {
    case StudioShortcutAction::TAB_OVERVIEW: return 0;
    case StudioShortcutAction::TAB_PROVIDERS: return 1;
    case StudioShortcutAction::TAB_TRACES: return 2;
    case StudioShortcutAction::TAB_PROMPTS: return 3;
    case StudioShortcutAction::TAB_CONFIG: return 4;
    case StudioShortcutAction::FOCUS_TRACE_SEARCH: return 2;
    default: return -1;
  }
}

inline const char *format_copy_button_label(const char *idle_label, bool copied) {
  if (copied) return "Copied!";
  return (idle_label && idle_label[0] != '\0') ? idle_label : "Copy";
}

struct CacheModeTagCopy {
  const char *label;
  const char *tone;
};

inline CacheModeTagCopy format_cache_mode_tag(bool exact_on, bool semantic_on) {
  if (exact_on && semantic_on) return {"Exact + Semantic", "ok"};
  if (exact_on) return {"Exact Only", "ok"};
  if (semantic_on) return {"Semantic Only", "warn"};
  return {"Cache Off", "neutral"};
}

struct StudioAvatarCopy {
  const char *label;
  const char *tooltip;
  const char *tone;
};

inline StudioAvatarCopy format_gateway_avatar(bool online) {
  if (online) return {"N Flow", "nflow Gateway Online", "ok"};
  return {"N Flow", "nflow Gateway Offline", "neutral"};
}

struct GatewayTimelineEntry {
  std::string title;
  std::string meta;
  std::string desc;
  std::string tone = "neutral";
};

inline std::array<GatewayTimelineEntry, 3U> build_gateway_timeline(
    bool online,
    bool exact_on,
    bool semantic_on,
    size_t provider_count,
    const std::string &upd_status) {
  std::array<GatewayTimelineEntry, 3U> out;

  out[0].title = "Gateway";
  out[0].meta = online ? "Online" : "Offline";
  out[0].desc = online
      ? (std::to_string(static_cast<unsigned long long>(provider_count)) +
         (provider_count == 1U ? " provider active" : " providers active"))
      : "Start nflowd or check URL";
  out[0].tone = online ? "ok" : "err";

  const auto ctag = format_cache_mode_tag(exact_on, semantic_on);
  out[1].title = "Cache";
  out[1].meta = ctag.label;
  out[1].desc = (exact_on && semantic_on)
      ? "Exact + nbase semantic ready"
      : (exact_on
             ? "Exact in-memory cache enabled"
             : (semantic_on ? "Semantic vector cache enabled" : "All cache layers disabled"));
  out[1].tone = ctag.tone;

  out[2].title = "Updates";
  out[2].meta = upd_status.empty() ? "Not checked yet." : upd_status;
  out[2].desc = "";
  const char *utone = infer_status_tone(out[2].meta);
  out[2].tone = (utone && utone[0] != '\0') ? utone : "neutral";
  return out;
}

struct StudioCalloutCopy {
  const char *title;
  const char *body;
  const char *tone;
};

inline bool is_loopback_gateway_url(const std::string &url) {
  if (url.empty()) return true;
  char h[128] = {0};
  uint16_t p = 8787;
  if (!nflow_parse_http_url(url.c_str(), h, sizeof(h), &p, nullptr, 0) || h[0] == '\0') {
    return false;
  }
  std::string host(h);
  for (char &ch : host) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return host == "127.0.0.1" || host == "localhost" || host == "::1" ||
         host == "[::1]" || host.rfind("127.", 0U) == 0U;
}

inline StudioCalloutCopy format_mcp_callout(const std::string &url) {
  if (!is_loopback_gateway_url(url)) {
    return {
        "Non-Loopback MCP Endpoint",
        "Keep API keys in NFLOW_API_KEY env vars and never commit secrets inside .mcp.json.",
        "warn"};
  }
  return {
      "Local MCP Security Note",
      "Load API keys from NFLOW_API_KEY in your shell or IDE env; avoid committing secrets in .mcp.json.",
      "neutral"};
}

}  // namespace nflow_studio_cli

#endif
