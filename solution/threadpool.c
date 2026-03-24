#include <stdlib.h>
#include <pthread.h>
#include "threadpool.h"

static void *worker(void *arg)
{
    threadpool_t *pool = (threadpool_t *)arg;
    while (1)
    {
        pthread_mutex_lock(&pool->lock);

        // Wait for a task to be available
        while (pool->queue_size == 0 && !pool->shutdown)
        {
            pthread_cond_wait(&pool->not_empty, &pool->lock);
        }

        // if the pool is shutting down, exit the loop
        if (pool->shutdown && pool->queue_size == 0)
        {
            pthread_mutex_unlock(&pool->lock);
            break;
        }

        // dequeue the task
        task_t task = pool->queue[pool->queue_head];
        pool->queue_head = (pool->queue_head + 1) % pool->queue_capacity;
        pool->queue_size--;

        // signal a worker to wake up
        pthread_cond_signal(&pool->not_full);
        pthread_mutex_unlock(&pool->lock);

        // execute the task
        task.func(task.arg);
    }

    return NULL;
}

threadpool_t *threadpool_create(int num_threads, int queue_capacity)
{
    if (num_threads <= 0 || queue_capacity <= 0)
    {
        return NULL;
    }

    threadpool_t *pool = (threadpool_t *)malloc(sizeof(threadpool_t));
    if (!pool)
    {
        return NULL;
    }

    pool->num_threads = num_threads;
    pool->queue_capacity = queue_capacity;
    pool->queue_size = 0;
    pool->queue_head = 0;
    pool->queue_tail = 0;
    pool->shutdown = 0;

    pool->threads = (pthread_t *)malloc(num_threads * sizeof(pthread_t));
    pool->queue = malloc(sizeof(task_t) * queue_capacity);

    if (!pool->threads || !pool->queue)
    {
        free(pool->threads);
        free(pool->queue);
        free(pool);
        return NULL;
    }

    // Initialize the mutex and condition variables
    pthread_mutex_init(&pool->lock, NULL);
    pthread_cond_init(&pool->not_empty, NULL);
    pthread_cond_init(&pool->not_full, NULL);

    for (int i = 0; i < num_threads; i++)
    {
        pthread_create(&pool->threads[i], NULL, worker, pool);
    }

    return pool;
}

int threadpool_submit(threadpool_t *pool, void (*func)(void *), void *arg)
{
    pthread_mutex_lock(&pool->lock);

    while (pool->queue_size == pool->queue_capacity && !pool->shutdown)
    {
        pthread_cond_wait(&pool->not_full, &pool->lock);
    }
    if (pool->shutdown)
    {
        pthread_mutex_unlock(&pool->lock);
        return -1;
    }

    // enqueue the task
    pool->queue[pool->queue_tail].func = func;
    pool->queue[pool->queue_tail].arg = arg;
    pool->queue_tail = (pool->queue_tail + 1) % pool->queue_capacity;
    pool->queue_size++;

    // signal a worker to wake up
    pthread_cond_signal(&pool->not_empty);
    pthread_mutex_unlock(&pool->lock);

    return 0;
}

void threadpool_destroy(threadpool_t *pool)
{
    pthread_mutex_lock(&pool->lock);
    pool->shutdown = 1;

    // wake up all workers
    pthread_cond_broadcast(&pool->not_empty);
    pthread_cond_broadcast(&pool->not_full);
    pthread_mutex_unlock(&pool->lock);

    // join all workers
    for (int i = 0; i < pool->num_threads; i++)
    {
        pthread_join(pool->threads[i], NULL);
    }

    // destroy the mutex and condition variables
    pthread_mutex_destroy(&pool->lock);
    pthread_cond_destroy(&pool->not_empty);
    pthread_cond_destroy(&pool->not_full);

    // free the queue and threads
    free(pool->queue);
    free(pool->threads);
    free(pool);
}
