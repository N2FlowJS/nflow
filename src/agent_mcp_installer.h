#ifndef NFLOW_AGENT_MCP_INSTALLER_H
#define NFLOW_AGENT_MCP_INSTALLER_H

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct nflow_mcp_install_result {
  bool ok;
  char agent[32];
  char path[1024];
  char command[512];
  char message[1280];
} nflow_mcp_install_result_t;

static inline bool nflow_mcpi_file_exists(const char *path) {
  struct stat st;
  return path && path[0] != '\0' && stat(path, &st) == 0;
}

static inline bool nflow_mcpi_mkdir_p(const char *dir_path) {
  if (!dir_path || dir_path[0] == '\0') return false;
  char tmp[1024];
  size_t len = strlen(dir_path);
  if (len >= sizeof(tmp)) return false;
  memcpy(tmp, dir_path, len + 1U);

  for (size_t i = 1U; i < len; i++) {
    if (tmp[i] == '/' || tmp[i] == '\\') {
      if (i == 2U && tmp[1] == ':') continue;
      char saved = tmp[i];
      tmp[i] = '\0';
#ifdef _WIN32
      (void)CreateDirectoryA(tmp, NULL);
#else
      (void)mkdir(tmp, 0755);
#endif
      tmp[i] = saved;
    }
  }
#ifdef _WIN32
  if (CreateDirectoryA(tmp, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) return true;
  return nflow_mcpi_file_exists(tmp);
#else
  if (mkdir(tmp, 0755) == 0 || errno == EEXIST) return true;
  return nflow_mcpi_file_exists(tmp);
#endif
}

static inline bool nflow_mcpi_ensure_parent_dir(const char *file_path) {
  if (!file_path || file_path[0] == '\0') return false;
  const char *last_slash = strrchr(file_path, '/');
  const char *last_bslash = strrchr(file_path, '\\');
  const char *sep = last_slash;
  if (last_bslash && (!sep || last_bslash > sep)) sep = last_bslash;
  if (!sep || sep == file_path) return true;

  size_t dlen = (size_t)(sep - file_path);
  if (dlen == 2U && file_path[1] == ':') return true;
  char dir[1024];
  if (dlen >= sizeof(dir)) return false;
  memcpy(dir, file_path, dlen);
  dir[dlen] = '\0';
  return nflow_mcpi_mkdir_p(dir);
}

static inline void nflow_mcpi_escape_str(const char *src, char *dst, size_t dst_cap) {
  if (!dst || dst_cap == 0U) return;
  size_t j = 0U;
  for (size_t i = 0U; src && src[i] != '\0' && j + 2U < dst_cap; i++) {
    char ch = src[i];
    if (ch == '\\' || ch == '"') {
      dst[j++] = '\\';
      dst[j++] = ch;
    } else if (ch != '\n' && ch != '\r') {
      dst[j++] = ch;
    }
  }
  dst[j] = '\0';
}

static inline void nflow_mcpi_resolve_command(char *out, size_t out_cap) {
  if (!out || out_cap == 0U) return;
#ifdef _WIN32
  const char *pf = getenv("ProgramFiles");
  if (pf && pf[0] != '\0') {
    char cand[512];
    int n = snprintf(cand, sizeof(cand), "%s\\nflow\\bin\\nflow-mcp.exe", pf);
    if (n > 0 && (size_t)n < sizeof(cand) && nflow_mcpi_file_exists(cand)) {
      snprintf(out, out_cap, "%s", cand);
      return;
    }
  }
  const char *local_app = getenv("LOCALAPPDATA");
  if (local_app && local_app[0] != '\0') {
    char cand[512];
    int n = snprintf(cand, sizeof(cand), "%s\\nflow\\bin\\nflow-mcp.exe", local_app);
    if (n > 0 && (size_t)n < sizeof(cand) && nflow_mcpi_file_exists(cand)) {
      snprintf(out, out_cap, "%s", cand);
      return;
    }
  }
  snprintf(out, out_cap, "nflow-mcp");
#else
  const char *home = getenv("HOME");
  if (home && home[0] != '\0') {
    char cand[512];
    int n = snprintf(cand, sizeof(cand), "%s/.local/bin/nflow-mcp", home);
    if (n > 0 && (size_t)n < sizeof(cand) && nflow_mcpi_file_exists(cand)) {
      snprintf(out, out_cap, "%s", cand);
      return;
    }
  }
  if (nflow_mcpi_file_exists("/usr/local/bin/nflow-mcp")) {
    snprintf(out, out_cap, "/usr/local/bin/nflow-mcp");
    return;
  }
  if (nflow_mcpi_file_exists("/usr/bin/nflow-mcp")) {
    snprintf(out, out_cap, "/usr/bin/nflow-mcp");
    return;
  }
  snprintf(out, out_cap, "nflow-mcp");
#endif
}

static inline bool nflow_mcpi_resolve_path(const char *agent, char *out, size_t out_cap) {
  if (!agent || !out || out_cap == 0U) return false;
#ifdef _WIN32
  const char *home = getenv("USERPROFILE");
  const char *appdata = getenv("APPDATA");
  if (!home || home[0] == '\0') return false;
  if (strcmp(agent, "vscode") == 0) {
    if (appdata && appdata[0] != '\0') {
      snprintf(out, out_cap, "%s\\Code\\User\\mcp.json", appdata);
    } else {
      snprintf(out, out_cap, "%s\\AppData\\Roaming\\Code\\User\\mcp.json", home);
    }
    return true;
  }
  if (strcmp(agent, "antigravity") == 0) {
    snprintf(out, out_cap, "%s\\.gemini\\antigravity\\mcp_config.json", home);
    return true;
  }
  if (strcmp(agent, "claude") == 0) {
    snprintf(out, out_cap, "%s\\.claude.json", home);
    return true;
  }
  if (strcmp(agent, "cursor") == 0) {
    snprintf(out, out_cap, "%s\\.cursor\\mcp.json", home);
    return true;
  }
  if (strcmp(agent, "codex") == 0) {
    snprintf(out, out_cap, "%s\\.codex\\config.toml", home);
    return true;
  }
  if (strcmp(agent, "opencode") == 0) {
    snprintf(out, out_cap, "%s\\.config\\opencode\\opencode.jsonc", home);
    return true;
  }
#else
  const char *home = getenv("HOME");
  if (!home || home[0] == '\0') return false;
  if (strcmp(agent, "vscode") == 0) {
    snprintf(out, out_cap, "%s/.config/Code/User/mcp.json", home);
    return true;
  }
  if (strcmp(agent, "antigravity") == 0) {
    snprintf(out, out_cap, "%s/.gemini/antigravity/mcp_config.json", home);
    return true;
  }
  if (strcmp(agent, "claude") == 0) {
    snprintf(out, out_cap, "%s/.claude.json", home);
    return true;
  }
  if (strcmp(agent, "cursor") == 0) {
    snprintf(out, out_cap, "%s/.cursor/mcp.json", home);
    return true;
  }
  if (strcmp(agent, "codex") == 0) {
    snprintf(out, out_cap, "%s/.codex/config.toml", home);
    return true;
  }
  if (strcmp(agent, "opencode") == 0) {
    snprintf(out, out_cap, "%s/.config/opencode/opencode.jsonc", home);
    return true;
  }
#endif
  return false;
}

static inline char *nflow_mcpi_read_file(const char *path, size_t *out_len) {
  if (out_len) *out_len = 0U;
  FILE *fp = fopen(path, "rb");
  if (!fp) return NULL;
  if (fseek(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    return NULL;
  }
  long sz = ftell(fp);
  if (sz < 0 || sz > 4 * 1024 * 1024 || fseek(fp, 0, SEEK_SET) != 0) {
    fclose(fp);
    return NULL;
  }
  char *buf = (char *)malloc((size_t)sz + 1U);
  if (!buf) {
    fclose(fp);
    return NULL;
  }
  size_t nr = (sz > 0) ? fread(buf, 1U, (size_t)sz, fp) : 0U;
  fclose(fp);
  buf[nr] = '\0';
  if (out_len) *out_len = nr;
  return buf;
}

static inline bool nflow_mcpi_write_file(const char *path, const char *data, size_t len) {
  if (!nflow_mcpi_ensure_parent_dir(path)) return false;
  FILE *fp = fopen(path, "wb");
  if (!fp) return false;
  bool ok = (len == 0U) || (fwrite(data, 1U, len, fp) == len);
  if (fclose(fp) != 0) ok = false;
  return ok;
}

static inline void nflow_mcpi_backup_file(const char *path, const char *old_data, size_t old_len) {
  if (!old_data || old_len == 0U) return;
  char bak[1040];
  snprintf(bak, sizeof(bak), "%s.bak", path);
  (void)nflow_mcpi_write_file(bak, old_data, old_len);
}

static inline size_t nflow_mcpi_skip_ws(const char *s, size_t len, size_t pos) {
  while (pos < len && isspace((unsigned char)s[pos])) pos++;
  return pos;
}

static inline size_t nflow_mcpi_skip_string(const char *s, size_t len, size_t pos) {
  if (pos >= len || s[pos] != '"') return pos;
  pos++;
  while (pos < len) {
    if (s[pos] == '\\') {
      pos += 2U;
      continue;
    }
    if (s[pos] == '"') return pos + 1U;
    pos++;
  }
  return len;
}

static inline bool nflow_mcpi_find_matching_brace(const char *s, size_t len, size_t open_pos, size_t *out_close) {
  if (open_pos >= len || s[open_pos] != '{') return false;
  int depth = 0;
  for (size_t i = open_pos; i < len; i++) {
    if (s[i] == '"') {
      i = nflow_mcpi_skip_string(s, len, i);
      if (i > 0U) i--;
      continue;
    }
    if (s[i] == '{') {
      depth++;
    } else if (s[i] == '}') {
      depth--;
      if (depth == 0) {
        if (out_close) *out_close = i;
        return true;
      }
    }
  }
  return false;
}

static inline bool nflow_mcpi_find_obj_key(const char *s, size_t len,
                                           size_t obj_open, size_t obj_close,
                                           const char *key,
                                           size_t *out_val_open, size_t *out_val_close) {
  size_t klen = strlen(key);
  int depth = 0;
  for (size_t i = obj_open; i <= obj_close && i < len; i++) {
    if (s[i] == '{') {
      depth++;
      continue;
    }
    if (s[i] == '}') {
      depth--;
      continue;
    }
    if (s[i] == '"') {
      size_t str_start = i;
      size_t str_end = nflow_mcpi_skip_string(s, len, i);
      if (depth == 1 && str_end > str_start + 2U && (str_end - str_start - 2U) == klen &&
          memcmp(s + str_start + 1U, key, klen) == 0) {
        size_t p = nflow_mcpi_skip_ws(s, len, str_end);
        if (p < obj_close && s[p] == ':') {
          p = nflow_mcpi_skip_ws(s, len, p + 1U);
          if (p < obj_close && s[p] == '{') {
            size_t vclose = 0U;
            if (nflow_mcpi_find_matching_brace(s, len, p, &vclose) && vclose <= obj_close) {
              if (out_val_open) *out_val_open = p;
              if (out_val_close) *out_val_close = vclose;
              return true;
            }
          }
        }
      }
      i = (str_end > 0U) ? (str_end - 1U) : str_end;
    }
  }
  return false;
}

static inline char *nflow_mcpi_replace_slice(const char *src, size_t src_len,
                                             size_t start, size_t end,
                                             const char *repl, size_t *out_len) {
  size_t rlen = strlen(repl);
  size_t total = start + rlen + (src_len - end);
  char *out = (char *)malloc(total + 1U);
  if (!out) return NULL;
  memcpy(out, src, start);
  memcpy(out + start, repl, rlen);
  memcpy(out + start + rlen, src + end, src_len - end);
  out[total] = '\0';
  if (out_len) *out_len = total;
  return out;
}

static inline bool nflow_mcpi_merge_json(const char *agent, const char *path,
                                         const char *esc_cmd, const char *esc_url,
                                         char *err, size_t err_cap) {
  const char *container = "mcpServers";
  char entry_obj[2048];
  if (strcmp(agent, "vscode") == 0) {
    container = "servers";
    snprintf(entry_obj, sizeof(entry_obj),
             "{\n      \"type\": \"stdio\",\n      \"command\": \"%s\",\n      \"args\": [\"--url\", \"%s\"],\n      \"env\": {}\n    }",
             esc_cmd, esc_url);
  } else if (strcmp(agent, "opencode") == 0) {
    container = "mcp";
    snprintf(entry_obj, sizeof(entry_obj),
             "{\n      \"type\": \"local\",\n      \"command\": [\"%s\", \"--url\", \"%s\"]\n    }",
             esc_cmd, esc_url);
  } else {
    snprintf(entry_obj, sizeof(entry_obj),
             "{\n      \"command\": \"%s\",\n      \"args\": [\"--url\", \"%s\"]\n    }",
             esc_cmd, esc_url);
  }

  size_t old_len = 0U;
  char *old_data = nflow_mcpi_read_file(path, &old_len);
  if (old_data) {
    size_t first = nflow_mcpi_skip_ws(old_data, old_len, 0U);
    if (first >= old_len) {
      free(old_data);
      old_data = NULL;
      old_len = 0U;
    }
  }

  char *new_data = NULL;
  size_t new_len = 0U;

  if (!old_data) {
    char fresh[2304];
    int n = snprintf(fresh, sizeof(fresh),
                     "{\n  \"%s\": {\n    \"nflow\": %s\n  }\n}\n",
                     container, entry_obj);
    new_data = (char *)malloc((size_t)n + 1U);
    if (!new_data) {
      if (err) snprintf(err, err_cap, "out of memory");
      return false;
    }
    memcpy(new_data, fresh, (size_t)n + 1U);
    new_len = (size_t)n;
  } else {
    size_t root_open = nflow_mcpi_skip_ws(old_data, old_len, 0U);
    size_t root_close = 0U;
    if (root_open >= old_len || old_data[root_open] != '{' ||
        !nflow_mcpi_find_matching_brace(old_data, old_len, root_open, &root_close)) {
      free(old_data);
      if (err) snprintf(err, err_cap, "existing config file is not a valid JSON object");
      return false;
    }

    size_t cont_open = 0U, cont_close = 0U;
    if (nflow_mcpi_find_obj_key(old_data, old_len, root_open, root_close, container, &cont_open, &cont_close)) {
      size_t nf_open = 0U, nf_close = 0U;
      if (nflow_mcpi_find_obj_key(old_data, old_len, cont_open, cont_close, "nflow", &nf_open, &nf_close)) {
        new_data = nflow_mcpi_replace_slice(old_data, old_len, nf_open, nf_close + 1U, entry_obj, &new_len);
      } else {
        size_t after = nflow_mcpi_skip_ws(old_data, old_len, cont_open + 1U);
        bool has_items = (after < cont_close);
        char ins[2304];
        snprintf(ins, sizeof(ins), "\n    \"nflow\": %s%s", entry_obj, has_items ? "," : "\n  ");
        new_data = nflow_mcpi_replace_slice(old_data, old_len, cont_open + 1U, cont_open + 1U, ins, &new_len);
      }
    } else {
      size_t after = nflow_mcpi_skip_ws(old_data, old_len, root_open + 1U);
      bool has_items = (after < root_close);
      char ins[2304];
      snprintf(ins, sizeof(ins), "\n  \"%s\": {\n    \"nflow\": %s\n  }%s",
               container, entry_obj, has_items ? "," : "\n");
      new_data = nflow_mcpi_replace_slice(old_data, old_len, root_open + 1U, root_open + 1U, ins, &new_len);
    }

    nflow_mcpi_backup_file(path, old_data, old_len);
    free(old_data);
  }

  if (!new_data) {
    if (err) snprintf(err, err_cap, "failed to build updated JSON");
    return false;
  }
  bool ok = nflow_mcpi_write_file(path, new_data, new_len);
  free(new_data);
  if (!ok && err) snprintf(err, err_cap, "failed to write %.220s", path);
  return ok;
}

static inline bool nflow_mcpi_merge_codex_toml(const char *path,
                                               const char *esc_cmd, const char *esc_url,
                                               char *err, size_t err_cap) {
  size_t old_len = 0U;
  char *old_data = nflow_mcpi_read_file(path, &old_len);

  char block[1792];
  int blen = snprintf(block, sizeof(block),
                      "[mcp_servers.nflow]\ncommand = \"%s\"\nargs = [\"--url\", \"%s\"]\n",
                      esc_cmd, esc_url);

  if (!old_data) {
    bool ok = nflow_mcpi_write_file(path, block, (size_t)blen);
    if (!ok && err) snprintf(err, err_cap, "failed to write %.220s", path);
    return ok;
  }

  nflow_mcpi_backup_file(path, old_data, old_len);

  char *filtered = (char *)malloc(old_len + (size_t)blen + 16U);
  if (!filtered) {
    free(old_data);
    if (err) snprintf(err, err_cap, "out of memory");
    return false;
  }

  size_t out_pos = 0U;
  bool skipping = false;
  size_t i = 0U;
  while (i < old_len) {
    size_t line_start = i;
    while (i < old_len && old_data[i] != '\n') i++;
    size_t line_end = (i < old_len) ? (i + 1U) : i;
    size_t llen = line_end - line_start;

    size_t t = nflow_mcpi_skip_ws(old_data, line_end, line_start);
    if (t < line_end && old_data[t] == '[') {
      if (line_end - t >= 19U && strncmp(old_data + t, "[mcp_servers.nflow]", 19U) == 0) {
        skipping = true;
      } else {
        skipping = false;
      }
    }
    if (!skipping) {
      memcpy(filtered + out_pos, old_data + line_start, llen);
      out_pos += llen;
    }
    i = line_end;
  }
  free(old_data);

  while (out_pos > 0U && (filtered[out_pos - 1U] == '\n' || filtered[out_pos - 1U] == '\r' ||
                          filtered[out_pos - 1U] == ' ' || filtered[out_pos - 1U] == '\t')) {
    out_pos--;
  }
  if (out_pos > 0U) {
    filtered[out_pos++] = '\n';
    filtered[out_pos++] = '\n';
  }
  memcpy(filtered + out_pos, block, (size_t)blen);
  out_pos += (size_t)blen;

  bool ok = nflow_mcpi_write_file(path, filtered, out_pos);
  free(filtered);
  if (!ok && err) snprintf(err, err_cap, "failed to write %.220s", path);
  return ok;
}

static inline bool nflow_mcp_install_for_agent(const char *agent,
                                               const char *server_url,
                                               const char *path_override,
                                               nflow_mcp_install_result_t *res) {
  if (!res) return false;
  memset(res, 0, sizeof(*res));
  if (!agent || agent[0] == '\0') {
    snprintf(res->message, sizeof(res->message), "missing agent name");
    return false;
  }
  snprintf(res->agent, sizeof(res->agent), "%s", agent);

  char url_clean[512];
  snprintf(url_clean, sizeof(url_clean), "%s",
           (server_url && server_url[0] != '\0') ? server_url : "http://127.0.0.1:8787");
  size_t ulen = strlen(url_clean);
  while (ulen > 0U && url_clean[ulen - 1U] == '/') url_clean[--ulen] = '\0';

  if (path_override && path_override[0] != '\0') {
    snprintf(res->path, sizeof(res->path), "%s", path_override);
  } else if (!nflow_mcpi_resolve_path(agent, res->path, sizeof(res->path))) {
    snprintf(res->message, sizeof(res->message), "unsupported agent or missing HOME/USERPROFILE: %s", agent);
    return false;
  }

  nflow_mcpi_resolve_command(res->command, sizeof(res->command));
  char esc_cmd[768];
  char esc_url[768];
  nflow_mcpi_escape_str(res->command, esc_cmd, sizeof(esc_cmd));
  nflow_mcpi_escape_str(url_clean, esc_url, sizeof(esc_url));

  char err[256];
  err[0] = '\0';
  bool ok = false;
  if (strcmp(agent, "codex") == 0) {
    ok = nflow_mcpi_merge_codex_toml(res->path, esc_cmd, esc_url, err, sizeof(err));
  } else if (strcmp(agent, "vscode") == 0 || strcmp(agent, "antigravity") == 0 ||
             strcmp(agent, "claude") == 0 || strcmp(agent, "cursor") == 0 ||
             strcmp(agent, "opencode") == 0) {
    ok = nflow_mcpi_merge_json(agent, res->path, esc_cmd, esc_url, err, sizeof(err));
  } else {
    snprintf(err, sizeof(err), "unsupported agent: %s", agent);
  }

  res->ok = ok;
  if (ok) {
    snprintf(res->message, sizeof(res->message), "Installed nflow MCP for %s at %s", agent, res->path);
  } else {
    snprintf(res->message, sizeof(res->message), "%s", err[0] ? err : "install failed");
  }
  return ok;
}

#ifdef __cplusplus
}
#endif

#endif /* NFLOW_AGENT_MCP_INSTALLER_H */
