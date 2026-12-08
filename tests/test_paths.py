"""Runs the solver on many graphs and compares it with a reference written here."""

import heapq
import os
import random
import re
import resource
import subprocess
import unittest
from pathlib import Path

BINARY = Path(__file__).resolve().parent.parent / "sssp"


def run(text, *options, limit_memory=None):
    def restrict():
        resource.setrlimit(resource.RLIMIT_AS, (limit_memory, limit_memory))

    return subprocess.run([BINARY, *options], input=text, capture_output=True, text=True,
                          timeout=120, preexec_fn=restrict if limit_memory else None)


def encode(vertices, edges, source=0, threads=4):
    lines = [f"{vertices} {len(edges)} {source} {threads}"]
    lines += [" ".join(map(str, edge)) for edge in edges]
    return "\n".join(lines) + "\n"


def reference(vertices, edges, source):
    neighbours = [[] for _ in range(vertices)]
    for u, v, *weight in edges:
        w = weight[0] if weight else 1
        neighbours[u].append((v, w))
        neighbours[v].append((u, w))
    dist = [-1] * vertices
    queue = [(0, source)]
    while queue:
        distance, u = heapq.heappop(queue)
        if dist[u] >= 0:
            continue
        dist[u] = distance
        for v, w in neighbours[u]:
            if dist[v] < 0:
                heapq.heappush(queue, (distance + w, v))
    return dist


def random_graph(rng):
    vertices = rng.choice([1, 2, 3, rng.randint(4, 30), rng.randint(31, 200)])
    count = rng.randint(0, vertices * rng.choice([1, 2, 5]))
    weights = rng.choice([
        lambda: [],
        lambda: [rng.randint(1, 20)],
        lambda: [rng.choice([0, 0, 1, 7])],
        lambda: [rng.randint(2**31 - 100, 2**31 - 1)],
    ])
    edges = [(rng.randrange(vertices), rng.randrange(vertices), *weights())
             for _ in range(count)]
    return vertices, edges, rng.randrange(vertices)


class Correctness(unittest.TestCase):
    def check(self, vertices, edges, source=0, threads=(1, 2, 7), sequential=True):
        expected = " ".join(map(str, reference(vertices, edges, source))) + "\n"
        text = encode(vertices, edges, source)
        modes = [("--threads", str(t)) for t in threads]
        if sequential:
            modes.append(("--sequential",))
        for options in modes:
            done = run(text, *options)
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertEqual(done.stdout, expected, f"{options}\n{text[:600]}")

    def test_small_example(self):
        done = run("6 7 0 3\n0 1\n0 2\n1 3\n2 3\n3 4\n1 2\n4 5\n")
        self.assertEqual((done.returncode, done.stdout), (0, "0 1 1 2 3 4\n"))

    def test_weights_beat_hop_count(self):
        done = run("3 3 0 2\n0 2 10\n0 1 3\n1 2 4\n")
        self.assertEqual(done.stdout, "0 3 7\n")

    def test_random_graphs(self):
        rng = random.Random(7)
        for _ in range(250):
            self.check(*random_graph(rng), threads=(rng.choice([1, 2, 3, 5, 16, 64]),))

    def test_long_chain_against_the_sweep_direction(self):
        # The source is the last vertex, so each sweep advances a single step.
        vertices = 2000
        edges = [(v, v + 1) for v in range(vertices - 1)]
        self.check(vertices, edges, source=vertices - 1)

    def test_distances_beyond_32_bits(self):
        edges = [(v, v + 1, 2**31 - 1) for v in range(9)]
        self.check(10, edges)

    def test_large_shuffled_graph_with_many_threads(self):
        rng = random.Random(3)
        vertices = 20000
        label = list(range(vertices))
        rng.shuffle(label)
        edges = [(label[v], label[rng.randrange(v)], rng.randint(1, 50))
                 for v in range(1, vertices)]
        edges += [(rng.randrange(vertices), rng.randrange(vertices), rng.randint(1, 50))
                  for _ in range(vertices)]
        self.check(vertices, edges, threads=(1, 4, 8, 32))

    def test_stats_report_rounds(self):
        done = run(encode(4, [(0, 1), (1, 2), (2, 3)], source=3, threads=1), "--stats")
        # Three sweeps each advance one step; a fourth finds nothing to change.
        self.assertRegex(done.stderr, r"^threads=1 rounds=4 solve_ms=\d")

    def test_never_more_threads_than_vertices(self):
        done = run(encode(3, [(0, 1)], threads=500), "--stats")
        self.assertRegex(done.stderr, r"^threads=3 ")
        self.assertEqual(done.stdout, "0 1 -1\n")

    @unittest.skipIf(os.environ.get("SANITIZE"), "sanitizers need a huge address space")
    def test_carries_on_when_threads_cannot_be_created(self):
        vertices = 4000
        edges = [(v, v + 1) for v in range(vertices - 1)]
        done = run(encode(vertices, edges, threads=1024), "--stats",
                   limit_memory=256 * 1024 * 1024)
        self.assertEqual(done.returncode, 0, done.stderr)
        started = int(re.match(r"threads=(\d+)", done.stderr)[1])
        self.assertLess(started, 1024)
        self.assertEqual(done.stdout.split()[-1], str(vertices - 1))


class BadInput(unittest.TestCase):
    def rejected(self, text, message):
        done = run(text)
        self.assertEqual((done.returncode, done.stdout), (1, ""), repr(text))
        self.assertIn(message, done.stderr)

    def test_header(self):
        self.rejected("", "empty input")
        self.rejected("3 1 0\n0 1\n", "V E SOURCE THREADS")
        self.rejected("three 1 0 1\n", "V E SOURCE THREADS")
        self.rejected("0 0 0 1\n", "V must be")
        self.rejected("999999999999 0 0 1\n", "V must be")
        self.rejected("3 -2 0 1\n", "E must be")
        self.rejected("3 1 7 1\n0 1\n", "SOURCE must be")
        self.rejected("3 1 -1 1\n0 1\n", "SOURCE must be")
        self.rejected("3 1 0 0\n0 1\n", "THREADS must be")
        self.rejected("3 1 0 100000\n0 1\n", "THREADS must be")

    def test_edges(self):
        self.rejected("3 2 0 1\n0 1\n1 9\n", "line 3: vertex out of range")
        self.rejected("3 1 0 1\n-1 1\n", "vertex out of range")
        self.rejected("3 1 0 1\n0 1 -4\n", "WEIGHT must be")
        self.rejected("3 1 0 1\n0 1 3000000000\n", "WEIGHT must be")
        self.rejected("3 1 0 1\n0 1 99999999999999999999\n", "U V")
        self.rejected("3 1 0 1\n0\n", "U V")
        self.rejected("3 1 0 1\n0 1 2 3\n", "U V")
        self.rejected("3 1 0 1\n0 1x\n", "U V")
        self.rejected("3 2 0 1\n0 1\n", "after 1 of 2 edges")
        self.rejected("3 1 0 1\n0 1\n1 2\n", "more lines than")

    def test_blank_lines_and_windows_line_endings_are_accepted(self):
        done = run("\n2 1 0 1\r\n\r\n0 1\r\n\n")
        self.assertEqual((done.returncode, done.stdout), (0, "0 1\n"))

    def test_options(self):
        for options in (["--fast"], ["--threads"], ["--threads", "0"], ["--repeat", "x"]):
            done = run("1 0 0 1\n", *options)
            self.assertEqual(done.returncode, 2, options)
            self.assertIn("usage:", done.stderr)


if __name__ == "__main__":
    unittest.main()
