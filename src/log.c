#include "log.h"
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <pthread.h>

static log_level_t min_level = LOG_INFO;
static pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;

static const char *level_str[] = { "DEBUG", "INFO", "WARN", "ERROR" };
static const char *level_color[] = { "\033[36m", "\033[32m", "\033[33m", "\033[31m" };

void log_init(log_level_t level) {
    min_level = level;
}

void log_msg(log_level_t level, const char *fmt, ...) {
    if (level < min_level) return;

    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);

    char timebuf[20];
    strftime(timebuf, sizeof(timebuf), "%H:%M:%S", &tm);

    pthread_mutex_lock(&log_mutex);

    fprintf(stderr, "%s[%s %s]\033[0m ", level_color[level], timebuf, level_str[level]);

    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);

    fprintf(stderr, "\n");

    pthread_mutex_unlock(&log_mutex);
}
