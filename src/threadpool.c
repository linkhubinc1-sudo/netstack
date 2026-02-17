#include "threadpool.h"
#include "log.h"
#include <stdlib.h>

static void *worker_thread(void *arg) {
    threadpool_t *pool = (threadpool_t *)arg;

    for (;;) {
        pthread_mutex_lock(&pool->mutex);

        while (pool->head == NULL && !pool->shutdown) {
            pthread_cond_wait(&pool->cond, &pool->mutex);
        }

        if (pool->shutdown && pool->head == NULL) {
            pthread_mutex_unlock(&pool->mutex);
            break;
        }

        task_t *task = pool->head;
        pool->head = task->next;
        if (pool->head == NULL) pool->tail = NULL;
        pool->queue_size--;

        pthread_mutex_unlock(&pool->mutex);

        task->fn(task->arg);
        free(task);
    }

    return NULL;
}

threadpool_t *threadpool_create(int thread_count) {
    threadpool_t *pool = calloc(1, sizeof(threadpool_t));
    if (!pool) return NULL;

    pool->thread_count = thread_count;
    pool->threads = malloc(sizeof(pthread_t) * (size_t)thread_count);
    pool->head = NULL;
    pool->tail = NULL;
    pool->queue_size = 0;
    pool->shutdown = 0;

    pthread_mutex_init(&pool->mutex, NULL);
    pthread_cond_init(&pool->cond, NULL);

    for (int i = 0; i < thread_count; i++) {
        pthread_create(&pool->threads[i], NULL, worker_thread, pool);
    }

    log_msg(LOG_INFO, "Thread pool: %d workers started", thread_count);
    return pool;
}

int threadpool_submit(threadpool_t *pool, void (*fn)(void *), void *arg) {
    task_t *task = malloc(sizeof(task_t));
    if (!task) return -1;

    task->fn = fn;
    task->arg = arg;
    task->next = NULL;

    pthread_mutex_lock(&pool->mutex);

    if (pool->tail) {
        pool->tail->next = task;
    } else {
        pool->head = task;
    }
    pool->tail = task;
    pool->queue_size++;

    pthread_cond_signal(&pool->cond);
    pthread_mutex_unlock(&pool->mutex);

    return 0;
}

void threadpool_destroy(threadpool_t *pool) {
    if (!pool) return;

    pthread_mutex_lock(&pool->mutex);
    pool->shutdown = 1;
    pthread_cond_broadcast(&pool->cond);
    pthread_mutex_unlock(&pool->mutex);

    for (int i = 0; i < pool->thread_count; i++) {
        pthread_join(pool->threads[i], NULL);
    }

    /* Drain remaining tasks */
    task_t *t = pool->head;
    while (t) {
        task_t *next = t->next;
        free(t);
        t = next;
    }

    pthread_mutex_destroy(&pool->mutex);
    pthread_cond_destroy(&pool->cond);
    free(pool->threads);
    free(pool);

    log_msg(LOG_INFO, "Thread pool destroyed");
}
