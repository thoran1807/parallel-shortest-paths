#ifndef GRAPH_H
#define GRAPH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define MAX_VERTICES (INT32_C(1) << 28)
#define MAX_EDGES (INT32_C(1) << 29)
#define MAX_THREADS 1024

/* Distance of a vertex the source cannot reach. */
#define UNREACHED INT64_MAX

/* Undirected graph in compressed sparse row form: the neighbours of v are
 * target[first[v]] .. target[first[v + 1] - 1]. */
typedef struct {
    int32_t vertices;
    size_t *first;
    int32_t *target;
    int32_t *weight;
    bool unit_weights;
} Graph;

typedef struct {
    int32_t source;
    int threads;
} Query;

/* Reads "V E SOURCE THREADS" followed by E lines of "U V [WEIGHT]". On failure
 * returns false with a message in error and nothing to free. */
bool graph_read(FILE *in, Graph *graph, Query *query, char *error, size_t error_size);

void graph_free(Graph *graph);

#endif
