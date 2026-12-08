# parallel-shortest-paths

[![CI](https://github.com/thoran1807/parallel-shortest-paths/actions/workflows/ci.yml/badge.svg)](https://github.com/thoran1807/parallel-shortest-paths/actions/workflows/ci.yml)

Single-source shortest paths in C: a multithreaded Bellman-Ford, measured against the
best single-threaded algorithm for the same graph, including the cases where it loses.

![Solve time against thread count on three kinds of graph](docs/threads.svg)

| Graph (best thread count) | Parallel | Best single-threaded |
|---|---:|---:|
| Random, 1M vertices, 4M edges, weighted | **110 ms** | 1413 ms (Dijkstra) |
| Random, 1M vertices, 4M edges, unit weights | **58 ms** | 345 ms (BFS) |
| 500 × 500 grid, weighted | 57 ms | **41 ms** (Dijkstra) |

Intel Core Ultra 7 155H under WSL2, solve time only. Full tables:
[docs/results.md](docs/results.md).

## How it works

- **One writer per vertex, no locks.** Each thread owns a block of vertices and only
  ever writes those. Neighbours owned by others are read with relaxed atomics.
- **Updates in place.** A distance found early in a sweep is used later in the same
  sweep. On the grid this cut the rounds needed from 1,043 to 94.
- **Stops when nothing changes**, not after V − 1 rounds: 7 rounds on the random
  graph above.
- **Balanced by work.** Blocks hold equal numbers of vertices plus edges, so a vertex
  with many neighbours does not overload one thread.
- **Degrades instead of failing.** If the system refuses to create all the threads, it
  runs with the ones it got.

The reasoning, the alternatives measured and rejected, and why the grid goes the other
way: [docs/DESIGN.md](docs/DESIGN.md).

## Build and run

Linux, a C17 compiler and `make`.

```sh
make
./sssp < graph.txt
```

The input is `V E SOURCE THREADS` followed by `E` lines of `U V [WEIGHT]`. Edges are
undirected, vertices are numbered from 0, and a missing weight is 1. The output is the
distance to every vertex, `-1` for unreachable ones.

```
$ printf '4 3 0 2\n0 1 5\n1 2 1\n0 2 9\n' | ./sssp
0 5 6 -1
```

| Option | Effect |
|---|---|
| `--sequential` | Use the single-threaded solver (BFS for unit weights, else Dijkstra) |
| `--threads N` | Override the thread count in the input |
| `--repeat N` | Solve `N` times and report the median time |
| `--stats` | Print threads, rounds and solve time to stderr |

Bad input is rejected with the line number, never guessed at.

## Test

```sh
make test                             # against a reference solver on hundreds of graphs
make test SANITIZE=address,undefined
make test SANITIZE=thread             # see note below
make bench                            # regenerate the tables and plots (needs matplotlib)
```

ThreadSanitizer cannot start under some kernels' address randomisation. Run
`setarch $(uname -m) -R make test SANITIZE=thread` if it reports
`unexpected memory mapping`. Run `make clean` when switching sanitizers.

## License

[MIT](LICENSE)
