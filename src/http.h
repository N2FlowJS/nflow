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

/* Performs a synchronous HTTP/1.1 request using plain POSIX/Winsock sockets. */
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

#endif /* NFLOW_HTTP_H */
