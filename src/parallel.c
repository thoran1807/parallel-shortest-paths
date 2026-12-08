/* Parallel Bellman-Ford with in-place updates.
 *
 * Each thread owns a contiguous block of vertices and is the only writer of their
 * distances. A round is one sweep in which every vertex takes the best distance
 * offered by its neighbours. Neighbours owned by other threads may be read while
 * they change, so distances are relaxed atomics: a stale value is merely larger
 * than the final one and is picked up in a later round. The search is over after
 * a round in which no thread changed anything. */

#include "sssp.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>

typedef struct {
    const Graph *graph;
    _Atomic int64_t *dist;
    pthread_mutex_t gate; /* holds workers back until the barrier exists */
    pthread_barrier_t barrier;
    bool ready; /* written under gate */
    atomic_bool changed;
    bool converged;
    int rounds;
} Shared;

typedef struct {
    Shared *shared;
    int32_t begin, end;
    pthread_t thread;
} Worker;

static bool sweep(const Graph *graph, _Atomic int64_t *dist, int32_t begin, int32_t end)
{
    bool improved = false;
    for (int32_t v = begin; v < end; v++) {
        int64_t current = atomic_load_explicit(&dist[v], memory_order_relaxed);
        int64_t best = current;
        for (size_t k = graph->first[v]; k < graph->first[v + 1]; k++) {
            int64_t offer =
                atomic_load_explicit(&dist[graph->target[k]], memory_order_relaxed);
            /* Written as a subtraction so that UNREACHED cannot overflow. */
            if (offer < best - graph->weight[k])
                best = offer + graph->weight[k];
        }
        if (best < current) {
            atomic_store_explicit(&dist[v], best, memory_order_relaxed);
            improved = true;
        }
    }
    return improved;
}

static void run_rounds(const Worker *worker)
{
    Shared *shared = worker->shared;
    do {
        if (sweep(shared->graph, shared->dist, worker->begin, worker->end))
            atomic_store_explicit(&shared->changed, true, memory_order_relaxed);

        /* One thread decides while the rest wait at the second barrier. */
        if (pthread_barrier_wait(&shared->barrier) == PTHREAD_BARRIER_SERIAL_THREAD) {
            shared->converged =
                !atomic_load_explicit(&shared->changed, memory_order_relaxed);
            atomic_store_explicit(&shared->changed, false, memory_order_relaxed);
            shared->rounds++;
        }
        pthread_barrier_wait(&shared->barrier);
    } while (!shared->converged);
}

static void *start_worker(void *argument)
{
    Worker *worker = argument;
    pthread_mutex_lock(&worker->shared->gate);
    bool ready = worker->shared->ready;
    pthread_mutex_unlock(&worker->shared->gate);
    if (ready)
        run_rounds(worker);
    return NULL;
}

/* Gives each worker a block with about the same number of vertices plus edges. */
static void partition(const Graph *graph, Worker *workers, int count)
{
    size_t total = graph->first[graph->vertices] + (size_t)graph->vertices;
    int32_t v = 0;
    for (int i = 0; i < count; i++) {
        size_t limit = total / (size_t)count * (size_t)(i + 1);
        workers[i].begin = v;
        while (v < graph->vertices && graph->first[v] + (size_t)v < limit)
            v++;
        workers[i].end = i == count - 1 ? graph->vertices : v;
    }
}

bool solve_parallel(const Graph *graph, int32_t source, int threads, int64_t *dist,
                    ParallelStats *stats)
{
    if (threads > graph->vertices)
        threads = graph->vertices;

    Shared shared = {.graph = graph, .gate = PTHREAD_MUTEX_INITIALIZER};
    Worker *workers = calloc((size_t)threads, sizeof *workers);
    shared.dist = malloc((size_t)graph->vertices * sizeof *shared.dist);
    bool ok = workers && shared.dist;

    if (ok) {
        for (int32_t v = 0; v < graph->vertices; v++)
            atomic_init(&shared.dist[v], v == source ? 0 : UNREACHED);
        atomic_init(&shared.changed, false);
        for (int i = 0; i < threads; i++)
            workers[i].shared = &shared;

        /* The calling thread is worker 0. */
        pthread_mutex_lock(&shared.gate);
        int running = 1;
        while (running < threads && pthread_create(&workers[running].thread, NULL,
                                                   start_worker, &workers[running]) == 0)
            running++;
        partition(graph, workers, running);
        ok = pthread_barrier_init(&shared.barrier, NULL, (unsigned)running) == 0;
        shared.ready = ok;
        pthread_mutex_unlock(&shared.gate);

        if (ok)
            run_rounds(&workers[0]);
        for (int i = 1; i < running; i++)
            pthread_join(workers[i].thread, NULL);

        if (ok) {
            pthread_barrier_destroy(&shared.barrier);
            for (int32_t v = 0; v < graph->vertices; v++)
                dist[v] = atomic_load_explicit(&shared.dist[v], memory_order_relaxed);
            *stats = (ParallelStats){.threads = running, .rounds = shared.rounds};
        }
    }

    free(shared.dist);
    free(workers);
    return ok;
}
