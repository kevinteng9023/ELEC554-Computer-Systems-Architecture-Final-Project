"""Correctness tests for the Step 2 schedule on a single 3 by 3 tile."""

import copy
import random
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

from demo_tiled import evaluate
from gim_tiled import TiledGIM
from reference import check
from tiled_view import write_trace


W = [[1, 2, 3, 4, 5], [4, 5, 6, -2, 1],
     [7, 8, 10, 1, -3], [-1, 2, 0, 3, 4]]
X = [1, 2, -1, 3, -1]
D = [2, -1, 1, 3]


class TestTiled(unittest.TestCase):
    def test_known_rectangular_case(self):
        actual, traces = evaluate(W, X, D)
        check(actual, ([9, 1, 19, 8], [2, 13, 10, 20, 18],
                       [[2, 4, -2, 6, -2], [-1, -2, 1, -3, 1],
                        [1, 2, -1, 3, -1], [3, 6, -3, 9, -3]]), "4 by 5")
        for events in traces:
            self.assertEqual([e["origin"] for e in events],
                             [[0, 0], [0, 3], [3, 0], [3, 3]])
            self.assertEqual([e["shape"] for e in events],
                             [[3, 3], [3, 2], [1, 3], [1, 2]])

    def test_preserves_step1_results(self):
        inputs = [row[:3] for row in W[:3]], X[:3], D[:3]
        (y, g, G), traces = evaluate(*inputs)
        self.assertEqual([len(t) for t in traces], [1, 1, 1])
        self.assertEqual(y, [2, 8, 13])
        self.assertEqual(g, [5, 7, 10])
        self.assertEqual(G, [[2, 4, -2], [-1, -2, 1], [1, 2, -1]])

    def test_partial_sums_and_padding(self):
        _, (forward, backward, outer) = evaluate(W, X, D)
        self.assertEqual(forward[1]["before"], [2, 8, 13])
        self.assertEqual(forward[1]["partial"], [7, -7, 6])
        self.assertEqual(backward[2]["before"], [5, 7, 10])
        self.assertEqual(backward[2]["partial"], [-3, 6, 0])
        self.assertEqual(forward[3]["block"], [[3, 4, 0], [0]*3, [0]*3])
        self.assertEqual(forward[3]["source"], [3, -1, 0])
        self.assertEqual(backward[3]["source"], [3, 0, 0])
        self.assertEqual(outer[3]["block"], [[9, -3, 0], [0]*3, [0]*3])

    def test_identity_spanning_exact_tiles(self):
        eye = [[int(i == j) for j in range(6)] for i in range(6)]
        x = [1, 3, -4, 1, 5, -9]
        actual, traces = evaluate(eye, x, x[::-1])
        self.assertEqual(actual[:2], (x, x[::-1]))
        self.assertTrue(all(e["shape"] == [3, 3] for e in traces[0]))

    def test_thin_and_singleton(self):
        for m, n in [(1, 1), (1, 10), (11, 1), (2, 2), (2, 7), (8, 2)]:
            with self.subTest(shape=(m, n)):
                evaluate([[i - j + 3 for j in range(n)] for i in range(m)],
                         [-1] * n, [2] * m)

    def test_reuse_and_overwrite(self):
        model = TiledGIM(depth=3)
        tile = model.tile
        original = copy.deepcopy((W, X, D))
        model.mmpy(W, X)
        model.mmpyt(W, D)
        weights = tile.mst(1)
        model.outprod(X, D)
        self.assertEqual(weights, tile.mst(1))
        self.assertEqual((W, X, D), original)
        self.assertEqual(model.mmpy(W, [0] * 5), [0] * 4)
        self.assertEqual(model.mmpyt(W, [0] * 4), [0] * 5)
        self.assertEqual(model.outprod(X, [0] * 4), [[0] * 5 for _ in range(4)])
        self.assertEqual(model.mmpy([[2]], [-3]), [-6])
        self.assertIs(tile, model.tile)
        self.assertEqual(model.trace, [])

    def test_non_symmetric_same_vector(self):
        square = [row[:4] for row in W]
        (y, g, _), _ = evaluate(square, D, D)
        self.assertNotEqual(y, g)

    def test_multiple_reduction_blocks(self):
        (y, g, G), traces = evaluate([[1] * 10 for _ in range(7)], [2] * 10, [-3] * 7)
        self.assertEqual(y, [20] * 7)
        self.assertEqual(g, [-21] * 10)
        self.assertEqual(G, [[-6] * 10 for _ in range(7)])
        self.assertEqual([len(t) for t in traces], [12, 12, 12])

    def test_seeded_rectangles(self):
        rng = random.Random(554)
        for m in range(1, 11):
            for n in range(1, 11):
                with self.subTest(shape=(m, n)):
                    W0 = [[rng.uniform(-4, 4) for _ in range(n)] for _ in range(m)]
                    x = [rng.uniform(-2, 2) for _ in range(n)]
                    delta = [rng.uniform(-3, 3) for _ in range(m)]
                    evaluate(W0, x, delta)

    def test_reject_invalid_input(self):
        t = TiledGIM()
        for func, args in [
            (t.mmpy, ([], X)), (t.mmpy, ([[]], X)),
            (t.mmpy, ([[1], [1, 2]], [1])), (t.mmpy, (W, D)),
            (t.mmpyt, (W, X)), (t.mmpyt, ([[float("inf")]], [3])),
            (t.outprod, ([], D)), (t.outprod, (X, [float("nan")])),
            (t.outprod, (X, [True])), (TiledGIM, (2,))]:
            with self.subTest(args=args), self.assertRaises(ValueError):
                func(*args)

    def test_walkthrough_matches_results(self):
        out, events = evaluate(W, X, D)
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "view.html"
            write_trace(path, W, X, D, out, events)
            page = path.read_text(encoding="utf-8")
        self.assertEqual(page.count("<details"), 12)
        self.assertIn("y[0:3] becomes [9, 1, 19]", page)
        self.assertIn("g[0:3] becomes [2, 13, 10]", page)
        self.assertEqual(page.count('class="pad"'), 48)


if __name__ == "__main__":
    unittest.main()
