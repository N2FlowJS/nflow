#include "redact.h"

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

static bool is_key_char(unsigned char c) {
  return isalnum(c) || c == '_' || c == '-';
}

static bool is_token_char(const char *s, size_t idx) {
  unsigned char c = (unsigned char)s[idx];
  if (is_key_char(c)) return true;
  if (c == '.' && is_key_char((unsigned char)s[idx + 1])) return true;
  return false;
}

static bool has_word_boundary_before(const char *src, size_t i) {
  return i == 0 || !is_key_char((unsigned char)src[i - 1]);
}

static size_t match_api_key_prefix(const char *src, size_t i) {
  static const char *const PREFIXES[] = {"sk-", "AIza", "ghp_", "github_pat_"};
  if (!has_word_boundary_before(src, i)) return 0;
  for (size_t k = 0; k < sizeof(PREFIXES) / sizeof(PREFIXES[0]); k++) {
    size_t plen = strlen(PREFIXES[k]);
    if (strncmp(src + i, PREFIXES[k], plen) == 0 &&
        is_key_char((unsigned char)src[i + plen])) {
      size_t end = i + plen;
      while (src[end] != '\0' && is_key_char((unsigned char)src[end])) end++;
      return end - i;
    }
  }
  return 0;
}

static bool append_literal(char *dst, size_t dst_cap, size_t *j, const char *lit, size_t len) {
  if (*j + len >= dst_cap) return false;
  memcpy(dst + *j, lit, len);
  *j += len;
  return true;
}

static size_t match_email(const char *s) {
  size_t i = 0;
  while (s[i] != '\0' && (isalnum((unsigned char)s[i]) || s[i] == '.' || s[i] == '_' || s[i] == '+' || s[i] == '-')) {
    i++;
  }
  if (i == 0 || s[i] != '@') return 0;
  size_t at = i++;
  size_t dstart = i;
  bool dot = false;
  while (s[i] != '\0' && (isalnum((unsigned char)s[i]) || s[i] == '.' || s[i] == '-')) {
    if (s[i] == '.') dot = true;
    i++;
  }
  if (!dot || i <= dstart + 2 || at == 0) return 0;
  return i;
}

static size_t match_digit_run(const char *s) {
  size_t i = 0;
  size_t digits = 0;
  while (s[i] != '\0') {
    if (isdigit((unsigned char)s[i])) {
      digits++;
      i++;
    } else if ((s[i] == '-' || s[i] == ' ') && digits > 0 && isdigit((unsigned char)s[i + 1])) {
      i++;
    } else {
      break;
    }
  }
  if (digits >= 10 && digits <= 19) {
    return i;
  }
  return 0;
}

void nflow_redact_pii(const char *src, char *dst, size_t dst_cap) {
  if (!dst || dst_cap == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  size_t i = 0;
  size_t j = 0;
  while (src[i] != '\0' && j + 1 < dst_cap) {
    /* Bearer token */
    if (has_word_boundary_before(src, i) &&
        strncmp(src + i, "Bearer ", 7) == 0 &&
        is_key_char((unsigned char)src[i + 7])) {
      if (!append_literal(dst, dst_cap, &j, "Bearer [REDACTED]", 17)) break;
      i += 7;
      while (src[i] != '\0' && is_token_char(src, i)) i++;
      continue;
    }
    /* API key prefixes: sk-, AIza, ghp_, github_pat_ */
    size_t klen = match_api_key_prefix(src, i);
    if (klen > 0) {
      if (!append_literal(dst, dst_cap, &j, "[REDACTED_KEY]", 14)) break;
      i += klen;
      continue;
    }
    /* Email address */
    size_t elen = match_email(src + i);
    if (elen > 0) {
      if (!append_literal(dst, dst_cap, &j, "[REDACTED_EMAIL]", 16)) break;
      i += elen;
      continue;
    }
    /* Long digit run (phone / card number) */
    if (isdigit((unsigned char)src[i]) && (i == 0 || !isalnum((unsigned char)src[i - 1]))) {
      size_t dlen = match_digit_run(src + i);
      if (dlen > 0) {
        if (!append_literal(dst, dst_cap, &j, "[REDACTED_NUM]", 14)) break;
        i += dlen;
        continue;
      }
    }
    dst[j++] = src[i++];
  }
  dst[j] = '\0';
}
