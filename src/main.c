#include "server.h"
#include "log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <getopt.h>

static server_t *g_server = NULL;

static void signal_handler(int sig) {
    (void)sig;
    if (g_server) {
        g_server->running = 0;
    }
}

static void print_usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [options]\n"
        "  -p PORT      Listen port (default: 8080)\n"
        "  -t THREADS   Worker thread count (default: 4)\n"
        "  -d DOCROOT   Document root (default: ./www)\n"
        "  -v           Verbose (debug logging)\n"
        "  -h           Show this help\n",
        prog);
}

int main(int argc, char **argv) {
    server_config_t config = {
        .port = 8080,
        .thread_count = 4,
        .docroot = "./www",
    };

    log_level_t log_level = LOG_INFO;
    int opt;

    while ((opt = getopt(argc, argv, "p:t:d:vh")) != -1) {
        switch (opt) {
            case 'p': config.port = atoi(optarg); break;
            case 't': config.thread_count = atoi(optarg); break;
            case 'd': config.docroot = optarg; break;
            case 'v': log_level = LOG_DEBUG; break;
            case 'h': print_usage(argv[0]); return 0;
            default:  print_usage(argv[0]); return 1;
        }
    }

    log_init(log_level);

    if (config.port < 1 || config.port > 65535) {
        fprintf(stderr, "Invalid port: %d\n", config.port);
        return 1;
    }
    if (config.thread_count < 1 || config.thread_count > 64) {
        fprintf(stderr, "Thread count must be 1-64\n");
        return 1;
    }

    /* Signal handling */
    struct sigaction sa = { .sa_handler = signal_handler };
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    g_server = server_create(&config);
    if (!g_server) {
        log_msg(LOG_ERROR, "Failed to create server");
        return 1;
    }

    server_run(g_server);
    server_shutdown(g_server);

    return 0;
}
