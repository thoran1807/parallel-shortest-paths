#include "sssp.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_REPEAT 1000

typedef struct {
    bool sequential;
    bool stats;
    int threads; /* 0: as given in the input */
    int repeat;
} Options;

static int usage(void)
{
    fprintf(stderr,
            "usage: sssp [--sequential] [--threads N] [--repeat N] [--stats] < graph\n"
            "\n"
            "Input:  \"V E SOURCE THREADS\", then E lines of \"U V [WEIGHT]\".\n"
            "Output: the distance from SOURCE to each vertex, -1 if unreachable.\n"
            "\n"
            "  --sequential  use the single-threaded solver\n"
            "  --threads N   override THREADS from the input\n"
            "  --repeat N    solve N times and report the median time\n"
            "  --stats       print threads, rounds and solve time to stderr\n");
    return 2;
}

static bool number(const char *text, int limit, int *out)
{
    if (!text)
        return false;
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || errno != 0 || value < 1 || value > limit)
        return false;
    *out = (int)value;
    return true;
}

static bool parse_options(char **argv, Options *options)
{
    *options = (Options){.repeat = 1};
    for (int i = 1; argv[i]; i++) {
        if (strcmp(argv[i], "--sequential") == 0)
            options->sequential = true;
        else if (strcmp(argv[i], "--stats") == 0)
            options->stats = true;
        else if (strcmp(argv[i], "--threads") == 0) {
            if (!number(argv[++i], MAX_THREADS, &options->threads))
                return false;
        } else if (strcmp(argv[i], "--repeat") == 0) {
            if (!number(argv[++i], MAX_REPEAT, &options->repeat))
                return false;
        } else
            return false;
    }
    return true;
}

static double milliseconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec * 1e3 + (double)now.tv_nsec / 1e6;
}

static int by_value(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static bool print_distances(const int64_t *dist, int32_t vertices)
{
    for (int32_t v = 0; v < vertices; v++)
        printf("%" PRId64 "%c", dist[v] == UNREACHED ? -1 : dist[v],
               v + 1 == vertices ? '\n' : ' ');
    return fflush(stdout) == 0 && !ferror(stdout);
}

static bool solve(const Graph *graph, const Query *query, const Options *options)
{
    double times[MAX_REPEAT];
    ParallelStats stats = {.threads = 1};
    int64_t *dist = malloc((size_t)graph->vertices * sizeof *dist);
    bool ok = dist != NULL;

    for (int i = 0; ok && i < options->repeat; i++) {
        double started = milliseconds();
        ok = options->sequential
                 ? solve_sequential(graph, query->source, dist)
                 : solve_parallel(graph, query->source, query->threads, dist, &stats);
        times[i] = milliseconds() - started;
    }

    if (!ok) {
        fprintf(stderr, "sssp: out of memory\n");
    } else {
        if (options->stats) {
            qsort(times, (size_t)options->repeat, sizeof *times, by_value);
            fprintf(stderr, "threads=%d rounds=%d solve_ms=%.3f\n", stats.threads,
                    stats.rounds, times[options->repeat / 2]);
        }
        ok = print_distances(dist, graph->vertices);
        if (!ok)
            fprintf(stderr, "sssp: cannot write the result\n");
    }

    free(dist);
    return ok;
}

int main(int argc, char **argv)
{
    (void)argc;
    Options options;
    if (!parse_options(argv, &options))
        return usage();

    Graph graph;
    Query query;
    char error[160];
    if (!graph_read(stdin, &graph, &query, error, sizeof error)) {
        fprintf(stderr, "sssp: %s\n", error);
        return 1;
    }
    if (options.threads > 0)
        query.threads = options.threads;

    bool ok = solve(&graph, &query, &options);
    graph_free(&graph);
    return ok ? 0 : 1;
}
