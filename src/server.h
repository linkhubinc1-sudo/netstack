#ifndef NS_SERVER_H
#define NS_SERVER_H

#include "response.h"
#include "threadpool.h"

typedef struct {
    int port;
    int thread_count;
    char *docroot;
} server_config_t;

typedef struct {
    int listen_fd;
    int epoll_fd;
    threadpool_t *pool;
    server_ctx_t ctx;
    volatile int running;
} server_t;

server_t *server_create(const server_config_t *config);
int server_run(server_t *srv);
void server_shutdown(server_t *srv);

#endif
