"""Use one Step 1 tile to process arbitrary nonempty rectangular inputs."""

from math import isfinite

from gim import N, Tile


def _validate_vector(v, name, length=None):
    if not isinstance(v, (list, tuple)) or not v:
        raise ValueError(f"{name} must be a nonempty vector")
    if length is not None and len(v) != length:
        raise ValueError(f"{name} must have length {length}, got {len(v)}")
    if any(type(a) not in (float, int) or not isfinite(a) for a in v):
        raise ValueError(f"{name} must contain finite real numbers")


def _shape(W):
    if not isinstance(W, (list, tuple)) or not W:
        raise ValueError("W must be a nonempty matrix")
    width = None
    for i, row in enumerate(W):
        _validate_vector(row, f"W row {i}", width)
        width = len(row)
    return len(W), width


def blocks(m, n):
    """Yield the origin and valid size of each tile in row-major order."""
    for r in range(0, m, N):
        for c in range(0, n, N):
            yield r, c, min(N, m - r), min(N, n - c)


def _segment(v, start):
    part = list(v[start:start + N])
    return part + [0.0] * (N - len(part))


def _matrix_block(W, r, c, height):
    block = [_segment(W[i], c) for i in range(r, r + height)]
    return block + [[0.0] * N for _ in range(N - height)]


class TiledGIM:
    """Run one full kernel per call. Slot 1 holds weights and slot 2 holds G."""

    def __init__(self, depth=16, record=False):
        if type(depth) is not int or depth < 3:
            raise ValueError("Use at least three slots for zero, W1 and W2")
        self.tile = Tile(depth)
        self.record = record
        self.trace = []

    def mmpy(self, W, x):
        """Accumulate contributions from different column blocks into y."""
        return self._multiply(W, x, transpose=False)

    def mmpyt(self, W, delta):
        """Accumulate contributions from different row blocks into g."""
        return self._multiply(W, delta, transpose=True)

    def _multiply(self, W, v, transpose):
        self.trace = []
        m, n = _shape(W)
        _validate_vector(v, "delta" if transpose else "x", m if transpose else n)
        result = [0.0] * (n if transpose else m)
        tile = self.tile
        for r, c, h, w in blocks(m, n):
            # The same W block is loaded in its original orientation in both passes.
            block = _matrix_block(W, r, c, h)
            tile.mld(1, block)
            if transpose:
                source = _segment(v, r)
                tile.vld("LV", 1, source)
                tile.mmpyt(1, 1, 1)
                partial = tile.vst("BV", 1)
                start, valid = c, w
            else:
                source = _segment(v, c)
                tile.vld("TV", 1, source)
                tile.mmpy(1, 1, 1)
                partial = tile.vst("RV", 1)
                start, valid = r, h

            # The host keeps inter-tile sums. The tile resets its local sums.
            if self.record:
                before = result[start:start + valid]
            for k in range(valid):
                result[start + k] += partial[k]
            if self.record:
                self.trace.append(dict(origin=[r, c], shape=[h, w], block=block,
                                       source=source, partial=partial[:valid],
                                       start=start, before=before,
                                       after=result[start:start + valid]))
        return result

    def outprod(self, x, delta):
        """Place each valid delta-by-x block directly into its own region of G."""
        self.trace = []
        _validate_vector(x, "x")
        _validate_vector(delta, "delta")
        m, n = len(delta), len(x)
        result = [[0.0] * n for _ in range(m)]
        tile = self.tile
        for r, c, h, w in blocks(m, n):
            top = _segment(x, c)
            left = _segment(delta, r)
            tile.vld("TV", 1, top)
            tile.vld("LV", 1, left)
            tile.outprod(2, 1, 1)
            padded = tile.mst(2)
            for i in range(h):
                result[r + i][c:c + w] = padded[i][:w]
            if self.record:
                self.trace.append(dict(origin=[r, c], shape=[h, w], top=top,
                                       left=left, block=padded))
        return result
