# ELEC 554 GIM | Step 2

## Run a rectangular workload on one 3 x 3 array

Use Python 3.8 or newer. The standard library is sufficient.
The combined suite has 20 tests.

### Run in Ubuntu or WSL

From the release root, run

```bash
cd prototype
python3 demo_tiled.py
python3 -m unittest -v
```

Look for `PASS: 3/3 tiled kernels` and `Ran 20 tests` followed by `OK`.
Open `tiled_trace.html` in a browser. Each section contains four expandable
blocks. Dashed cells are zeros added at a boundary. The first two blocks
of the forward pass start expanded so you can follow the first row.

### Reuse the Step 1 array

`gim.py` models nine weight processing elements (PEs) and four banks of
three vector PEs. In `gim_tiled.py`, one `TiledGIM` object owns one `Tile`.
The scheduler visits block origins in row-major order. It uses `mld` and
`vld` to copy operands into the tile and `mst` and `vst` to read results.
Slot 0 holds zeros, W1 holds the current weight block and W2 receives
the outer product. The host accumulates results between tile calls.

For an m x n matrix, each kernel makes ceil(m/3) times ceil(n/3) calls.
The 4 x 5 example uses four calls per kernel. The following indices are
zero-based. The upper bounds of the slices are exclusive.

| Block | Slice of W or G | Valid size | Padded cells |
|---|---|---|---|
| (0, 0) | [0:3, 0:3] | 3 x 3 | 0 |
| (0, 1) | [0:3, 3:5] | 3 x 2 | 3 |
| (1, 0) | [3:4, 0:3] | 1 x 3 | 6 |
| (1, 1) | [3:4, 3:5] | 1 x 2 | 7 |

### Check the three results

1. **Forward product**. `mmpy` reads x from the top and accumulates each
   row toward the right. Add contributions from blocks in the same block
   row. The first three products in row 0 give the Step 1 running sums
   1, 5 and 2. The next block contributes 4 x 3 + 5 x (-1) + 0 x 0 = 7.
   The first output is 2 + 7 = 9. The full result is
   `y = W x = [9, 1, 19, 8]`.
2. **Backward projection**. `mmpyt` reads delta from the left and
   accumulates each column toward the bottom. Add contributions from
   blocks in the same block column. Column 0 contributes 5 from block
   (0, 0) and -3 from block (1, 0). The first output is 2. The full
   result is `g = W^T delta = [2, 13, 10, 20, 18]`. The tile never
   transposes its stored weight block.
3. **Outer product**. `outprod` multiplies a left input by a top input
   in each cell. Copy the valid entries to the corresponding region of
   `G = delta x^T`. These regions are disjoint. Block (1, 1) writes
   `G[3, 3] = 3 x 3 = 9` and `G[3, 4] = 3 x (-1) = -3`. Discard the
   other seven cells. W1 stays unchanged during this operation.

### Try another input

The Step 1 example should require just one block per kernel. Save its
trace separately to keep the rectangular example available.

```bash
python3 demo_tiled.py example.json --out one_block.html
```

To create a new case, copy `example_tiled.json` to `case.json`. Use a
nonempty rectangular W, one x value per column and one delta value per row.
Use finite numbers. Then run `python3 demo_tiled.py case.json --out trial.html`.
For large cases, use `TiledGIM()` directly to skip the HTML trace.

### Verification and scope

`demo_tiled.py` compares all outputs with the full-matrix equations in
`reference.py`, which uses `math.fsum` for dot products. Both absolute
and relative tolerances are 1e-10. `test_tiled.py` covers the hand-checked
example, 100 seeded shapes from 1 x 1 through 10 x 10, padding, repeated
calls, invalid inputs and the trace. `tiled_view.py` displays the events
recorded by the scheduler. Values display up to eight significant digits.

This functional model uses floating-point arithmetic and processes the
blocks sequentially. It does not estimate cycles, bandwidth or energy.
