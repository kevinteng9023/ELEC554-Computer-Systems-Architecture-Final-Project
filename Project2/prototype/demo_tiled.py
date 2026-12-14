"""Compare the Step 2 tile schedule with an independent matrix reference."""

import argparse
import json
from pathlib import Path

from gim import N
from gim_tiled import TiledGIM
from reference import check, reference
from tiled_view import write_trace


HERE = Path(__file__).resolve().parent


def evaluate(W, x, delta):
    engine = TiledGIM(record=True)
    y = engine.mmpy(W, x)
    forward = engine.trace
    g = engine.mmpyt(W, delta)
    backward = engine.trace
    G = engine.outprod(x, delta)
    gradient = engine.trace
    outputs = y, g, G
    traces = forward, backward, gradient
    m, n = len(W), len(W[0])
    expected_blocks = ((m + N - 1) // N) * ((n + N - 1) // N)
    for name, got, want, trace in zip(
            ("mmpy", "mmpyt", "outprod"), outputs, reference(W, x, delta), traces):
        check(got, want, name)
        if len(trace) != expected_blocks:
            raise AssertionError(f"{name} used an unexpected number of blocks")
    return outputs, traces


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("example", type=Path, nargs="?", default=HERE / "example_tiled.json",
                        help="JSON with W[m,n], x[n] and delta[m]")
    parser.add_argument("--out", type=Path, default=HERE / "tiled_trace.html",
                        help="Output HTML trace path")
    args = parser.parse_args()
    try:
        if args.out.suffix.lower() != ".html" or args.out.resolve() == args.example.resolve():
            raise ValueError("Choose a separate .html output file")
        inputs = json.loads(args.example.read_text(encoding="utf-8"))
        if not isinstance(inputs, dict):
            raise ValueError("Expected a JSON object with W, x and delta")
        W, x, delta = inputs["W"], inputs["x"], inputs["delta"]
        outputs, traces = evaluate(W, x, delta)
        y, g, G = outputs
        print(f"GIM | {len(W)} x {len(x)} matrix on one {N} x {N} PE array")
        print(f"Blocks per kernel: {len(traces[0])}")
        for label, events in zip(("y", "g"), traces[:2]):
            print(f"Contributions to {label}[0]:",
                  [e["partial"][0] for e in events if e["start"] == 0])
        print("PASS mmpy    y =", y)
        print("PASS mmpyt   g =", g)
        print(f"PASS outprod G = {len(G)} x {len(G[0])}, all entries checked")
        write_trace(args.out, W, x, delta, outputs, traces)
        print("Saved", args.out.name)
        print("PASS: 3/3 tiled kernels")
    except (OSError, KeyError, ValueError, OverflowError, AssertionError) as error:
        parser.exit(1, f"FAIL: {error}\n")


if __name__ == "__main__":
    main()
