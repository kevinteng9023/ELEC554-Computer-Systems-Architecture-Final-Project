"""A functional 3 by 3 GIM tile. Each PE owns a scalar register file."""

from math import isfinite


N = 3


def vector(values):
    if not isinstance(values, (list, tuple)) or len(values) != N:
        raise ValueError("Expected a vector of length 3")
    if any(type(v) not in (int, float) or not isfinite(v) for v in values):
        raise ValueError("Use finite real numbers")
    return [float(v) for v in values]


class Tile:
    """One logical matrix slot spans nine W PEs. Each edge has three V PEs."""

    def __init__(self, depth=16):
        if type(depth) is not int or depth < 2:
            raise ValueError("Need slot 0 and at least one writable slot")
        self.depth = depth
        self.w = [[[0.0] * depth for _ in range(N)] for _ in range(N)]
        self.v = {side: [[0.0] * depth for _ in range(N)]
                  for side in ("TV", "RV", "LV", "BV")}
        self.trace = []

    def _slot(self, index, write=False):
        if type(index) is not int or not 0 <= index < self.depth:
            raise ValueError(f"Register index must be in [0, {self.depth - 1}]")
        if write and index == 0:
            raise ValueError("Slot 0 is reserved for zero")

    def mld(self, dst, matrix):
        """Copy a host matrix into the same slot in all W PEs."""
        self._slot(dst, write=True)
        if not isinstance(matrix, (list, tuple)) or len(matrix) != N:
            raise ValueError("Expected a 3 by 3 matrix")
        values = [vector(row) for row in matrix]
        for i in range(N):
            for j in range(N):
                self.w[i][j][dst] = values[i][j]

    def mst(self, src):
        self._slot(src)
        return [[pe[src] for pe in row] for row in self.w]

    def vld(self, side, dst, values):
        self._slot(dst, write=True)
        if side not in self.v:
            raise ValueError("Use TV, RV, LV or BV")
        for pe, value in zip(self.v[side], vector(values)):
            pe[dst] = value

    def vst(self, side, src):
        self._slot(src)
        if side not in self.v:
            raise ValueError("Use TV, RV, LV or BV")
        return [pe[src] for pe in self.v[side]]

    def mmpy(self, rv, w, tv):
        """Top inputs feed columns. A running sum travels right in each row."""
        self._slot(rv, write=True)
        self._slot(w)
        x = self.vst("TV", tv)
        total = [0.0] * N
        self.trace = []
        for j in range(N):
            stage = []
            for i in range(N):
                old = total[i]
                weight = self.w[i][j][w]
                total[i] = old + weight * x[j]
                stage.append([i, j, old, weight, x[j], total[i]])
            self.trace.append(stage)
        self.vld("RV", rv, total)

    def mmpyt(self, bv, w, lv):
        """Left inputs feed rows. A running sum travels down in each column."""
        self._slot(bv, write=True)
        self._slot(w)
        delta = self.vst("LV", lv)
        total = [0.0] * N
        self.trace = []
        for i in range(N):
            stage = []
            for j in range(N):
                old = total[j]
                weight = self.w[i][j][w]
                total[j] = old + weight * delta[i]
                stage.append([i, j, old, weight, delta[i], total[j]])
            self.trace.append(stage)
        self.vld("BV", bv, total)

    def outprod(self, dst, tv, lv):
        """Overwrite a separate matrix slot with delta[i] times x[j]."""
        self._slot(dst, write=True)
        x, delta = self.vst("TV", tv), self.vst("LV", lv)
        stage = []
        for i in range(N):
            for j in range(N):
                value = delta[i] * x[j]
                self.w[i][j][dst] = value
                stage.append([i, j, 0.0, delta[i], x[j], value])
        self.trace = [stage]
