#ifndef NS_RESPONSE_H
#define NS_RESPONSE_H

#include "http.h"

typedef struct {
    char *docroot;
    long requests_served;
    long active_connections;
    int worker_threads;
    time_t start_time;
} server_ctx_t;

/* Build and send response for the given request. Returns 0 on success. */
int response_send(int fd, const http_request_t *req, server_ctx_t *ctx);

#endif
