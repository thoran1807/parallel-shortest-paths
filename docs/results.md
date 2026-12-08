# Benchmark results

Produced by `make bench`. Times cover the solver only, not reading the input.
Each number is the median of 5 runs, averaged over 3 graphs of the same shape.

Machine: Intel(R) Core(TM) Ultra 7 155H, 22 hardware threads, Linux under WSL2, cc (Ubuntu 14.2.0-4ubuntu2~24.04.1) 14.2.0.

## Threads against the best single-threaded algorithm

![Solve time against thread count](threads.svg)

### Random graph, weighted

V = 1,000,000, E = 4,000,000, weights 1 to 100. Dijkstra: **1413 ms**. Bellman-Ford needed 16 rounds on one thread.

| Threads | 1 | 2 | 4 | 8 | 12 | 16 | 22 |
|---|---|---|---|---|---|---|---|
| Time (ms) | 980 | 422 | 186 | 138 | 110 | 113 | 112 |
| Speedup over 1 thread | 1.0× | 2.3× | 5.3× | 7.1× | 8.9× | 8.7× | 8.8× |
| Speedup over Dijkstra | 1.4× | 3.4× | 7.6× | 10.2× | 12.9× | 12.5× | 12.6× |

### Random graph, unit weights

V = 1,000,000, E = 4,000,000. BFS: **345 ms**. Bellman-Ford needed 7 rounds on one thread.

| Threads | 1 | 2 | 4 | 8 | 12 | 16 | 22 |
|---|---|---|---|---|---|---|---|
| Time (ms) | 435 | 188 | 73 | 71 | 62 | 63 | 58 |
| Speedup over 1 thread | 1.0× | 2.3× | 6.0× | 6.1× | 7.1× | 6.9× | 7.5× |
| Speedup over BFS | 0.8× | 1.8× | 4.7× | 4.8× | 5.6× | 5.5× | 6.0× |

### Grid, weighted

500 × 500 grid, weights 1 to 100. Dijkstra: **41 ms**. Bellman-Ford needed 96 rounds on one thread.

| Threads | 1 | 2 | 4 | 8 | 12 | 16 | 22 |
|---|---|---|---|---|---|---|---|
| Time (ms) | 142 | 70 | 57 | 74 | 74 | 85 | 99 |
| Speedup over 1 thread | 1.0× | 2.0× | 2.5× | 1.9× | 1.9× | 1.7× | 1.4× |
| Speedup over Dijkstra | 0.3× | 0.6× | 0.7× | 0.6× | 0.5× | 0.5× | 0.4× |

## Worst case: does O(V·E) show up?

On a chain searched from the end opposite to the sweep direction, each round
settles one more vertex, so the algorithm needs all V rounds.

![Worst-case solve time against V](worst-case.svg)

| V | E | Rounds | Time (ms) | Time / (V·E) (ns) |
|---|---|---|---|---|
| 2,000 | 1,999 | 2,000 | 11.6 | 2.91 |
| 4,000 | 3,999 | 4,000 | 45.9 | 2.87 |
| 8,000 | 7,999 | 8,000 | 180.6 | 2.82 |
| 16,000 | 15,999 | 16,000 | 831.2 | 3.25 |
| 32,000 | 31,999 | 32,000 | 3231.9 | 3.16 |

Least-squares fit of `time = k·V·E`: **k = 3.16 ns**.
