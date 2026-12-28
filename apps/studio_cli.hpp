#ifndef NFLOW_STUDIO_CLI_HPP
#define NFLOW_STUDIO_CLI_HPP

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#endif

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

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

}  // namespace nflow_studio_cli

#endif
