"""Run the three linear GIM operations and save a self-contained trace."""

import json
import sys
from pathlib import Path

from gim import Tile
from reference import check, reference

HERE = Path(__file__).resolve().parent


def run(W, x, delta):
    tile = Tile()
    tile.mld(1, W)
    tile.vld("TV", 1, x)
    tile.vld("LV", 1, delta)
    expected = reference(W, x, delta)
    traces = []

    tile.mmpy(1, 1, 1)        # RV1 = W1 @ TV1
    y = tile.vst("RV", 1)
    traces.append(tile.trace)

    tile.mmpyt(1, 1, 1)       # BV1 = transpose(W1) @ LV1
    g = tile.vst("BV", 1)
    traces.append(tile.trace)

    tile.outprod(2, 1, 1)     # W2 = LV1 @ transpose(TV1), preserving W1
    gradient = tile.mst(2)
    traces.append(tile.trace)

    actual = y, g, gradient
    check(actual, expected, "linear kernels")
    check(tile.mst(1), W, "original weights")
    return actual, traces


def main():
    example = json.loads((HERE / "example.json").read_text(encoding="utf-8"))
    W, x, delta = example["W"], example["x"], example["delta"]
    (y, g, gradient), traces = run(W, x, delta)
    print("GIM | 3 x 3 linear dataflow")
    print("PASS mmpy   RV1 =", y)
    print("PASS mmpyt  BV1 =", g)
    print("PASS outprod W2 =", gradient)
    print("PASS original W1 preserved")
    print("Row 0 partial sums:", [stage[0][-1] for stage in traces[0]])
    data = dict(W=W, x=x, delta=delta, traces=traces)
    template = (HERE / "viewer.template").read_text(encoding="utf-8")
    page = template.replace("__RECORDS__", json.dumps(data, allow_nan=False))
    (HERE / "trace.html").write_text(page, encoding="utf-8")
    print("Saved trace.html")
    print("PASS: 3/3 linear kernels")


if __name__ == "__main__":
    try:
        main()
    except (KeyError, ValueError, OverflowError, AssertionError, OSError) as error:
        sys.exit(f"FAIL: {error}")
