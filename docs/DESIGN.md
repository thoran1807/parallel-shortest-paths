# Design

## Layout

| File | Job |
|---|---|
| `src/graph.c` | Parse and validate the input; build the adjacency arrays |
| `src/sequential.c` | Breadth-first search and Dijkstra, the baselines |
| `src/parallel.c` | The parallel solver |
| `src/main.c` | Options, timing, output |

The graph is stored in compressed sparse row form: one array of neighbours, one of
weights, and for each vertex the offset where its neighbours start. A sweep over a block
of vertices therefore reads memory front to back.

## The parallel solver

Bellman-Ford repeats one step until nothing improves: every vertex takes the cheapest
route offered by its neighbours.

```
each thread, for its own vertices:
    best = dist[v]
    for each neighbour u:  best = min(best, dist[u] + weight)
    if best < dist[v]:     dist[v] = best, note that something changed
```

### Why there is no lock

The loop *pulls*: a thread reads its neighbours' distances and writes only its own
vertices. Every `dist[v]` has exactly one writer, so two threads can never overwrite
each other. The other direction, *pushing* a thread's distance into its neighbours,
would let any thread write any vertex and need a lock or compare-and-swap per update.

Reads still overlap with writes, so the distances are C11 atomics with relaxed ordering.
On x86-64 a relaxed load or store is an ordinary move instruction.

### Why stale reads are harmless

Distances only ever decrease, and every value stored is the length of a real path. A
thread that reads an old value sees a path that is longer than the best one, never one
that does not exist. The improvement reaches it in a later round.

### When it is finished

A thread sets a shared flag if it changed anything. At the end of a round all threads
meet at a barrier, one of them reads and clears the flag, and a second barrier releases
everyone with the decision.

If a round changed nothing, then no value was written during it, so every vertex was
compared with its neighbours' final values and none could improve: the distances are
correct. Weights are non-negative, so there are no negative cycles and such a round
always comes.

The barriers also order memory: everything written in one round is visible to every
thread in the next.

### Dividing the work

Each thread gets a contiguous block holding about the same number of vertices plus
edges. Splitting by vertex count alone would hand one thread most of the work on a graph
where a few vertices have most of the edges.

### Starting threads

A barrier must be told how many threads will meet at it, and a thread that fails to
start would leave the others waiting forever. So workers first wait on a mutex held by
the caller, which creates the threads, counts the ones that started, divides the work
among them, creates the barrier for that number, and only then lets them go.

## Alternatives measured

Median solve time in milliseconds, same machine, from a throwaway prototype.

| Variant | Random, unit (400k) | Random, weighted (1M) | Grid, weighted (250k) |
|---|---|---|---|
| Two arrays (old and new), 4 threads | 36 | 260 | 405 |
| In place, fixed blocks, 4 threads | 30 | 195 | **49** |
| In place, blocks handed out on demand, 4 threads | 31 | 169 | 142 |
| In place, fixed blocks, 16 threads | 27 | 108 | 70 |
| In place, blocks handed out on demand, 16 threads | **21** | **96** | 207 |

- **Two arrays** read only the previous round's values. That is the textbook form, but
  news travels one edge per round: 1,043 rounds on the grid against 94 in place.
- **Handing out small blocks on demand** balances the load better on a processor with
  fast and slow cores, and wins by up to about 20% on random graphs. On the grid it breaks
  the front-to-back order that lets one sweep carry a distance a long way, tripling the
  rounds. The fixed split was chosen because its worst case is much better.

An earlier version of this program took a mutex (one of 1,024, chosen by vertex) around
every relaxation. On the same 400k-vertex graph it needed about 105 ms with 16 threads;
the present version needs about 35 ms.

## Reading the results

**Random graphs favour the parallel solver.** They have short paths between any two
vertices, so a handful of rounds is enough (7 to 16), and each round is a straight run
through memory that splits evenly. Dijkstra and BFS visit vertices in an order that
jumps all over memory.

**Grids favour Dijkstra.** The shortest path to the far corner has hundreds of edges, so
Bellman-Ford needs many rounds, each touching every vertex although few of them change.
More threads make each round shorter but the barriers more expensive, and past four
threads the barriers win.

**The worst case is real.** On a chain searched against the sweep order every round
settles one vertex, and the time follows `k·V·E` closely
([plot](results.md#worst-case-does-ove-show-up)). On random graphs the same code is
nowhere near that bound, because the number of rounds is governed by the length of the
shortest paths, not by V.

**Speedups are approximate.** On this machine one thread took anywhere from 0.61 s to
1.13 s on the same weighted graph depending on which CPU it was pinned to, and WSL2
gives no control over which physical core that is. Some speedups above the thread count
appear in the tables. The round count barely changes with the thread count (16 to 18),
so they do not come from doing less work; differences between cores and the larger total
cache of several cores are the likely causes, but they were not isolated.

## Input handling

Every number is parsed with overflow detection and checked against its range, and the
file must contain exactly the declared number of edges. Distances are 64-bit, so paths
made of the largest allowed weights cannot overflow.

## Limits

- Weights must be non-negative. In an undirected graph a negative edge is already a
  negative cycle.
- Up to 2^28 vertices, 2^29 edges and 1,024 threads.
- The whole graph is held in memory, and reading it is single-threaded. On large inputs
  parsing takes longer than solving.

## What would come next

For grid-like graphs, only revisiting vertices whose neighbours changed would remove
most of the wasted work in each round, at the cost of a shared work list. Delta-stepping
goes further by processing vertices roughly in distance order.
