#include "sssp.h"

#include <stdlib.h>

static bool breadth_first(const Graph *graph, int32_t source, int64_t *dist)
{
    int32_t *queue = malloc((size_t)graph->vertices * sizeof *queue);
    if (!queue)
        return false;
    size_t head = 0, tail = 0;
    queue[tail++] = source;
    dist[source] = 0;
    while (head < tail) {
        int32_t u = queue[head++];
        for (size_t k = graph->first[u]; k < graph->first[u + 1]; k++) {
            int32_t v = graph->target[k];
            if (dist[v] == UNREACHED) {
                dist[v] = dist[u] + 1;
                queue[tail++] = v;
            }
        }
    }
    free(queue);
    return true;
}

typedef struct {
    int64_t distance;
    int32_t vertex;
} Entry;

static void push(Entry *heap, size_t *size, Entry entry)
{
    size_t i = (*size)++;
    while (i > 0 && heap[(i - 1) / 2].distance > entry.distance) {
        heap[i] = heap[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    heap[i] = entry;
}

static Entry pop(Entry *heap, size_t *size)
{
    Entry top = heap[0];
    Entry last = heap[--*size];
    size_t i = 0, child;
    while ((child = 2 * i + 1) < *size) {
        if (child + 1 < *size && heap[child + 1].distance < heap[child].distance)
            child++;
        if (heap[child].distance >= last.distance)
            break;
        heap[i] = heap[child];
        i = child;
    }
    heap[i] = last;
    return top;
}

/* Stale entries are left in the heap and skipped when popped, so it can hold one
 * entry for every successful relaxation: at most one per directed edge. */
static bool dijkstra(const Graph *graph, int32_t source, int64_t *dist)
{
    Entry *heap = malloc((graph->first[graph->vertices] + 1) * sizeof *heap);
    if (!heap)
        return false;
    size_t size = 0;
    dist[source] = 0;
    push(heap, &size, (Entry){0, source});
    while (size > 0) {
        Entry next = pop(heap, &size);
        int32_t u = next.vertex;
        if (next.distance > dist[u])
            continue;
        for (size_t k = graph->first[u]; k < graph->first[u + 1]; k++) {
            int32_t v = graph->target[k];
            int64_t through = dist[u] + graph->weight[k];
            if (through < dist[v]) {
                dist[v] = through;
                push(heap, &size, (Entry){through, v});
            }
        }
    }
    free(heap);
    return true;
}

bool solve_sequential(const Graph *graph, int32_t source, int64_t *dist)
{
    for (int32_t v = 0; v < graph->vertices; v++)
        dist[v] = UNREACHED;
    return graph->unit_weights ? breadth_first(graph, source, dist)
                               : dijkstra(graph, source, dist);
}
