#ifndef NFLOW_JSON_H
#define NFLOW_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Escapes a UTF-8 string into a JSON string body (without surrounding quotes). */
size_t nflow_json_escape(const char *src, char *dst, size_t dst_cap);

/* Escapes src into dst returning false instead of silently truncating. */
bool nflow_json_escape_exact(const char *src, char *dst, size_t dst_cap);

/* Returns true if JSON object contains "key": ... */
bool nflow_json_has_key(const char *json, const char *key);

/* Finds a top-level or nested JSON string value for "key" and writes unescaped UTF-8 to out. */
bool nflow_json_get_string(const char *json, const char *key, char *out, size_t out_cap);

/* Finds a JSON integer value for "key". */
bool nflow_json_get_i64(const char *json, const char *key, int64_t *out);

/* Finds a JSON double value for "key". */
bool nflow_json_get_double(const char *json, const char *key, double *out);

/* Finds a JSON boolean value for "key". */
bool nflow_json_get_bool(const char *json, const char *key, bool *out);

/* Extracts the last "content" string from an OpenAI messages/choices payload. */
bool nflow_json_extract_last_content(const char *json, char *out, size_t out_cap);

/* Extracts the first JSON float array following "key" (e.g. "embedding":[...]). Returns count. */
size_t nflow_json_get_float_array(const char *json, const char *key, float *out, size_t max_elems);

/* Appends formatted text safely to a dynamic or fixed buffer cursor. */
bool nflow_buf_append(char *buf, size_t cap, size_t *len, const char *fmt, ...);

#endif /* NFLOW_JSON_H */
