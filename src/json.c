#include "json.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

size_t nflow_json_escape(const char *src, char *dst, size_t dst_cap) {
  if (!dst || dst_cap == 0) {
    return 0;
  }
  size_t j = 0;
  if (!src) {
    dst[0] = '\0';
    return 0;
  }
  for (size_t i = 0; src[i] != '\0' && j + 6 < dst_cap; i++) {
    unsigned char c = (unsigned char)src[i];
    switch (c) {
      case '"':
        dst[j++] = '\\';
        dst[j++] = '"';
        break;
      case '\\':
        dst[j++] = '\\';
        dst[j++] = '\\';
        break;
      case '\b':
        dst[j++] = '\\';
        dst[j++] = 'b';
        break;
      case '\f':
        dst[j++] = '\\';
        dst[j++] = 'f';
        break;
      case '\n':
        dst[j++] = '\\';
        dst[j++] = 'n';
        break;
      case '\r':
        dst[j++] = '\\';
        dst[j++] = 'r';
        break;
      case '\t':
        dst[j++] = '\\';
        dst[j++] = 't';
        break;
      default:
        if (c < 0x20U) {
          j += (size_t)snprintf(dst + j, dst_cap - j, "\\u%04x", (unsigned int)c);
        } else {
          dst[j++] = (char)c;
        }
        break;
    }
  }
  dst[j] = '\0';
  return j;
}

bool nflow_json_escape_exact(const char *src, char *dst, size_t dst_cap) {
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

static const char *find_json_key(const char *json, const char *key, const char **start_from) {
  if (!json || !key) {
    return NULL;
  }
  size_t klen = strlen(key);
  const char *p = start_from && *start_from ? *start_from : json;
  while (*p != '\0') {
    if (*p == '"') {
      const char *ks = p + 1;
      if (strncmp(ks, key, klen) == 0 && ks[klen] == '"') {
        const char *q = ks + klen + 1;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') {
          q++;
        }
        if (*q == ':') {
          q++;
          while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') {
            q++;
          }
          if (start_from) {
            *start_from = q;
          }
          return q;
        }
      }
      /* Skip string literal to avoid matching escaped quotes. */
      p++;
      while (*p != '\0') {
        if (*p == '\\' && p[1] != '\0') {
          p += 2;
        } else if (*p == '"') {
          break;
        } else {
          p++;
        }
      }
    }
    if (*p != '\0') {
      p++;
    }
  }
  return NULL;
}

static bool parse_json_string_at(const char *p, char *out, size_t out_cap) {
  if (!p || *p != '"' || !out || out_cap == 0) {
    return false;
  }
  p++;
  size_t j = 0;
  while (*p != '\0' && *p != '"') {
    if (*p == '\\' && p[1] != '\0') {
      p++;
      char ch = *p;
      switch (ch) {
        case '"':
          ch = '"';
          break;
        case '\\':
          ch = '\\';
          break;
        case '/':
          ch = '/';
          break;
        case 'b':
          ch = '\b';
          break;
        case 'f':
          ch = '\f';
          break;
        case 'n':
          ch = '\n';
          break;
        case 'r':
          ch = '\r';
          break;
        case 't':
          ch = '\t';
          break;
        default:
          break;
      }
      if (j + 1 < out_cap) {
        out[j++] = ch;
      }
      p++;
    } else {
      if (j + 1 < out_cap) {
        out[j++] = *p;
      }
      p++;
    }
  }
  out[j] = '\0';
  return *p == '"';
}

bool nflow_json_has_key(const char *json, const char *key) {
  return find_json_key(json, key, NULL) != NULL;
}

bool nflow_json_get_string(const char *json, const char *key, char *out, size_t out_cap) {
  const char *val = find_json_key(json, key, NULL);
  if (!val || *val != '"') {
    return false;
  }
  return parse_json_string_at(val, out, out_cap);
}

static bool is_json_value_end(char c) {
  return c == '\0' || c == ',' || c == '}' || c == ']' ||
         c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool nflow_json_get_i64(const char *json, const char *key, int64_t *out) {
  const char *val = find_json_key(json, key, NULL);
  if (!val || !out) {
    return false;
  }
  if (!(*val == '-' || isdigit((unsigned char)*val))) {
    return false;
  }
  errno = 0;
  char *end = NULL;
  long long v = strtoll(val, &end, 10);
  if (end == val || errno == ERANGE || v < INT64_MIN || v > INT64_MAX || !is_json_value_end(*end)) {
    return false;
  }
  *out = (int64_t)v;
  return true;
}

bool nflow_json_get_double(const char *json, const char *key, double *out) {
  const char *val = find_json_key(json, key, NULL);
  if (!val || !out) {
    return false;
  }
  if (!(*val == '-' || isdigit((unsigned char)*val))) {
    return false;
  }
  if ((val[0] == '0' && (val[1] == 'x' || val[1] == 'X')) ||
      (val[0] == '-' && val[1] == '0' && (val[2] == 'x' || val[2] == 'X'))) {
    return false;
  }
  errno = 0;
  char *end = NULL;
  double v = strtod(val, &end);
  if (end == val || !isfinite(v) || !is_json_value_end(*end)) {
    return false;
  }
  *out = v;
  return true;
}

bool nflow_json_get_bool(const char *json, const char *key, bool *out) {
  const char *val = find_json_key(json, key, NULL);
  if (!val || !out) {
    return false;
  }
  if (strncmp(val, "true", 4) == 0 && is_json_value_end(val[4])) {
    *out = true;
    return true;
  }
  if (strncmp(val, "false", 5) == 0 && is_json_value_end(val[5])) {
    *out = false;
    return true;
  }
  return false;
}

bool nflow_json_extract_last_content(const char *json, char *out, size_t out_cap) {
  if (!json || !out || out_cap == 0) {
    return false;
  }
  const char *cursor = json;
  bool found = false;
  char tmp[2048];
  while (1) {
    const char *val = find_json_key(json, "content", &cursor);
    if (!val) {
      break;
    }
    if (*val == '"' && parse_json_string_at(val, tmp, sizeof(tmp))) {
      strncpy(out, tmp, out_cap - 1);
      out[out_cap - 1] = '\0';
      found = true;
    }
  }
  return found;
}

size_t nflow_json_get_float_array(const char *json, const char *key, float *out, size_t max_elems) {
  if (!json || !key || !out || max_elems == 0) {
    return 0;
  }
  const char *val = find_json_key(json, key, NULL);
  if (!val || *val != '[') {
    return 0;
  }
  val++;
  size_t count = 0;
  while (*val != '\0' && *val != ']' && count < max_elems) {
    while (*val == ' ' || *val == '\t' || *val == '\r' || *val == '\n' || *val == ',') {
      val++;
    }
    if (*val == ']' || *val == '\0') {
      break;
    }
    if (!(*val == '-' || isdigit((unsigned char)*val))) {
      break;
    }
    if ((val[0] == '0' && (val[1] == 'x' || val[1] == 'X')) ||
        (val[0] == '-' && val[1] == '0' && (val[2] == 'x' || val[2] == 'X'))) {
      break;
    }
    char *end = NULL;
    float f = strtof(val, &end);
    if (end == val || !isfinite(f) || !is_json_value_end(*end)) {
      break;
    }
    out[count++] = f;
    val = end;
  }
  return count;
}

bool nflow_buf_append(char *buf, size_t cap, size_t *len, const char *fmt, ...) {
  if (!buf || !len || *len >= cap) {
    return false;
  }
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf + *len, cap - *len, fmt, ap);
  va_end(ap);
  if (n < 0) {
    return false;
  }
  if ((size_t)n >= cap - *len) {
    *len = cap - 1;
    buf[*len] = '\0';
    return false;
  }
  *len += (size_t)n;
  return true;
}
