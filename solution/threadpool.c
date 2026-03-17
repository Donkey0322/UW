#include <stdlib.h>
#include <pthread.h>
#include "threadpool.h"

threadpool_t *threadpool_create(int num_threads, int queue_capacity) {
    // TODO
    return NULL;
}

int threadpool_submit(threadpool_t *pool, void (*func)(void *), void *arg) {
    // TODO
    return -1;
}

void threadpool_destroy(threadpool_t *pool) {
    // TODO
}
