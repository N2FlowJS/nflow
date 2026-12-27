#ifndef NFLOW_UPDATER_H
#define NFLOW_UPDATER_H

#include "nflow.h"
#include "json.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

#define NFLOW_UPDATE_DEFAULT_REPO "N2FlowJS/nflow"

typedef struct nflow_update_info {
  char current[32];
  char latest[64];
  char tag[64];
  char release_url[512];
  char asset_name[128];
  char download_url[512];
  char checksums_url[512];
  bool update_available;
} nflow_update_info_t;

static inline bool nflow_upd_valid_repo(const char *repo) {
  if (!repo || repo[0] == '\0' || strlen(repo) > 120U || strstr(repo, "..") != NULL) return false;
  const char *slash = strchr(repo, '/');
  if (!slash || slash == repo || slash[1] == '\0' || strchr(slash + 1, '/') != NULL) return false;
  if ((slash - repo == 1 && repo[0] == '.') || strcmp(slash + 1, ".") == 0) return false;
  for (const char *p = repo; *p != '\0'; p++) {
    if (*p == '/') continue;
    unsigned char ch = (unsigned char)*p;
    if (!(isalnum(ch) || ch == '.' || ch == '_' || ch == '-')) return false;
  }
  return true;
}

static inline bool nflow_upd_valid_tag(const char *tag) {
  if (!tag || tag[0] == '\0' || strcmp(tag, ".") == 0 || strlen(tag) > 64U || strstr(tag, "..") != NULL) {
    return false;
  }
  for (const char *p = tag; *p != '\0'; p++) {
    unsigned char ch = (unsigned char)*p;
    if (!(isalnum(ch) || ch == '.' || ch == '_' || ch == '-')) return false;
  }
  return true;
}

static inline bool nflow_upd_valid_url(const char *url) {
  if (!url || url[0] == '\0' || strlen(url) > 500U) return false;
  if (strncmp(url, "https://github.com/", 19U) != 0 &&
      strncmp(url, "https://objects.githubusercontent.com/", 38U) != 0 &&
      strncmp(url, "https://release-assets.githubusercontent.com/", 45U) != 0 &&
      strncmp(url, "https://api.github.com/", 23U) != 0) {
    return false;
  }
  for (const char *p = url; *p != '\0'; p++) {
    unsigned char ch = (unsigned char)*p;
    if (ch <= 32U || ch >= 127U ||
        ch == '\'' || ch == '"' || ch == '`' || ch == '$' || ch == ';' ||
        ch == '|' || ch == '&' || ch == '<' || ch == '>' || ch == '\\') {
      return false;
    }
  }
  return true;
}

static inline bool nflow_upd_valid_asset(const char *name) {
  if (!name || name[0] == '\0' || strcmp(name, ".") == 0 || strlen(name) > 120U || strstr(name, "..") != NULL) {
    return false;
  }
  for (const char *p = name; *p != '\0'; p++) {
    unsigned char ch = (unsigned char)*p;
    if (!(isalnum(ch) || ch == '.' || ch == '_' || ch == '-')) return false;
  }
  return true;
}

static inline bool nflow_upd_ends_with(const char *s, const char *suffix) {
  size_t sl = strlen(s), xl = strlen(suffix);
  return sl >= xl && strcmp(s + sl - xl, suffix) == 0;
}

static inline bool nflow_upd_parse_semver(const char *s, int *maj, int *min, int *pat) {
  if (!s || !maj || !min || !pat) return false;
  if (s[0] == 'v' || s[0] == 'V') s++;
  int a = 0, b = 0, c = 0;
  if (sscanf(s, "%d.%d.%d", &a, &b, &c) != 3 || a < 0 || b < 0 || c < 0) return false;
  *maj = a; *min = b; *pat = c;
  return true;
}

static inline int nflow_upd_cmp_semver(const char *a, const char *b) {
  int ma = 0, mna = 0, pa = 0, mb = 0, mnb = 0, pb = 0;
  if (!nflow_upd_parse_semver(a, &ma, &mna, &pa) || !nflow_upd_parse_semver(b, &mb, &mnb, &pb)) {
    return strcmp(a ? a : "", b ? b : "");
  }
  if (ma != mb) return (ma > mb) ? 1 : -1;
  if (mna != mnb) return (mna > mnb) ? 1 : -1;
  if (pa != pb) return (pa > pb) ? 1 : -1;
  return 0;
}

#ifdef _WIN32
static DWORD g_nflow_upd_last_status = 0;
static DWORD g_nflow_upd_last_err = 0;

static inline bool nflow_upd_winhttp_resolve_latest_tag(const char *repo, char *tag_out, size_t tcap) {
  if (!repo || !tag_out || tcap == 0U) return false;
  tag_out[0] = '\0';
  wchar_t wpath[512];
  char path[512];
  snprintf(path, sizeof(path), "/%s/releases/latest", repo);
  if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 512) <= 0) return false;

  HINTERNET hSession = WinHttpOpen(L"nflow-updater/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!hSession) { g_nflow_upd_last_err = GetLastError(); return false; }
  WinHttpSetTimeouts(hSession, 10000, 10000, 15000, 15000);
  HINTERNET hConnect = WinHttpConnect(hSession, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
  if (!hConnect) { g_nflow_upd_last_err = GetLastError(); WinHttpCloseHandle(hSession); return false; }
  HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", wpath, NULL,
                                      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
  if (!hReq) { g_nflow_upd_last_err = GetLastError(); WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return false; }
  DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
  WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
  bool ok = WinHttpSendRequest(hReq, L"User-Agent: nflow-updater/1.0\r\n", (DWORD)-1L,
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hReq, NULL);
  if (ok) {
    DWORD status = 0, ssz = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);
    g_nflow_upd_last_status = status;
    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
      wchar_t wloc[512] = {0};
      DWORD lsz = sizeof(wloc);
      if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                              wloc, &lsz, WINHTTP_NO_HEADER_INDEX)) {
        char loc[512] = {0};
        WideCharToMultiByte(CP_UTF8, 0, wloc, -1, loc, sizeof(loc) - 1, NULL, NULL);
        const char *marker = strstr(loc, "/releases/tag/");
        if (marker) {
          marker += 14;
          size_t len = strlen(marker);
          while (len > 0 && (marker[len - 1] == '/' || marker[len - 1] == '\r' || marker[len - 1] == '\n')) len--;
          if (len > 0 && len < tcap) {
            memcpy(tag_out, marker, len);
            tag_out[len] = '\0';
            WinHttpCloseHandle(hReq);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return true;
          }
        }
      }
    }
  } else {
    g_nflow_upd_last_err = GetLastError();
  }
  WinHttpCloseHandle(hReq);
  WinHttpCloseHandle(hConnect);
  WinHttpCloseHandle(hSession);
  return false;
}

static inline bool nflow_upd_winhttp_get(const char *url, const char *dest_path, char **out_buf, size_t *out_len) {
  g_nflow_upd_last_status = 0;
  g_nflow_upd_last_err = 0;
  if (out_buf) *out_buf = NULL;
  if (out_len) *out_len = 0U;
  if (!url) return false;

  wchar_t wurl[1024];
  if (MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 1024) <= 0) return false;

  URL_COMPONENTS uc;
  memset(&uc, 0, sizeof(uc));
  uc.dwStructSize = sizeof(uc);
  wchar_t host[256] = {0}, path[1024] = {0};
  uc.lpszHostName = host; uc.dwHostNameLength = 256;
  uc.lpszUrlPath = path; uc.dwUrlPathLength = 1024;
  if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) return false;

  HINTERNET hSession = WinHttpOpen(L"nflow-updater/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!hSession) return false;
  WinHttpSetTimeouts(hSession, 15000, 15000, 30000, 120000);

  HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
  if (!hConnect) { WinHttpCloseHandle(hSession); return false; }

  DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
  HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", path[0] ? path : L"/", NULL,
                                      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
  if (!hReq) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return false; }

  DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
  WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
  const wchar_t *hdrs = L"Accept: application/vnd.github+json\r\nUser-Agent: nflow-updater/1.0\r\n";
  bool ok = WinHttpSendRequest(hReq, hdrs, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hReq, NULL);
  if (ok) {
    DWORD status = 0, ssz = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);
    g_nflow_upd_last_status = status;
    if (status < 200 || status >= 300) ok = false;
  } else {
    g_nflow_upd_last_err = GetLastError();
  }

  FILE *fp = NULL;
  char *buf = NULL;
  size_t cap = 16384U, len = 0U;
  if (ok && dest_path) {
    fp = fopen(dest_path, "wb");
    if (!fp) ok = false;
  } else if (ok) {
    buf = (char *)malloc(cap);
    if (!buf) ok = false;
  }

  if (ok) {
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
      char chunk[8192];
      DWORD to_read = avail < sizeof(chunk) ? avail : (DWORD)sizeof(chunk);
      DWORD nread = 0;
      if (!WinHttpReadData(hReq, chunk, to_read, &nread) || nread == 0) break;
      if (fp) {
        if (fwrite(chunk, 1U, nread, fp) != nread) { ok = false; break; }
      } else {
        if (len + nread + 1U > cap) {
          if (cap > 4U * 1024U * 1024U) { ok = false; break; }
          cap *= 2U;
          char *nb = (char *)realloc(buf, cap);
          if (!nb) { ok = false; break; }
          buf = nb;
        }
        memcpy(buf + len, chunk, nread);
        len += nread;
      }
    }
  }

  if (fp) fclose(fp);
  if (ok && buf) {
    buf[len] = '\0';
    if (out_buf) *out_buf = buf; else free(buf);
    if (out_len) *out_len = len;
  } else {
    free(buf);
    if (dest_path && !ok) (void)remove(dest_path);
  }
  WinHttpCloseHandle(hReq);
  WinHttpCloseHandle(hConnect);
  WinHttpCloseHandle(hSession);
  return ok;
}
#endif

static inline bool nflow_upd_find_asset(const char *json, const char *suffix, char *name_out, size_t ncap, char *url_out, size_t ucap) {
  const char *p = json;
  while ((p = strstr(p, "\"browser_download_url\"")) != NULL) {
    const char *colon = strchr(p + 22, ':');
    if (!colon) break;
    while (*colon == ':' || *colon == ' ' || *colon == '\t') colon++;
    if (*colon != '"') { p += 22; continue; }
    colon++;
    char u[512];
    size_t uj = 0;
    while (colon[uj] && colon[uj] != '"' && uj + 1 < sizeof(u)) { u[uj] = colon[uj]; uj++; }
    u[uj] = '\0';
    const char *base = strrchr(u, '/');
    base = base ? (base + 1) : u;
    if (nflow_upd_valid_asset(base) && nflow_upd_valid_url(u) && nflow_upd_ends_with(base, suffix)) {
      if (name_out && ncap > 0) snprintf(name_out, ncap, "%s", base);
      if (url_out && ucap > 0) snprintf(url_out, ucap, "%s", u);
      return true;
    }
    p += 22;
  }
  return false;
}

static inline bool nflow_updater_check_tag(const char *repo, const char *req_tag,
                                           nflow_update_info_t *out, char *err_buf, size_t err_cap) {
  if (!out) return false;
  memset(out, 0, sizeof(*out));
  snprintf(out->current, sizeof(out->current), "%s", NFLOW_VERSION_STR);
  const char *r = (repo && repo[0] != '\0') ? repo : NFLOW_UPDATE_DEFAULT_REPO;
  if (!nflow_upd_valid_repo(r)) {
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "invalid repository format (expected owner/name)");
    return false;
  }
  const char *t = (req_tag && req_tag[0] != '\0') ? req_tag : "latest";
  bool is_latest = (strcmp(t, "latest") == 0);

  char api_url[512];
  if (is_latest) {
    snprintf(api_url, sizeof(api_url), "https://api.github.com/repos/%s/releases/latest", r);
  } else {
    if (!nflow_upd_valid_tag(t)) {
      if (err_buf && err_cap) snprintf(err_buf, err_cap, "invalid release tag");
      return false;
    }
    snprintf(api_url, sizeof(api_url), "https://api.github.com/repos/%s/releases/tags/%s", r, t);
  }

  char *raw = NULL;
  size_t raw_len = 0;
#ifdef _WIN32
  if (!nflow_upd_winhttp_get(api_url, NULL, &raw, &raw_len) || !raw) {
    /* Fallback to github.com/<repo>/releases/latest redirect (bypasses 60 req/hr API limit). */
    char fb_tag[64] = {0};
    if (is_latest && nflow_upd_winhttp_resolve_latest_tag(r, fb_tag, sizeof(fb_tag))) {
      snprintf(out->tag, sizeof(out->tag), "%s", fb_tag);
      const char *ver = (fb_tag[0] == 'v' || fb_tag[0] == 'V') ? (fb_tag + 1) : fb_tag;
      snprintf(out->latest, sizeof(out->latest), "%s", ver);
      snprintf(out->release_url, sizeof(out->release_url),
               "https://github.com/%s/releases/tag/%s", r, fb_tag);
      out->update_available = (nflow_upd_cmp_semver(out->latest, out->current) > 0);
      snprintf(out->asset_name, sizeof(out->asset_name), "nflow-%s-windows-x64-setup.exe", ver);
      snprintf(out->download_url, sizeof(out->download_url),
               "https://github.com/%s/releases/download/%s/%s", r, fb_tag, out->asset_name);
      snprintf(out->checksums_url, sizeof(out->checksums_url),
               "https://github.com/%s/releases/download/%s/SHA256SUMS.txt", r, fb_tag);
      return true;
    }
    if (err_buf && err_cap) {
      snprintf(err_buf, err_cap, "GitHub check failed (HTTP %lu / err %lu)",
               (unsigned long)g_nflow_upd_last_status, (unsigned long)g_nflow_upd_last_err);
    }
    return false;
  }
#else
  char cmd[768];
  snprintf(cmd, sizeof(cmd),
           "curl -sfL --max-time 10 -H 'Accept: application/vnd.github+json' "
           "-H 'User-Agent: nflow-updater/1.0' '%s'", api_url);
  FILE *fp = popen(cmd, "r");
  if (!fp) {
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "failed to invoke curl");
    return false;
  }
  raw = (char *)malloc(262144);
  if (!raw) { pclose(fp); return false; }
  size_t n = 0;
  while (raw_len + 1 < 262144 && (n = fread(raw + raw_len, 1, 262143 - raw_len, fp)) > 0) raw_len += n;
  raw[raw_len] = '\0';
  if (pclose(fp) != 0 || raw_len == 0) {
    free(raw);
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "curl failed to fetch GitHub release");
    return false;
  }
#endif

  char tag[64] = {0};
  if (!nflow_json_get_string(raw, "tag_name", tag, sizeof(tag))) {
    free(raw);
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "missing tag_name in GitHub response");
    return false;
  }
  snprintf(out->tag, sizeof(out->tag), "%s", tag);
  const char *ver = (tag[0] == 'v' || tag[0] == 'V') ? (tag + 1) : tag;
  snprintf(out->latest, sizeof(out->latest), "%s", ver);
  snprintf(out->release_url, sizeof(out->release_url),
           "https://github.com/%s/releases/tag/%s", r, tag);
  out->update_available = (nflow_upd_cmp_semver(out->latest, out->current) > 0);

  (void)nflow_upd_find_asset(raw, "SHA256SUMS.txt", NULL, 0, out->checksums_url, sizeof(out->checksums_url));
#ifdef _WIN32
  if (!nflow_upd_find_asset(raw, "windows-x64-setup.exe", out->asset_name, sizeof(out->asset_name), out->download_url, sizeof(out->download_url))) {
    (void)nflow_upd_find_asset(raw, "setup.exe", out->asset_name, sizeof(out->asset_name), out->download_url, sizeof(out->download_url));
  }
#else
  if (!nflow_upd_find_asset(raw, ".deb", out->asset_name, sizeof(out->asset_name), out->download_url, sizeof(out->download_url))) {
    if (!nflow_upd_find_asset(raw, ".rpm", out->asset_name, sizeof(out->asset_name), out->download_url, sizeof(out->download_url))) {
      (void)nflow_upd_find_asset(raw, ".tar.gz", out->asset_name, sizeof(out->asset_name), out->download_url, sizeof(out->download_url));
    }
  }
#endif
  free(raw);
  return true;
}

static inline bool nflow_updater_check(nflow_update_info_t *out, char *err_buf, size_t err_cap) {
  return nflow_updater_check_tag(NFLOW_UPDATE_DEFAULT_REPO, "latest", out, err_buf, err_cap);
}

static inline bool nflow_updater_download_file(const char *url, const char *dest_path) {
  if (!nflow_upd_valid_url(url) || !dest_path || dest_path[0] == '\0') return false;
#ifdef _WIN32
  return nflow_upd_winhttp_get(url, dest_path, NULL, NULL);
#else
  char cmd[1280];
  snprintf(cmd, sizeof(cmd), "curl -fsSL --max-time 120 -o \"%s\" \"%s\"", dest_path, url);
  return system(cmd) == 0;
#endif
}

static inline bool nflow_updater_find_sha256(const char *sums_path, const char *asset_name, char out_hex[65]) {
  FILE *fp = fopen(sums_path, "r");
  if (!fp) return false;
  char line[512];
  bool found = false;
  while (fgets(line, sizeof(line), fp) != NULL) {
    char hex[128], fname[256];
    if (sscanf(line, "%127s %255s", hex, fname) == 2 && strlen(hex) == 64U) {
      const char *base = (fname[0] == '*') ? (fname + 1) : fname;
      if (strcmp(base, asset_name) == 0) {
        for (size_t i = 0; i < 64U; i++) out_hex[i] = (char)tolower((unsigned char)hex[i]);
        out_hex[64] = '\0';
        found = true;
        break;
      }
    }
  }
  fclose(fp);
  return found;
}

static inline bool nflow_updater_compute_sha256(const char *path, char out_hex[65]) {
#ifdef _WIN32
  BCRYPT_ALG_HANDLE hAlg = NULL;
  BCRYPT_HASH_HANDLE hHash = NULL;
  FILE *fp = fopen(path, "rb");
  if (!fp) return false;
  if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0) { fclose(fp); return false; }
  if (BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0) != 0) {
    BCryptCloseAlgorithmProvider(hAlg, 0); fclose(fp); return false;
  }
  bool ok = true;
  unsigned char buf[8192];
  size_t nread;
  while ((nread = fread(buf, 1U, sizeof(buf), fp)) > 0U) {
    if (BCryptHashData(hHash, buf, (ULONG)nread, 0) != 0) { ok = false; break; }
  }
  fclose(fp);
  unsigned char digest[32];
  if (ok && BCryptFinishHash(hHash, digest, 32, 0) == 0) {
    static const char hx[] = "0123456789abcdef";
    for (size_t i = 0; i < 32U; i++) {
      out_hex[i * 2U] = hx[(digest[i] >> 4) & 0x0fU];
      out_hex[i * 2U + 1U] = hx[digest[i] & 0x0fU];
    }
    out_hex[64] = '\0';
  } else {
    ok = false;
  }
  BCryptDestroyHash(hHash);
  BCryptCloseAlgorithmProvider(hAlg, 0);
  return ok;
#else
  char cmd[1024];
  snprintf(cmd, sizeof(cmd), "sha256sum \"%s\" 2>/dev/null", path);
  FILE *fp = popen(cmd, "r");
  if (!fp) return false;
  char out[128] = {0};
  size_t n = fread(out, 1, sizeof(out) - 1, fp);
  int rc = pclose(fp);
  if (rc != 0 || n < 64U) return false;
  for (size_t i = 0; i < 64U; i++) {
    if (!isxdigit((unsigned char)out[i])) return false;
    out_hex[i] = (char)tolower((unsigned char)out[i]);
  }
  out_hex[64] = '\0';
  return true;
#endif
}

static inline bool nflow_updater_install(const nflow_update_info_t *info, char *err_buf, size_t err_cap) {
  if (!info || !nflow_upd_valid_asset(info->asset_name) ||
      !nflow_upd_valid_url(info->download_url) ||
      !nflow_upd_valid_url(info->checksums_url)) {
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "missing valid asset or SHA256SUMS.txt URL");
    return false;
  }

  char asset_path[512], sums_path[512];
#ifdef _WIN32
  const char *tmp = getenv("TEMP");
  if (!tmp || !tmp[0]) tmp = ".";
  snprintf(asset_path, sizeof(asset_path), "%s\\%s", tmp, info->asset_name);
  snprintf(sums_path, sizeof(sums_path), "%s\\nflow-SHA256SUMS.txt", tmp);
#else
  snprintf(asset_path, sizeof(asset_path), "/tmp/%s", info->asset_name);
  snprintf(sums_path, sizeof(sums_path), "/tmp/nflow-SHA256SUMS.txt");
#endif

  if (!nflow_updater_download_file(info->checksums_url, sums_path)) {
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "failed to download SHA256SUMS.txt");
    return false;
  }
  char expected[65];
  if (!nflow_updater_find_sha256(sums_path, info->asset_name, expected)) {
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "checksum not found in SHA256SUMS.txt");
    return false;
  }
  if (!nflow_updater_download_file(info->download_url, asset_path)) {
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "failed to download installer asset");
    return false;
  }
  char actual[65];
  if (!nflow_updater_compute_sha256(asset_path, actual) || strcmp(expected, actual) != 0) {
    (void)remove(asset_path);
    if (err_buf && err_cap) snprintf(err_buf, err_cap, "SHA-256 verification failed");
    return false;
  }

#ifdef _WIN32
  /* Brief pause lets AV Auto-Protect release the freshly written file handle. */
  Sleep(350);
  /* Launch verified installer interactively (visible wizard, no silent "/S").
   * Prefer CreateProcessA (works reliably from worker threads without COM). */
  STARTUPINFOA si;
  PROCESS_INFORMATION pi;
  memset(&si, 0, sizeof(si));
  memset(&pi, 0, sizeof(pi));
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_SHOWNORMAL;
  char cmd_line[540];
  snprintf(cmd_line, sizeof(cmd_line), "\"%s\"", asset_path);
  BOOL started = CreateProcessA(asset_path, cmd_line, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
  if (started) {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (err_buf && err_cap) {
      snprintf(err_buf, err_cap, "Verified & launched: %s", info->asset_name);
    }
    return true;
  }
  DWORD cp_err = GetLastError();
  const char *verb = (cp_err == ERROR_ACCESS_DENIED || cp_err == ERROR_ELEVATION_REQUIRED) ? "runas" : "open";
  HINSTANCE hres = ShellExecuteA(NULL, verb, asset_path, NULL, NULL, SW_SHOWNORMAL);
  if ((intptr_t)hres > 32) {
    if (err_buf && err_cap) {
      snprintf(err_buf, err_cap, "Verified & launched (%s): %s", verb, info->asset_name);
    }
    return true;
  }
  if (err_buf && err_cap) {
    snprintf(err_buf, err_cap, "Saved: %s (launch err %lu/%ld)",
             info->asset_name, (unsigned long)cp_err, (long)(intptr_t)hres);
  }
  return true;
#else
  char cmd[1024];
  bool is_root = (geteuid() == 0);
  if (nflow_upd_ends_with(info->asset_name, ".deb")) {
    snprintf(cmd, sizeof(cmd), "%sdpkg -i \"%s\"", is_root ? "" : "sudo ", asset_path);
    if (system(cmd) != 0) {
      if (err_buf && err_cap) snprintf(err_buf, err_cap, "dpkg install failed");
      return false;
    }
    return true;
  }
  if (nflow_upd_ends_with(info->asset_name, ".rpm")) {
    snprintf(cmd, sizeof(cmd), "%srpm -Uvh \"%s\"", is_root ? "" : "sudo ", asset_path);
    if (system(cmd) != 0) {
      if (err_buf && err_cap) snprintf(err_buf, err_cap, "rpm install failed");
      return false;
    }
    return true;
  }
  if (err_buf && err_cap) snprintf(err_buf, err_cap, "verified archive downloaded (%s); extract manually", info->asset_name);
  return false;
#endif
}

#endif /* NFLOW_UPDATER_H */
