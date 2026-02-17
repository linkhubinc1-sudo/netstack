#include "http.h"
#include "log.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <ctype.h>

static const struct {
    const char *ext;
    const char *mime;
} mime_map[] = {
    { ".html", "text/html" },
    { ".htm",  "text/html" },
    { ".css",  "text/css" },
    { ".js",   "application/javascript" },
    { ".json", "application/json" },
    { ".txt",  "text/plain" },
    { ".png",  "image/png" },
    { ".jpg",  "image/jpeg" },
    { ".jpeg", "image/jpeg" },
    { ".gif",  "image/gif" },
    { ".svg",  "image/svg+xml" },
    { ".ico",  "image/x-icon" },
    { ".woff", "font/woff" },
    { ".woff2","font/woff2" },
    { ".pdf",  "application/pdf" },
    { NULL, NULL }
};

/* Decode %XX sequences in-place */
static void url_decode(char *str) {
    char *src = str, *dst = str;
    while (*src) {
        if (*src == '%' && isxdigit((unsigned char)src[1]) && isxdigit((unsigned char)src[2])) {
            char hex[3] = { src[1], src[2], '\0' };
            *dst++ = (char)strtol(hex, NULL, 16);
            src += 3;
        } else if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
}

/* Reject path traversal attempts */
static int path_is_safe(const char *path) {
    if (strstr(path, "..")) return 0;
    if (path[0] != '/') return 0;
    return 1;
}

int http_parse_request(const char *buf, size_t len, http_request_t *req) {
    memset(req, 0, sizeof(*req));
    req->keep_alive = 1; /* HTTP/1.1 default */

    /* Find end of request line */
    const char *end = buf + len;
    const char *line_end = memchr(buf, '\r', len);
    if (!line_end || line_end + 1 >= end || line_end[1] != '\n') return -1;

    /* Parse method */
    char method[HTTP_MAX_METHOD];
    const char *p = buf;
    int i = 0;
    while (p < line_end && *p != ' ' && i < HTTP_MAX_METHOD - 1) {
        method[i++] = *p++;
    }
    method[i] = '\0';

    if (strcmp(method, "GET") == 0) req->method = METHOD_GET;
    else if (strcmp(method, "HEAD") == 0) req->method = METHOD_HEAD;
    else req->method = METHOD_UNKNOWN;

    if (*p != ' ') return -1;
    p++;

    /* Parse path */
    i = 0;
    while (p < line_end && *p != ' ' && *p != '?' && i < HTTP_MAX_PATH - 1) {
        req->path[i++] = *p++;
    }
    req->path[i] = '\0';

    /* Skip query string */
    while (p < line_end && *p != ' ') p++;

    url_decode(req->path);

    if (!path_is_safe(req->path)) {
        log_msg(LOG_WARN, "Path traversal attempt: %s", req->path);
        return -1;
    }

    /* Skip to version */
    if (*p != ' ') return -1;
    p++;

    if (sscanf(p, "HTTP/%d.%d", &req->version_major, &req->version_minor) != 2) {
        return -1;
    }

    /* Parse headers */
    p = line_end + 2; /* skip \r\n */
    req->header_count = 0;

    while (p < end - 1 && !(p[0] == '\r' && p[1] == '\n')) {
        if (req->header_count >= HTTP_MAX_HEADERS) break;

        line_end = memchr(p, '\r', (size_t)(end - p));
        if (!line_end) break;

        const char *colon = memchr(p, ':', (size_t)(line_end - p));
        if (!colon) { p = line_end + 2; continue; }

        http_header_t *h = &req->headers[req->header_count];

        size_t key_len = (size_t)(colon - p);
        if (key_len >= sizeof(h->key)) key_len = sizeof(h->key) - 1;
        memcpy(h->key, p, key_len);
        h->key[key_len] = '\0';

        const char *val = colon + 1;
        while (val < line_end && *val == ' ') val++;
        size_t val_len = (size_t)(line_end - val);
        if (val_len >= sizeof(h->value)) val_len = sizeof(h->value) - 1;
        memcpy(h->value, val, val_len);
        h->value[val_len] = '\0';

        req->header_count++;
        p = line_end + 2;
    }

    /* Check Connection header */
    const char *conn = http_get_header(req, "Connection");
    if (conn) {
        if (strcasecmp(conn, "close") == 0) req->keep_alive = 0;
    }
    if (req->version_major == 1 && req->version_minor == 0) {
        req->keep_alive = 0; /* HTTP/1.0 default is close */
    }

    return 0;
}

const char *http_get_header(const http_request_t *req, const char *key) {
    for (int i = 0; i < req->header_count; i++) {
        if (strcasecmp(req->headers[i].key, key) == 0) {
            return req->headers[i].value;
        }
    }
    return NULL;
}

const char *http_mime_type(const char *path) {
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";

    for (int i = 0; mime_map[i].ext; i++) {
        if (strcasecmp(dot, mime_map[i].ext) == 0) {
            return mime_map[i].mime;
        }
    }
    return "application/octet-stream";
}
