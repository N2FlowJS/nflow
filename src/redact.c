#include "redact.h"

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

static bool is_key_char(unsigned char c) {
  return isalnum(c) || c == '_' || c == '-';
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
  while (src[i] != '\0' && j + 16 < dst_cap) {
    /* Bearer token */
    if (strncmp(src + i, "Bearer ", 7) == 0 && is_key_char((unsigned char)src[i + 7])) {
      memcpy(dst + j, "Bearer [REDACTED]", 17);
      j += 17;
      i += 7;
      while (src[i] != '\0' && is_key_char((unsigned char)src[i])) i++;
      continue;
    }
    /* API key prefixes: sk-, AIza, ghp_ */
    if ((strncmp(src + i, "sk-", 3) == 0 || strncmp(src + i, "AIza", 4) == 0 || strncmp(src + i, "ghp_", 4) == 0) &&
        is_key_char((unsigned char)src[i + 4])) {
      memcpy(dst + j, "[REDACTED_KEY]", 14);
      j += 14;
      while (src[i] != '\0' && is_key_char((unsigned char)src[i])) i++;
      continue;
    }
    /* Email address */
    size_t elen = match_email(src + i);
    if (elen > 0) {
      memcpy(dst + j, "[REDACTED_EMAIL]", 16);
      j += 16;
      i += elen;
      continue;
    }
    /* Long digit run (phone / card number) */
    if (isdigit((unsigned char)src[i]) && (i == 0 || !isalnum((unsigned char)src[i - 1]))) {
      size_t dlen = match_digit_run(src + i);
      if (dlen > 0) {
        memcpy(dst + j, "[REDACTED_NUM]", 14);
        j += 14;
        i += dlen;
        continue;
      }
    }
    dst[j++] = src[i++];
  }
  dst[j] = '\0';
}
