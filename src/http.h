#ifndef NFLOW_HTTP_H
#define NFLOW_HTTP_H

#include "nflow.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
  int status_code;
  char *body;
  size_t body_len;
} nflow_http_response_t;

void nflow_http_response_free(nflow_http_response_t *res);

/* Decodes an HTTP/1.1 Transfer-Encoding: chunked body safely. Caller frees return buffer. */
char *nflow_http_decode_chunked(const char *src, size_t src_len, size_t *out_len);

/* Performs a synchronous HTTP/1.1 request using plain POSIX/Winsock sockets (or OpenSSL when NFLOW_USE_TLS=1). */
nflow_status_t nflow_http_request_ex(
    const char *host,
    uint16_t port,
    bool use_tls,
    const char *method,
    const char *path,
    const char *bearer_token,
    const char *api_key_header,
    const char *content_type,
    const char *body,
    size_t body_len,
    int timeout_ms,
    nflow_http_response_t *out_res);

nflow_status_t nflow_http_request(
    const char *host,
    uint16_t port,
    const char *method,
    const char *path,
    const char *bearer_token,
    const char *api_key_header,
    const char *content_type,
    const char *body,
    size_t body_len,
    int timeout_ms,
    nflow_http_response_t *out_res);

/* Streams an upstream HTTP/1.1 (or TLS) SSE response directly to client_fd without buffering. */
nflow_status_t nflow_http_stream_proxy(
    int client_fd,
    const char *host,
    uint16_t port,
    bool use_tls,
    const char *method,
    const char *path,
    const char *bearer_token,
    const char *body,
    size_t body_len,
    int timeout_ms,
    const char *extra_headers,
    int *out_status_code);

/* Reads a single HTTP/1.1 request from a connected socket. Caller frees *out_body. */
bool nflow_http_read_request_ex(
    int fd,
    char *method,
    size_t method_cap,
    char *path,
    size_t path_cap,
    char *auth_header,
    size_t auth_cap,
    char **out_body,
    size_t *out_body_len);

bool nflow_http_read_request(
    int fd,
    char *method,
    size_t method_cap,
    char *path,
    size_t path_cap,
    char **out_body,
    size_t *out_body_len);

/* Writes an HTTP/1.1 response with optional extra headers. */
void nflow_http_send_response(
    int fd,
    int status_code,
    const char *status_text,
    const char *content_type,
    const char *extra_headers,
    const char *body,
    size_t body_len);

/* Parses "http://host:port/base" into components. */
bool nflow_parse_http_url(
    const char *url,
    char *host,
    size_t host_cap,
    uint16_t *port,
    char *path,
    size_t path_cap);

/* RFC 3986 percent-encoding for URL path/query components. */
bool nflow_url_encode_component(const char *src, char *dst, size_t dst_cap);

/* Decodes %XX percent-encoded URL components (rejecting embedded NUL / invalid escapes). */
bool nflow_url_decode_component(const char *src, size_t src_len, char *dst, size_t dst_cap, bool plus_as_space);

#endif /* NFLOW_HTTP_H */
