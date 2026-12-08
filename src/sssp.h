#ifndef SSSP_H
#define SSSP_H

#include "graph.h"

typedef struct {
    int threads; /* threads that actually ran */
    int rounds;  /* sweeps over the graph, including the one that found no change */
} ParallelStats;

/* Both solvers fill dist[0 .. V-1] and return false if memory runs out. */

/* Single-threaded reference: breadth-first search when every weight is 1,
 * otherwise Dijkstra with a binary heap. */
bool solve_sequential(const Graph *graph, int32_t source, int64_t *dist);

/* Bellman-Ford spread over `threads` threads. Runs with fewer if the system
 * refuses to create them all. */
bool solve_parallel(const Graph *graph, int32_t source, int threads, int64_t *dist,
                    ParallelStats *stats);

#endif
