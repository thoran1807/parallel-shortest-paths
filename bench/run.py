"""Measures solve time (input parsing excluded) and writes docs/results.md.

Every parallel run is also checked against the sequential answer.
"""

import hashlib
import os
import platform
import random
import re
import statistics
import subprocess
import tempfile
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.ticker import NullFormatter, NullLocator  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
BINARY = ROOT / "sssp"
DOCS = ROOT / "docs"

BLUE, ORANGE, INK, MUTED, GRID = "#257de0", "#f47230", "#191919", "#666666", "#e6e6e6"
THREADS = [t for t in (1, 2, 4, 8, 12, 16, 22) if t <= (os.cpu_count() or 1)]
GRAPHS_PER_SHAPE = 3
REPEAT = 5


def write_graph(path, vertices, edges, source=0):
    with open(path, "w") as out:
        out.write(f"{vertices} {len(edges)} {source} 1\n")
        out.writelines(" ".join(map(str, edge)) + "\n" for edge in edges)


def random_connected(rng, vertices, count, weighted):
    weight = (lambda: (rng.randint(1, 100),)) if weighted else (lambda: ())
    edges = [(v, rng.randrange(v), *weight()) for v in range(1, vertices)]
    edges += [(rng.randrange(vertices), rng.randrange(vertices), *weight())
              for _ in range(count - len(edges))]
    return edges


def grid(rng, side):
    edges = []
    for row in range(side):
        for column in range(side):
            v = row * side + column
            if column + 1 < side:
                edges.append((v, v + 1, rng.randint(1, 100)))
            if row + 1 < side:
                edges.append((v, v + side, rng.randint(1, 100)))
    return edges


def solve(path, *options):
    with open(path, "rb") as graph:
        done = subprocess.run([BINARY, "--stats", "--repeat", str(REPEAT), *options],
                              stdin=graph, capture_output=True, check=True)
    stats = re.match(rb"threads=\d+ rounds=(\d+) solve_ms=([\d.]+)", done.stderr)
    return float(stats[2]), int(stats[1]), hashlib.sha256(done.stdout).digest()


def measure_shape(directory, build):
    sequential, parallel, rounds = [], {t: [] for t in THREADS}, []
    for seed in range(GRAPHS_PER_SHAPE):
        path = directory / "graph.txt"
        write_graph(path, *build(random.Random(seed)))
        took, _, expected = solve(path, "--sequential")
        sequential.append(took)
        for t in THREADS:
            took, count, answer = solve(path, "--threads", str(t))
            if answer != expected:
                raise SystemExit(f"wrong distances with {t} threads")
            parallel[t].append(took)
            if t == 1:
                rounds.append(count)
        print(f"  graph {seed + 1}/{GRAPHS_PER_SHAPE} done", flush=True)
    return (statistics.mean(sequential),
            {t: statistics.mean(v) for t, v in parallel.items()},
            statistics.mean(rounds))


def measure_worst_case(directory):
    rows = []
    for vertices in (2000, 4000, 8000, 16000, 32000):
        path = directory / "chain.txt"
        # Searching from the far end makes each sweep advance a single vertex.
        write_graph(path, vertices, [(v, v + 1) for v in range(vertices - 1)], vertices - 1)
        took, rounds, _ = solve(path, "--threads", "1")
        rows.append((vertices, vertices - 1, rounds, took))
    return rows


def style(axes):
    axes.grid(True, color=GRID, linewidth=0.8)
    axes.set_axisbelow(True)
    axes.spines[["top", "right"]].set_visible(False)
    axes.spines[["left", "bottom"]].set_color(MUTED)
    axes.tick_params(colors=MUTED, labelsize=9)


def save(figure, name):
    figure.savefig(DOCS / name, metadata={"Date": None}, bbox_inches="tight")
    plt.close(figure)


def plot_threads(results):
    figure, panels = plt.subplots(1, len(results), figsize=(11, 3.6), layout="constrained")
    for axes, (title, _, sequential_name, (sequential, parallel, _)) in zip(panels, results):
        style(axes)
        axes.plot(list(parallel), list(parallel.values()), color=BLUE, linewidth=2,
                  marker="o", markersize=5, label="parallel Bellman-Ford")
        axes.axhline(sequential, color=ORANGE, linewidth=2, linestyle="--",
                     label="best single-threaded")
        axes.annotate(f"{sequential_name} {sequential:.0f} ms", (THREADS[-1], sequential),
                      xytext=(0, 5), textcoords="offset points", ha="right",
                      color=INK, fontsize=9)
        axes.set_ylim(0, max(max(parallel.values()), sequential) * 1.15)
        axes.set_xticks([t for t in THREADS if t != 2])
        axes.set_title(title, color=INK, fontsize=10)
        axes.set_xlabel("threads", color=MUTED, fontsize=9)
    panels[0].set_ylabel("solve time (ms)", color=MUTED, fontsize=9)
    figure.legend(*panels[0].get_legend_handles_labels(), loc="lower center",
                  bbox_to_anchor=(0.5, 1.0), ncol=2, frameon=False, fontsize=9)
    save(figure, "threads.svg")


def plot_worst_case(rows, k):
    figure, axes = plt.subplots(figsize=(6.5, 4), layout="constrained")
    style(axes)
    sizes = [row[0] for row in rows]
    curve = [sizes[0] + i * (sizes[-1] - sizes[0]) / 200 for i in range(201)]
    axes.plot(curve, [k * v * (v - 1) for v in curve], color=ORANGE, linewidth=2,
              linestyle="--", label=f"k·V·E, k = {k * 1e6:.2f} ns")
    axes.plot(sizes, [row[3] for row in rows], color=BLUE, linestyle="none", marker="o",
              markersize=7, label="measured, 1 thread")
    axes.xaxis.set_minor_locator(NullLocator())
    axes.xaxis.set_minor_formatter(NullFormatter())
    axes.set_xlabel("vertices V (a chain, so E = V - 1)", color=MUTED, fontsize=9)
    axes.set_ylabel("solve time (ms)", color=MUTED, fontsize=9)
    axes.legend(frameon=False, fontsize=9)
    save(figure, "worst-case.svg")


def machine():
    model = "unknown CPU"
    for line in Path("/proc/cpuinfo").read_text().splitlines():
        if line.startswith("model name"):
            model = line.split(":", 1)[1].strip()
            break
    system = "Linux under WSL2" if "microsoft" in platform.release().lower() else "Linux"
    compiler = subprocess.run(["cc", "--version"], capture_output=True, text=True,
                              check=True).stdout.splitlines()[0]
    return f"{model}, {os.cpu_count()} hardware threads, {system}, {compiler}"


def report(results, rows, k):
    lines = [
        "# Benchmark results",
        "",
        "Produced by `make bench`. Times cover the solver only, not reading the input.",
        f"Each number is the median of {REPEAT} runs, averaged over {GRAPHS_PER_SHAPE} "
        "graphs of the same shape.",
        "",
        f"Machine: {machine()}.",
        "",
        "## Threads against the best single-threaded algorithm",
        "",
        "![Solve time against thread count](threads.svg)",
        "",
    ]
    for title, size, sequential_name, (sequential, parallel, rounds) in results:
        lines += [
            f"### {title}",
            "",
            f"{size}. {sequential_name}: **{sequential:.0f} ms**. "
            f"Bellman-Ford needed {rounds:.0f} rounds on one thread.",
            "",
            "| Threads | " + " | ".join(map(str, parallel)) + " |",
            "|---|" + "---|" * len(parallel),
            "| Time (ms) | " + " | ".join(f"{v:.0f}" for v in parallel.values()) + " |",
            "| Speedup over 1 thread | "
            + " | ".join(f"{parallel[1] / v:.1f}×" for v in parallel.values()) + " |",
            f"| Speedup over {sequential_name} | "
            + " | ".join(f"{sequential / v:.1f}×" for v in parallel.values()) + " |",
            "",
        ]
    lines += [
        "## Worst case: does O(V·E) show up?",
        "",
        "On a chain searched from the end opposite to the sweep direction, each round",
        "settles one more vertex, so the algorithm needs all V rounds.",
        "",
        "![Worst-case solve time against V](worst-case.svg)",
        "",
        "| V | E | Rounds | Time (ms) | Time / (V·E) (ns) |",
        "|---|---|---|---|---|",
    ]
    lines += [f"| {v:,} | {e:,} | {r:,} | {t:.1f} | {t * 1e6 / (v * e):.2f} |"
              for v, e, r, t in rows]
    lines += ["", f"Least-squares fit of `time = k·V·E`: **k = {k * 1e6:.2f} ns**.", ""]
    (DOCS / "results.md").write_text("\n".join(lines), encoding="utf-8", newline="\n")


def main():
    DOCS.mkdir(exist_ok=True)
    plt.rcParams.update({"svg.hashsalt": "sssp", "svg.fonttype": "none",
                         "figure.facecolor": "white", "savefig.facecolor": "white"})
    n, m, side = 1_000_000, 4_000_000, 500
    shapes = [
        ("Random graph, weighted", f"V = {n:,}, E = {m:,}, weights 1 to 100", "Dijkstra",
         lambda rng: (n, random_connected(rng, n, m, True))),
        ("Random graph, unit weights", f"V = {n:,}, E = {m:,}", "BFS",
         lambda rng: (n, random_connected(rng, n, m, False))),
        ("Grid, weighted", f"{side} × {side} grid, weights 1 to 100", "Dijkstra",
         lambda rng: (side * side, grid(rng, side))),
    ]
    with tempfile.TemporaryDirectory() as name:
        directory = Path(name)
        results = []
        for title, size, sequential_name, build in shapes:
            print(title, flush=True)
            results.append((title, size, sequential_name, measure_shape(directory, build)))
        rows = measure_worst_case(directory)

    k = (sum(t * v * e for v, e, _, t in rows)
         / sum((v * e) ** 2 for v, e, _, _ in rows))
    plot_threads(results)
    plot_worst_case(rows, k)
    report(results, rows, k)
    print((DOCS / "results.md").read_text(encoding="utf-8"))


if __name__ == "__main__":
    main()
