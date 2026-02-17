#include "server.h"
#include "http.h"
#include "log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <time.h>

#define MAX_EVENTS 256

typedef struct {
    int client_fd;
    server_t *srv;
} conn_task_t;

static int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static void handle_connection(void *arg) {
    conn_task_t *task = (conn_task_t *)arg;
    int fd = task->client_fd;
    server_t *srv = task->srv;
    free(task);

    __sync_add_and_fetch(&srv->ctx.active_connections, 1);

    char buf[HTTP_BUF_SIZE];
    int keep_alive = 1;

    while (keep_alive && srv->running) {
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        if (n <= 0) break;

        buf[n] = '\0';

        http_request_t req;
        if (http_parse_request(buf, (size_t)n, &req) < 0) {
            const char *resp = "HTTP/1.1 400 Bad Request\r\n"
                               "Content-Length: 0\r\n"
                               "Connection: close\r\n\r\n";
            write(fd, resp, strlen(resp));
            break;
        }

        response_send(fd, &req, &srv->ctx);
        __sync_add_and_fetch(&srv->ctx.requests_served, 1);

        keep_alive = req.keep_alive;
    }

    __sync_sub_and_fetch(&srv->ctx.active_connections, 1);
    close(fd);
}

server_t *server_create(const server_config_t *config) {
    server_t *srv = calloc(1, sizeof(server_t));
    if (!srv) return NULL;

    srv->ctx.docroot = config->docroot;
    srv->ctx.worker_threads = config->thread_count;
    srv->ctx.start_time = time(NULL);
    srv->ctx.requests_served = 0;
    srv->ctx.active_connections = 0;
    srv->running = 1;

    /* Create socket */
    srv->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (srv->listen_fd < 0) {
        log_msg(LOG_ERROR, "socket(): %s", strerror(errno));
        free(srv);
        return NULL;
    }

    int opt = 1;
    setsockopt(srv->listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    setsockopt(srv->listen_fd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt));
    set_nonblocking(srv->listen_fd);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons((uint16_t)config->port),
    };

    if (bind(srv->listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        log_msg(LOG_ERROR, "bind(): %s", strerror(errno));
        close(srv->listen_fd);
        free(srv);
        return NULL;
    }

    if (listen(srv->listen_fd, SOMAXCONN) < 0) {
        log_msg(LOG_ERROR, "listen(): %s", strerror(errno));
        close(srv->listen_fd);
        free(srv);
        return NULL;
    }

    /* Create epoll */
    srv->epoll_fd = epoll_create1(0);
    struct epoll_event ev = { .events = EPOLLIN, .data.fd = srv->listen_fd };
    epoll_ctl(srv->epoll_fd, EPOLL_CTL_ADD, srv->listen_fd, &ev);

    /* Create thread pool */
    srv->pool = threadpool_create(config->thread_count);

    log_msg(LOG_INFO, "NetStack listening on :%d (%d workers, docroot: %s)",
            config->port, config->thread_count, config->docroot);

    return srv;
}

int server_run(server_t *srv) {
    struct epoll_event events[MAX_EVENTS];

    while (srv->running) {
        int n = epoll_wait(srv->epoll_fd, events, MAX_EVENTS, 1000);
        if (n < 0) {
            if (errno == EINTR) continue;
            log_msg(LOG_ERROR, "epoll_wait(): %s", strerror(errno));
            return -1;
        }

        for (int i = 0; i < n; i++) {
            if (events[i].data.fd == srv->listen_fd) {
                /* Accept new connections */
                struct sockaddr_in client_addr;
                socklen_t addr_len = sizeof(client_addr);

                int client_fd;
                while ((client_fd = accept(srv->listen_fd,
                        (struct sockaddr *)&client_addr, &addr_len)) >= 0) {

                    conn_task_t *task = malloc(sizeof(conn_task_t));
                    if (!task) { close(client_fd); continue; }

                    task->client_fd = client_fd;
                    task->srv = srv;
                    threadpool_submit(srv->pool, handle_connection, task);
                }
            }
        }
    }

    return 0;
}

void server_shutdown(server_t *srv) {
    if (!srv) return;

    srv->running = 0;
    log_msg(LOG_INFO, "Shutting down... (served %ld requests)", srv->ctx.requests_served);

    threadpool_destroy(srv->pool);
    close(srv->epoll_fd);
    close(srv->listen_fd);
    free(srv);
}
