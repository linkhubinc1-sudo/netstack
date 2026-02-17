#include "response.h"
#include "log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/sendfile.h>
#include <fcntl.h>
#include <time.h>

#define RESP_BUF_SIZE 4096

static void send_error(int fd, int code, const char *reason, int head_only) {
    char body[256];
    int body_len = snprintf(body, sizeof(body),
        "<html><body><h1>%d %s</h1></body></html>\r\n", code, reason);

    char header[512];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: text/html\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n"
        "Server: NetStack\r\n"
        "\r\n", code, reason, body_len);

    write(fd, header, (size_t)hlen);
    if (!head_only) write(fd, body, (size_t)body_len);
}

static int send_json_status(int fd, const http_request_t *req, server_ctx_t *ctx) {
    time_t uptime = time(NULL) - ctx->start_time;

    char json[512];
    int jlen = snprintf(json, sizeof(json),
        "{\"uptime_seconds\":%ld,\"requests_served\":%ld,"
        "\"active_connections\":%ld,\"worker_threads\":%d}",
        (long)uptime, ctx->requests_served,
        ctx->active_connections, ctx->worker_threads);

    char header[512];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %d\r\n"
        "Connection: %s\r\n"
        "Server: NetStack\r\n"
        "\r\n", jlen, req->keep_alive ? "keep-alive" : "close");

    write(fd, header, (size_t)hlen);
    if (req->method != METHOD_HEAD) write(fd, json, (size_t)jlen);

    return 0;
}

static int send_file(int fd, const http_request_t *req, const char *filepath) {
    struct stat st;
    if (stat(filepath, &st) < 0) {
        send_error(fd, 404, "Not Found", req->method == METHOD_HEAD);
        return -1;
    }

    if (S_ISDIR(st.st_mode)) {
        /* Try index.html */
        char index_path[HTTP_MAX_PATH + 16];
        snprintf(index_path, sizeof(index_path), "%s/index.html", filepath);
        if (stat(index_path, &st) < 0) {
            send_error(fd, 404, "Not Found", req->method == METHOD_HEAD);
            return -1;
        }
        filepath = index_path;
    }

    int file_fd = open(filepath, O_RDONLY);
    if (file_fd < 0) {
        send_error(fd, 500, "Internal Server Error", req->method == METHOD_HEAD);
        return -1;
    }

    const char *mime = http_mime_type(filepath);

    char header[RESP_BUF_SIZE];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %ld\r\n"
        "Connection: %s\r\n"
        "Server: NetStack\r\n"
        "\r\n", mime, (long)st.st_size, req->keep_alive ? "keep-alive" : "close");

    write(fd, header, (size_t)hlen);

    if (req->method != METHOD_HEAD) {
        off_t offset = 0;
        size_t remaining = (size_t)st.st_size;
        while (remaining > 0) {
            ssize_t sent = sendfile(fd, file_fd, &offset, remaining);
            if (sent <= 0) break;
            remaining -= (size_t)sent;
        }
    }

    close(file_fd);
    return 0;
}

int response_send(int fd, const http_request_t *req, server_ctx_t *ctx) {
    if (req->method == METHOD_UNKNOWN) {
        send_error(fd, 405, "Method Not Allowed", 0);
        return -1;
    }

    /* API routes */
    if (strcmp(req->path, "/api/status") == 0) {
        return send_json_status(fd, req, ctx);
    }

    /* Static file serving */
    char filepath[HTTP_MAX_PATH * 2];
    snprintf(filepath, sizeof(filepath), "%s%s", ctx->docroot, req->path);

    return send_file(fd, req, filepath);
}
