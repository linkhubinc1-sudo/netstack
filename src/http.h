#ifndef NS_HTTP_H
#define NS_HTTP_H

#include <stddef.h>

#define HTTP_MAX_HEADERS  64
#define HTTP_MAX_PATH    2048
#define HTTP_MAX_METHOD    16
#define HTTP_BUF_SIZE    8192

typedef enum { METHOD_GET, METHOD_HEAD, METHOD_UNKNOWN } http_method_t;

typedef struct {
    char key[128];
    char value[512];
} http_header_t;

typedef struct {
    http_method_t method;
    char path[HTTP_MAX_PATH];
    int version_major;
    int version_minor;
    http_header_t headers[HTTP_MAX_HEADERS];
    int header_count;
    int keep_alive;
} http_request_t;

/* Parse raw buffer into request struct. Returns 0 on success, -1 on error. */
int http_parse_request(const char *buf, size_t len, http_request_t *req);

/* Find header value by key. Returns NULL if not found. */
const char *http_get_header(const http_request_t *req, const char *key);

/* Get MIME type for file extension. */
const char *http_mime_type(const char *path);

#endif
