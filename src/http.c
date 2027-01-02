#include "http.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#include <BaseTsd.h>
typedef SSIZE_T ssize_t;
#endif
#define close_sock(s) closesocket(s)
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define close_sock(s) close(s)
#endif
#ifdef NFLOW_USE_TLS
#include <openssl/err.h>
#include <openssl/ssl.h>
#endif

void nflow_http_response_free(nflow_http_response_t *res) {
  if (!res) {
    return;
  }
  free(res->body);
  res->body = NULL;
  res->body_len = 0;
  res->status_code = 0;
}

static bool send_all(int fd, const char *data, size_t len) {
  size_t sent = 0;
  while (sent < len) {
    ssize_t n = send(fd, data + sent, len - sent, 0);
    if (n <= 0) {
      return false;
    }
    sent += (size_t)n;
  }
  return true;
}

static int connect_tcp(const char *host, uint16_t port, int timeout_ms) {
  char port_str[16];
  snprintf(port_str, sizeof(port_str), "%u", (unsigned int)port);

  struct addrinfo hints;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;

  struct addrinfo *res = NULL;
  if (getaddrinfo(host, port_str, &hints, &res) != 0) {
    return -1;
  }

  int fd = -1;
  for (struct addrinfo *it = res; it != NULL; it = it->ai_next) {
    fd = (int)socket(it->ai_family, it->ai_socktype, it->ai_protocol);
    if (fd < 0) {
      continue;
    }
#ifndef _WIN32
    if (timeout_ms > 0) {
      struct timeval tv;
      tv.tv_sec = timeout_ms / 1000;
      tv.tv_usec = (timeout_ms % 1000) * 1000;
      setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
      setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }
#else
    (void)timeout_ms;
#endif
    if (connect(fd, it->ai_addr, it->ai_addrlen) == 0) {
      break;
    }
    close_sock(fd);
    fd = -1;
  }

  freeaddrinfo(res);
  return fd;
}

static int parse_status_code(const char *header) {
  const char *sp = strchr(header, ' ');
  if (!sp) {
    return 0;
  }
  return atoi(sp + 1);
}

static bool header_contains_ci(const char *hdr, const char *needle) {
  size_t nlen = strlen(needle);
  for (const char *p = hdr; *p != '\0'; p++) {
    size_t i = 0;
    while (i < nlen && p[i] != '\0' &&
           tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
      i++;
    }
    if (i == nlen) {
      return true;
    }
  }
  return false;
}

static bool starts_with_ci(const char *s, const char *prefix) {
  size_t n = strlen(prefix);
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '\0' ||
        tolower((unsigned char)s[i]) != tolower((unsigned char)prefix[i])) {
      return false;
    }
  }
  return true;
}

static bool parse_content_length_strict(const char *hdr, size_t *out_len) {
  const size_t max_body = 4U * 1024U * 1024U;
  bool found = false;
  size_t parsed = 0U;
  const char *p = hdr;
  while (*p != '\0') {
    if ((p == hdr || p[-1] == '\n') && starts_with_ci(p, "content-length:")) {
      const char *v = p + 15;
      while (*v == ' ' || *v == '\t') {
        v++;
      }
      if (*v < '0' || *v > '9') {
        return false;
      }
      size_t cur = 0U;
      while (*v >= '0' && *v <= '9') {
        size_t d = (size_t)(*v - '0');
        if (cur > (max_body - d) / 10U) {
          return false;
        }
        cur = cur * 10U + d;
        v++;
      }
      while (*v == ' ' || *v == '\t') {
        v++;
      }
      if (*v != '\r' && *v != '\n' && *v != '\0') {
        return false;
      }
      if (found && cur != parsed) {
        return false;
      }
      found = true;
      parsed = cur;
    }
    const char *nl = strchr(p, '\n');
    if (!nl) {
      break;
    }
    p = nl + 1;
  }
  *out_len = found ? parsed : 0U;
  return true;
}

char *nflow_http_decode_chunked(const char *src, size_t src_len, size_t *out_len) {
  if (out_len) {
    *out_len = 0U;
  }
  char *dst = (char *)malloc(src_len + 1U);
  if (!dst) {
    return NULL;
  }
  if (!src || src_len == 0U) {
    dst[0] = '\0';
    return dst;
  }
  size_t pos = 0U;
  size_t j = 0U;
  while (pos < src_len) {
    size_t line_end = pos;
    bool found_crlf = false;
    while (line_end + 1U < src_len) {
      if (src[line_end] == '\r' && src[line_end + 1U] == '\n') {
        found_crlf = true;
        break;
      }
      line_end++;
    }
    if (!found_crlf) {
      break;
    }
    size_t p = pos;
    while (p < line_end && (src[p] == ' ' || src[p] == '\t')) {
      p++;
    }
    uint64_t chunk = 0ULL;
    bool has_digit = false;
    bool overflow = false;
    bool bad_char = false;
    while (p < line_end) {
      unsigned char ch = (unsigned char)src[p];
      uint64_t d = 0ULL;
      if (ch >= '0' && ch <= '9') {
        d = (uint64_t)(ch - '0');
      } else if (ch >= 'a' && ch <= 'f') {
        d = (uint64_t)(ch - 'a' + 10);
      } else if (ch >= 'A' && ch <= 'F') {
        d = (uint64_t)(ch - 'A' + 10);
      } else if (ch == ';' || ch == ' ' || ch == '\t') {
        break;
      } else {
        bad_char = true;
        break;
      }
      has_digit = true;
      if (chunk > (UINT64_MAX - 15ULL) / 16ULL) {
        overflow = true;
      } else {
        chunk = chunk * 16ULL + d;
      }
      p++;
    }
    if (!has_digit || bad_char) {
      break;
    }
    pos = line_end + 2U;
    if (!overflow && chunk == 0ULL) {
      break;
    }
    if (pos >= src_len) {
      break;
    }
    size_t avail = src_len - pos;
    size_t take = (overflow || chunk > (uint64_t)avail) ? avail : (size_t)chunk;
    if (take > 0U) {
      memcpy(dst + j, src + pos, take);
      j += take;
      pos += take;
    }
    if (pos + 2U <= src_len && src[pos] == '\r' && src[pos + 1U] == '\n') {
      pos += 2U;
    }
  }
  dst[j] = '\0';
  if (out_len) {
    *out_len = j;
  }
  return dst;
}

static bool has_header_crlf(const char *s) {
  if (!s) {
    return false;
  }
  for (const char *p = s; *p != '\0'; p++) {
    if (*p == '\r' || *p == '\n') {
      return true;
    }
  }
  return false;
}

static bool build_upstream_request_hdr(
    char *hdr,
    size_t hdr_cap,
    size_t *out_len,
    const char *host,
    uint16_t port,
    const char *method,
    const char *path,
    const char *accept_hdr,
    const char *content_type,
    const char *bearer_token,
    const char *api_key_header,
    size_t content_len) {
  if (!hdr || hdr_cap == 0U || !out_len ||
      !host || host[0] == '\0' || !method || method[0] == '\0' || !path || path[0] == '\0' ||
      has_header_crlf(host) || has_header_crlf(method) || has_header_crlf(path) ||
      has_header_crlf(content_type) || has_header_crlf(bearer_token) || has_header_crlf(api_key_header)) {
    return false;
  }
  const char *ct = content_type ? content_type : "application/json";
  int hlen = snprintf(
      hdr,
      hdr_cap,
      "%s %s HTTP/1.1\r\n"
      "Host: %s:%u\r\n"
      "Connection: close\r\n"
      "%s"
      "Content-Type: %s\r\n"
      "Content-Length: %llu\r\n",
      method,
      path,
      host,
      (unsigned int)port,
      accept_hdr ? accept_hdr : "",
      ct,
      (unsigned long long)content_len);
  if (hlen < 0 || (size_t)hlen >= hdr_cap) {
    return false;
  }
  size_t off = (size_t)hlen;
  if (bearer_token && bearer_token[0] != '\0') {
    int n = snprintf(hdr + off, hdr_cap - off, "Authorization: Bearer %s\r\n", bearer_token);
    if (n < 0 || (size_t)n >= hdr_cap - off) {
      return false;
    }
    off += (size_t)n;
  }
  if (api_key_header && api_key_header[0] != '\0') {
    int n = snprintf(hdr + off, hdr_cap - off, "X-API-Key: %s\r\n", api_key_header);
    if (n < 0 || (size_t)n >= hdr_cap - off) {
      return false;
    }
    off += (size_t)n;
  }
  if (off + 2U >= hdr_cap) {
    return false;
  }
  hdr[off++] = '\r';
  hdr[off++] = '\n';
  *out_len = off;
  return true;
}

typedef struct {
  int fd;
#ifdef NFLOW_USE_TLS
  SSL_CTX *ctx;
  SSL *ssl;
#endif
  bool use_tls;
} nflow_conn_io_t;

static bool io_open_tls(nflow_conn_io_t *io, int fd, const char *host, bool use_tls) {
  memset(io, 0, sizeof(*io));
  io->fd = fd;
  io->use_tls = use_tls;
  if (!use_tls) {
    return true;
  }
#ifdef NFLOW_USE_TLS
  io->ctx = SSL_CTX_new(TLS_client_method());
  if (!io->ctx) {
    return false;
  }
  (void)SSL_CTX_set_default_verify_paths(io->ctx);
  SSL_CTX_set_verify(io->ctx, SSL_VERIFY_PEER, NULL);
  io->ssl = SSL_new(io->ctx);
  if (!io->ssl) {
    SSL_CTX_free(io->ctx);
    io->ctx = NULL;
    return false;
  }
  (void)SSL_set_tlsext_host_name(io->ssl, host);
  (void)SSL_set_fd(io->ssl, fd);
  if (SSL_connect(io->ssl) != 1) {
    SSL_free(io->ssl);
    SSL_CTX_free(io->ctx);
    io->ssl = NULL;
    io->ctx = NULL;
    return false;
  }
  return true;
#else
  (void)host;
  return false;
#endif
}

static bool io_send_all(nflow_conn_io_t *io, const char *data, size_t len) {
#ifdef NFLOW_USE_TLS
  if (io->use_tls && io->ssl) {
    size_t sent = 0;
    while (sent < len) {
      int n = SSL_write(io->ssl, data + sent, (int)(len - sent));
      if (n <= 0) {
        return false;
      }
      sent += (size_t)n;
    }
    return true;
  }
#endif
  return send_all(io->fd, data, len);
}

static ssize_t io_recv(nflow_conn_io_t *io, char *buf, size_t cap) {
#ifdef NFLOW_USE_TLS
  if (io->use_tls && io->ssl) {
    return (ssize_t)SSL_read(io->ssl, buf, (int)cap);
  }
#endif
  return recv(io->fd, buf, cap, 0);
}

static void io_close(nflow_conn_io_t *io) {
#ifdef NFLOW_USE_TLS
  if (io->ssl) {
    SSL_shutdown(io->ssl);
    SSL_free(io->ssl);
    io->ssl = NULL;
  }
  if (io->ctx) {
    SSL_CTX_free(io->ctx);
    io->ctx = NULL;
  }
#endif
  if (io->fd >= 0) {
    close_sock(io->fd);
    io->fd = -1;
  }
}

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
    nflow_http_response_t *out_res) {
  if (!out_res) {
    return NFLOW_ERR_INVALID;
  }
  memset(out_res, 0, sizeof(*out_res));
  char hdr[2048];
  size_t off = 0U;
  if (!build_upstream_request_hdr(
          hdr,
          sizeof(hdr),
          &off,
          host,
          port,
          method,
          path,
          "",
          content_type,
          bearer_token,
          api_key_header,
          body ? body_len : 0U)) {
    return NFLOW_ERR_INVALID;
  }

  int fd = connect_tcp(host, port, timeout_ms);
  if (fd < 0) {
    return NFLOW_ERR_UPSTREAM;
  }
  nflow_conn_io_t io;
  if (!io_open_tls(&io, fd, host, use_tls)) {
    close_sock(fd);
    return NFLOW_ERR_UPSTREAM;
  }

  if (!io_send_all(&io, hdr, off) || (body && body_len > 0 && !io_send_all(&io, body, body_len))) {
    io_close(&io);
    return NFLOW_ERR_IO;
  }

  size_t cap = 4096;
  size_t len = 0;
  char *raw = (char *)malloc(cap);
  if (!raw) {
    io_close(&io);
    return NFLOW_ERR_NOMEM;
  }
  while (1) {
    if (len + 2048 + 1 > cap) {
      size_t ncap = cap * 2;
      if (ncap > 8U * 1024U * 1024U) {
        break;
      }
      char *tmp = (char *)realloc(raw, ncap);
      if (!tmp) {
        free(raw);
        io_close(&io);
        return NFLOW_ERR_NOMEM;
      }
      raw = tmp;
      cap = ncap;
    }
    ssize_t n = io_recv(&io, raw + len, cap - len - 1);
    if (n <= 0) {
      break;
    }
    len += (size_t)n;
  }
  raw[len] = '\0';
  io_close(&io);

  char *sep = strstr(raw, "\r\n\r\n");
  if (!sep) {
    free(raw);
    return NFLOW_ERR_UPSTREAM;
  }
  *sep = '\0';
  const char *body_start = sep + 4;
  size_t raw_body_len = len - (size_t)(body_start - raw);

  out_res->status_code = parse_status_code(raw);
  if (header_contains_ci(raw, "transfer-encoding: chunked")) {
    out_res->body = nflow_http_decode_chunked(body_start, raw_body_len, &out_res->body_len);
  } else {
    out_res->body = (char *)malloc(raw_body_len + 1);
    if (out_res->body) {
      memcpy(out_res->body, body_start, raw_body_len);
      out_res->body[raw_body_len] = '\0';
      out_res->body_len = raw_body_len;
    }
  }
  free(raw);
  if (!out_res->body) {
    return NFLOW_ERR_NOMEM;
  }
  return NFLOW_OK;
}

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
    nflow_http_response_t *out_res) {
  return nflow_http_request_ex(
      host, port, false, method, path, bearer_token, api_key_header, content_type, body, body_len, timeout_ms, out_res);
}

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
    int *out_status_code) {
  if (!host || !method || !path || client_fd < 0) {
    return NFLOW_ERR_INVALID;
  }
  if (out_status_code) {
    *out_status_code = 0;
  }
  char req_hdr[2048];
  size_t off = 0U;
  if (!build_upstream_request_hdr(
          req_hdr,
          sizeof(req_hdr),
          &off,
          host,
          port,
          method,
          path,
          "Accept: text/event-stream\r\n",
          "application/json",
          bearer_token,
          NULL,
          body ? body_len : 0U)) {
    return NFLOW_ERR_INVALID;
  }
  int fd = connect_tcp(host, port, timeout_ms);
  if (fd < 0) {
    return NFLOW_ERR_UPSTREAM;
  }
  nflow_conn_io_t io;
  if (!io_open_tls(&io, fd, host, use_tls)) {
    close_sock(fd);
    return NFLOW_ERR_UPSTREAM;
  }
  if (!io_send_all(&io, req_hdr, off) || (body && body_len > 0 && !io_send_all(&io, body, body_len))) {
    io_close(&io);
    return NFLOW_ERR_IO;
  }

  /* Read upstream headers first, then forward chunks immediately with zero buffering. */
  char hbuf[4096];
  size_t hused = 0;
  char *sep = NULL;
  while (hused + 1 < sizeof(hbuf)) {
    ssize_t n = io_recv(&io, hbuf + hused, sizeof(hbuf) - hused - 1);
    if (n <= 0) {
      io_close(&io);
      return NFLOW_ERR_UPSTREAM;
    }
    hused += (size_t)n;
    hbuf[hused] = '\0';
    sep = strstr(hbuf, "\r\n\r\n");
    if (sep) {
      break;
    }
  }
  if (!sep) {
    io_close(&io);
    return NFLOW_ERR_UPSTREAM;
  }
  int status = parse_status_code(hbuf);
  if (out_status_code) {
    *out_status_code = status;
  }
  /* Reject invalid or 5xx responses before sending any headers to client_fd so gateway failover can retry. */
  if (status <= 0 || status >= 500) {
    io_close(&io);
    return NFLOW_ERR_UPSTREAM;
  }
  char out_hdr[1024];
  int ohlen = snprintf(
      out_hdr,
      sizeof(out_hdr),
      "HTTP/1.1 %d %s\r\n"
      "Content-Type: text/event-stream; charset=utf-8\r\n"
      "Cache-Control: no-cache\r\n"
      "Access-Control-Allow-Origin: *\r\n"
      "Access-Control-Expose-Headers: X-NFlow-Cache, X-NFlow-Provider, X-Request-Id\r\n"
      "%s"
      "Connection: close\r\n\r\n",
      status,
      status == 200 ? "OK" : "Upstream",
      extra_headers ? extra_headers : "");
  if (ohlen <= 0 || (size_t)ohlen >= sizeof(out_hdr) || !send_all(client_fd, out_hdr, (size_t)ohlen)) {
    io_close(&io);
    return NFLOW_ERR_IO;
  }
  size_t after_off = (size_t)(sep + 4 - hbuf);
  if (hused > after_off && !send_all(client_fd, hbuf + after_off, hused - after_off)) {
    io_close(&io);
    return NFLOW_ERR_IO;
  }
  char chunk[4096];
  while (1) {
    ssize_t n = io_recv(&io, chunk, sizeof(chunk));
    if (n <= 0) {
      break;
    }
    if (!send_all(client_fd, chunk, (size_t)n)) {
      break;
    }
  }
  io_close(&io);
  return NFLOW_OK;
}

static void extract_header_token(const char *hdr, char *out, size_t out_cap) {
  if (!out || out_cap == 0) {
    return;
  }
  out[0] = '\0';
  const char *p = hdr;
  while (*p != '\0') {
    if (p == hdr || p[-1] == '\n') {
      const char *val = NULL;
      if (starts_with_ci(p, "authorization:")) {
        val = p + 14;
      } else if (starts_with_ci(p, "x-api-key:")) {
        val = p + 10;
      }
      if (val) {
        while (*val == ' ' || *val == '\t') {
          val++;
        }
        if (starts_with_ci(val, "bearer ")) {
          val += 7;
        }
        size_t j = 0;
        while (val[j] != '\0' && val[j] != '\r' && val[j] != '\n' && j + 1 < out_cap) {
          out[j] = val[j];
          j++;
        }
        out[j] = '\0';
        return;
      }
    }
    const char *nl = strchr(p, '\n');
    if (!nl) {
      break;
    }
    p = nl + 1;
  }
}

bool nflow_http_read_request_ex(
    int fd,
    char *method,
    size_t method_cap,
    char *path,
    size_t path_cap,
    char *auth_header,
    size_t auth_cap,
    char **out_body,
    size_t *out_body_len) {
  if (!method || method_cap == 0 || !path || path_cap == 0 || !out_body || !out_body_len) {
    return false;
  }
  *out_body = NULL;
  *out_body_len = 0;
  if (auth_header && auth_cap > 0) {
    auth_header[0] = '\0';
  }

  size_t cap = 8192;
  size_t len = 0;
  char *buf = (char *)malloc(cap);
  if (!buf) {
    return false;
  }

  char *hdr_end = NULL;
  while (1) {
    if (len + 1024 + 1 > cap) {
      size_t ncap = cap * 2;
      if (ncap > 4U * 1024U * 1024U) {
        free(buf);
        return false;
      }
      char *tmp = (char *)realloc(buf, ncap);
      if (!tmp) {
        free(buf);
        return false;
      }
      buf = tmp;
      cap = ncap;
    }
    ssize_t n = recv(fd, buf + len, cap - len - 1, 0);
    if (n <= 0) {
      free(buf);
      return false;
    }
    len += (size_t)n;
    buf[len] = '\0';
    hdr_end = strstr(buf, "\r\n\r\n");
    if (hdr_end) {
      break;
    }
  }

  size_t hdr_len = (size_t)(hdr_end - buf);
  buf[hdr_len] = '\0';
  extract_header_token(buf, auth_header, auth_cap);
  size_t need = 0U;
  if (!parse_content_length_strict(buf, &need)) {
    free(buf);
    return false;
  }

  char *line_end = strstr(buf, "\r\n");
  if (line_end) {
    *line_end = '\0';
  }
  char fmt[64];
  snprintf(
      fmt,
      sizeof(fmt),
      "%%%llus %%%llus",
      (unsigned long long)(method_cap - 1),
      (unsigned long long)(path_cap - 1));
  if (sscanf(buf, fmt, method, path) != 2) {
    free(buf);
    return false;
  }

  size_t body_off = hdr_len + 4;
  while (len - body_off < need) {
    if (body_off + need + 1 > cap) {
      char *tmp = (char *)realloc(buf, body_off + need + 1);
      if (!tmp) {
        free(buf);
        return false;
      }
      buf = tmp;
      cap = body_off + need + 1;
    }
    ssize_t n = recv(fd, buf + len, (body_off + need) - len, 0);
    if (n <= 0) {
      free(buf);
      return false;
    }
    len += (size_t)n;
  }

  char *body = (char *)malloc(need + 1);
  if (!body) {
    free(buf);
    return false;
  }
  size_t avail = len > body_off ? len - body_off : 0;
  if (avail > need) {
    avail = need;
  }
  if (avail > 0) {
    memcpy(body, buf + body_off, avail);
  }
  body[avail] = '\0';
  free(buf);
  *out_body = body;
  *out_body_len = avail;
  return true;
}

bool nflow_http_read_request(
    int fd,
    char *method,
    size_t method_cap,
    char *path,
    size_t path_cap,
    char **out_body,
    size_t *out_body_len) {
  return nflow_http_read_request_ex(fd, method, method_cap, path, path_cap, NULL, 0, out_body, out_body_len);
}

void nflow_http_send_response(
    int fd,
    int status_code,
    const char *status_text,
    const char *content_type,
    const char *extra_headers,
    const char *body,
    size_t body_len) {
  const char *st_txt = status_text ? status_text : "OK";
  const char *ct = content_type ? content_type : "application/json";
  const char *eh = extra_headers ? extra_headers : "";
  unsigned long long blen = (unsigned long long)(body ? body_len : 0U);
  const char *fmt =
      "HTTP/1.1 %d %s\r\n"
      "Content-Type: %s\r\n"
      "Content-Length: %llu\r\n"
      "Access-Control-Allow-Origin: *\r\n"
      "Access-Control-Allow-Headers: Content-Type, Authorization, X-API-Key, X-NFlow-Cache\r\n"
      "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n"
      "Access-Control-Expose-Headers: X-NFlow-Cache, X-NFlow-Provider, X-Request-Id\r\n"
      "%s"
      "Connection: close\r\n\r\n";
  char hdr[2048];
  int hlen = snprintf(hdr, sizeof(hdr), fmt, status_code, st_txt, ct, blen, eh);
  if (hlen > 0) {
    if ((size_t)hlen < sizeof(hdr)) {
      (void)send_all(fd, hdr, (size_t)hlen);
    } else {
      char *dyn = (char *)malloc((size_t)hlen + 1U);
      if (dyn) {
        int hlen2 = snprintf(dyn, (size_t)hlen + 1U, fmt, status_code, st_txt, ct, blen, eh);
        if (hlen2 > 0 && hlen2 <= hlen) {
          (void)send_all(fd, dyn, (size_t)hlen2);
        }
        free(dyn);
      } else {
        (void)send_all(fd, hdr, sizeof(hdr) - 1U);
      }
    }
  }
  if (body && body_len > 0U) {
    (void)send_all(fd, body, body_len);
  }
}

static bool parse_strict_port(const char *s, uint16_t *out) {
  if (!s || *s == '\0') {
    return false;
  }
  unsigned long val = 0UL;
  for (const char *p = s; *p != '\0'; p++) {
    if (*p < '0' || *p > '9') {
      return false;
    }
    val = val * 10UL + (unsigned long)(*p - '0');
    if (val > 65535UL) {
      return false;
    }
  }
  if (val == 0UL) {
    return false;
  }
  *out = (uint16_t)val;
  return true;
}

bool nflow_parse_http_url(
    const char *url,
    char *host,
    size_t host_cap,
    uint16_t *port,
    char *path,
    size_t path_cap) {
  if (!url || !host || host_cap == 0 || !port) {
    return false;
  }
  const char *p = url;
  uint16_t def_port = 80;
  if (strncmp(p, "http://", 7) == 0) {
    p += 7;
    def_port = 80;
  } else if (strncmp(p, "https://", 8) == 0) {
    p += 8;
    def_port = 443;
  } else {
    return false;
  }
  const char *slash = strchr(p, '/');
  size_t hp_len = slash ? (size_t)(slash - p) : strlen(p);
  if (hp_len == 0 || hp_len >= 200) {
    return false;
  }
  char hp[200];
  memcpy(hp, p, hp_len);
  hp[hp_len] = '\0';
  for (size_t i = 0; i < hp_len; ++i) {
    unsigned char ch = (unsigned char)hp[i];
    if (ch <= 0x20 || ch >= 0x7f || ch == '?' || ch == '#' || ch == '@') {
      return false;
    }
  }

  const char *host_src = hp;
  if (hp[0] == '[') {
    char *rbracket = strchr(hp + 1, ']');
    if (!rbracket || rbracket == hp + 1) {
      return false;
    }
    *rbracket = '\0';
    host_src = hp + 1;
    if (rbracket[1] == ':') {
      if (!parse_strict_port(rbracket + 2, port)) {
        return false;
      }
    } else if (rbracket[1] == '\0') {
      *port = def_port;
    } else {
      return false;
    }
  } else {
    char *colon = strrchr(hp, ':');
    if (colon) {
      *colon = '\0';
      if (!parse_strict_port(colon + 1, port)) {
        return false;
      }
    } else {
      *port = def_port;
    }
    if (strchr(host_src, ':') != NULL) {
      return false;
    }
  }
  if (host_src[0] == '\0' || strlen(host_src) >= host_cap) {
    return false;
  }
  strncpy(host, host_src, host_cap - 1);
  host[host_cap - 1] = '\0';
  if (path && path_cap > 0) {
    if (slash) {
      strncpy(path, slash, path_cap - 1);
      path[path_cap - 1] = '\0';
    } else {
      path[0] = '\0';
    }
  }
  return host[0] != '\0';
}

bool nflow_url_encode_component(const char *src, char *dst, size_t dst_cap) {
  static const char k_hex[] = "0123456789ABCDEF";
  if (!src || !dst || dst_cap == 0U) {
    return false;
  }
  size_t pos = 0U;
  for (const unsigned char *p = (const unsigned char *)src; *p != '\0'; p++) {
    unsigned char ch = *p;
    bool unreserved = ((ch >= 'A' && ch <= 'Z') ||
                       (ch >= 'a' && ch <= 'z') ||
                       (ch >= '0' && ch <= '9') ||
                       ch == '-' || ch == '_' || ch == '.' || ch == '~');
    if (unreserved) {
      if (pos + 2U > dst_cap) {
        return false;
      }
      dst[pos++] = (char)ch;
    } else {
      if (pos + 4U > dst_cap) {
        return false;
      }
      dst[pos++] = '%';
      dst[pos++] = k_hex[(ch >> 4U) & 0x0FU];
      dst[pos++] = k_hex[ch & 0x0FU];
    }
  }
  dst[pos] = '\0';
  return true;
}

static int hex_nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool nflow_url_decode_component(const char *src, size_t src_len, char *dst, size_t dst_cap, bool plus_as_space) {
  if (!src || !dst || dst_cap == 0U) {
    return false;
  }
  size_t pos = 0U;
  for (size_t i = 0U; i < src_len && src[i] != '\0'; i++) {
    if (pos + 1U >= dst_cap) {
      return false;
    }
    char ch = src[i];
    if (ch == '%') {
      if (i + 2U >= src_len) {
        return false;
      }
      int hi = hex_nibble(src[i + 1U]);
      int lo = hex_nibble(src[i + 2U]);
      if (hi < 0 || lo < 0) {
        return false;
      }
      unsigned char decoded = (unsigned char)((hi << 4) | lo);
      if (decoded == 0U) {
        return false;
      }
      dst[pos++] = (char)decoded;
      i += 2U;
    } else if (plus_as_space && ch == '+') {
      dst[pos++] = ' ';
    } else {
      dst[pos++] = ch;
    }
  }
  dst[pos] = '\0';
  return true;
}
