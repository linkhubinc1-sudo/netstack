#ifndef NS_THREADPOOL_H
#define NS_THREADPOOL_H

#include <pthread.h>

typedef struct task {
    void (*fn)(void *arg);
    void *arg;
    struct task *next;
} task_t;

typedef struct {
    pthread_t *threads;
    int thread_count;
    task_t *head;
    task_t *tail;
    int queue_size;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    int shutdown;
} threadpool_t;

threadpool_t *threadpool_create(int thread_count);
int threadpool_submit(threadpool_t *pool, void (*fn)(void *), void *arg);
void threadpool_destroy(threadpool_t *pool);

#endif
