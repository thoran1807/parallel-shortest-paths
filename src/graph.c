#include "graph.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/types.h>

typedef struct {
    FILE *in;
    char *line;
    size_t capacity;
    long number;
    char *error;
    size_t error_size;
} Reader;

static bool fail(const Reader *reader, const char *format, ...)
{
    va_list args;
    int used = snprintf(reader->error, reader->error_size, "line %ld: ", reader->number);
    va_start(args, format);
    if (used >= 0 && (size_t)used < reader->error_size)
        vsnprintf(reader->error + used, reader->error_size - (size_t)used, format, args);
    va_end(args);
    return false;
}

static const char *skip_space(const char *at)
{
    while (isspace((unsigned char)*at))
        at++;
    return at;
}

/* Reads the next non-blank line. */
static bool next_line(Reader *reader)
{
    ssize_t length;
    while ((length = getline(&reader->line, &reader->capacity, reader->in)) >= 0) {
        reader->number++;
        if (*skip_space(reader->line) != '\0')
            return true;
    }
    return false;
}

/* Splits the current line into at most `limit` integers. Returns how many there
 * were, or -1 if the line holds anything else. */
static int integers(const Reader *reader, long long *out, int limit)
{
    const char *at = skip_space(reader->line);
    int count = 0;
    while (*at != '\0') {
        char *end;
        errno = 0;
        long long value = strtoll(at, &end, 10);
        if (end == at || errno != 0 || count == limit ||
            (*end != '\0' && !isspace((unsigned char)*end)))
            return -1;
        out[count++] = value;
        at = skip_space(end);
    }
    return count;
}

static bool read_header(Reader *reader, int32_t *vertices, size_t *edges, Query *query)
{
    long long field[4];
    if (!next_line(reader))
        return fail(reader, "empty input");
    if (integers(reader, field, 4) != 4)
        return fail(reader, "expected \"V E SOURCE THREADS\"");
    if (field[0] < 1 || field[0] > MAX_VERTICES)
        return fail(reader, "V must be between 1 and %d", MAX_VERTICES);
    if (field[1] < 0 || field[1] > MAX_EDGES)
        return fail(reader, "E must be between 0 and %d", MAX_EDGES);
    if (field[2] < 0 || field[2] >= field[0])
        return fail(reader, "SOURCE must be between 0 and V - 1");
    if (field[3] < 1 || field[3] > MAX_THREADS)
        return fail(reader, "THREADS must be between 1 and %d", MAX_THREADS);
    *vertices = (int32_t)field[0];
    *edges = (size_t)field[1];
    query->source = (int32_t)field[2];
    query->threads = (int)field[3];
    return true;
}

typedef struct {
    int32_t u, v, weight;
} Edge;

static bool read_edges(Reader *reader, Edge *list, size_t edges, int32_t vertices)
{
    for (size_t i = 0; i < edges; i++) {
        long long field[3] = {0, 0, 1};
        if (!next_line(reader))
            return fail(reader, "input ends after %zu of %zu edges", i, edges);
        int count = integers(reader, field, 3);
        if (count < 2)
            return fail(reader, "expected \"U V\" or \"U V WEIGHT\"");
        if (field[0] < 0 || field[0] >= vertices || field[1] < 0 || field[1] >= vertices)
            return fail(reader, "vertex out of range");
        if (field[2] < 0 || field[2] > INT32_MAX)
            return fail(reader, "WEIGHT must be between 0 and %d", INT32_MAX);
        list[i] = (Edge){(int32_t)field[0], (int32_t)field[1], (int32_t)field[2]};
    }
    if (next_line(reader))
        return fail(reader, "more lines than the %zu edges declared", edges);
    if (ferror(reader->in))
        return fail(reader, "read error");
    return true;
}

/* Counting sort of both directions of every edge by their starting vertex. */
static bool build(Graph *graph, const Edge *list, size_t edges)
{
    size_t slots = edges > 0 ? 2 * edges : 1;
    graph->first = calloc((size_t)graph->vertices + 1, sizeof *graph->first);
    graph->target = malloc(slots * sizeof *graph->target);
    graph->weight = malloc(slots * sizeof *graph->weight);
    if (!graph->first || !graph->target || !graph->weight)
        return false;

    for (size_t i = 0; i < edges; i++) {
        graph->first[list[i].u]++;
        graph->first[list[i].v]++;
    }
    for (int32_t v = 1; v <= graph->vertices; v++)
        graph->first[v] += graph->first[v - 1];

    graph->unit_weights = true;
    for (size_t i = edges; i-- > 0;) {
        Edge e = list[i];
        size_t forward = --graph->first[e.u];
        graph->target[forward] = e.v;
        graph->weight[forward] = e.weight;
        size_t backward = --graph->first[e.v];
        graph->target[backward] = e.u;
        graph->weight[backward] = e.weight;
        if (e.weight != 1)
            graph->unit_weights = false;
    }
    return true;
}

bool graph_read(FILE *in, Graph *graph, Query *query, char *error, size_t error_size)
{
    Reader reader = {.in = in, .error = error, .error_size = error_size};
    *graph = (Graph){0};
    Edge *list = NULL;
    size_t edges = 0;
    bool ok = read_header(&reader, &graph->vertices, &edges, query);

    if (ok) {
        list = malloc((edges > 0 ? edges : 1) * sizeof *list);
        if (!list)
            ok = fail(&reader, "out of memory");
    }
    if (ok)
        ok = read_edges(&reader, list, edges, graph->vertices);
    if (ok && !build(graph, list, edges))
        ok = fail(&reader, "out of memory");

    free(list);
    free(reader.line);
    if (!ok)
        graph_free(graph);
    return ok;
}

void graph_free(Graph *graph)
{
    free(graph->first);
    free(graph->target);
    free(graph->weight);
    *graph = (Graph){0};
}
