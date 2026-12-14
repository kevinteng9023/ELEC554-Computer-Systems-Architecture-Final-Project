"""Regression checks for the single-tile starter. Run with python3 -m unittest -v."""

import random
import unittest

from demo import run
from gim import Tile
from reference import check


W = [[1, 2, 3], [4, 5, 6], [7, 8, 10]]
X = [1, 2, -1]
D = [2, -1, 1]
ZERO = [[0, 0, 0] for _ in range(3)]


class TestGIM(unittest.TestCase):
    def test_hand_calculation(self):
        actual, traces = run(W, X, D)
        check(actual, ([2, 8, 13], [5, 7, 10],
                       [[2, 4, -2], [-1, -2, 1], [1, 2, -1]]), "worked example")
        self.assertEqual([stage[0][-1] for stage in traces[0]], [1, 5, 2])
        self.assertEqual([stage[0][-1] for stage in traces[1]], [2, -2, 5])

    def test_zero(self):
        actual, _ = run(ZERO, [0, 0, 0], D)
        check(actual, ([0] * 3, [0] * 3, ZERO), "zero")

    def test_identity(self):
        actual, _ = run([[1, 0, 0], [0, 1, 0], [0, 0, 1]], X, D)
        self.assertEqual(actual[:2], (X, D))

    def test_transpose_using_same_vector(self):
        actual, _ = run(W, X, X)
        self.assertEqual(actual[0], [2, 8, 13])
        self.assertEqual(actual[1], [2, 4, 5])

    def test_negative_values(self):
        actual, _ = run([[-i for i in r] for r in W], X, D)
        self.assertEqual(actual[:2], ([-2, -8, -13], [-5, -7, -10]))

    def test_seeded_random(self):
        rng = random.Random(554)
        for k in range(100):
            with self.subTest(case=k):
                row = lambda: [rng.uniform(-4, 4) for _ in range(3)]
                run([row() for _ in range(3)], row(), row())

    def test_register_io_and_copy(self):
        t = Tile(depth=3)
        t.mld(2, W)
        t.mst(2)[0][0] = 999
        self.assertEqual(t.mst(2), W)
        self.assertEqual(t.mst(1), ZERO)
        for side in ("TV", "LV", "BV", "RV"):
            t.vld(side, 2, X)
            self.assertEqual(t.vst(side, 2), X)
            self.assertEqual(t.vst(side, 0), [0] * 3)
        self.assertEqual(t.mst(0), ZERO)

    def test_overwrite_clears_partial_sums(self):
        t = Tile()
        t.mld(1, W)
        for values in (X, [0, 0, 0]):
            t.vld("TV", 1, values)
            t.vld("LV", 1, values)
            t.mmpy(1, 1, 1)
            t.mmpyt(1, 1, 1)
            t.outprod(2, 1, 1)
        self.assertEqual(t.vst("RV", 1), [0] * 3)
        self.assertEqual(t.vst("BV", 1), [0] * 3)
        self.assertEqual(t.mst(2), ZERO)
        self.assertEqual(t.mst(1), W)

    def test_invalid_operands(self):
        t = Tile()
        for call in (lambda: t.mld(0, W), lambda: t.vld("TV", 0, X),
                     lambda: t.vld("TV", 2, [1, 2]), lambda: t.vst("X", 0),
                     lambda: t.mld(1, [[2], [3], [4]]), lambda: t.mst(-1),
                     lambda: t.vld("LV", 2, [1, 2, float("nan")]),
                     lambda: t.mmpy(0, 1, 1), lambda: t.mmpyt(1, 16, 1)):
            with self.assertRaises(ValueError):
                call()


if __name__ == "__main__":
    unittest.main()
