# ELEC 554 Project 2

## Exploring programmable GIM dataflow

This first exercise models the three linear operations on one 3 by 3 tile.
The weight and vector processing elements (PEs) have local registers.
Python 3.8 or newer is sufficient. The example uses the standard library.
The full test suite also includes the tiled examples in [STEP2.md](STEP2.md).

### 1. Run the example

From the release root, run

```bash
cd prototype
python3 demo.py
python3 -m unittest -v test_gim
```

The demo should end with `PASS: 3/3 linear kernels`. The test suite should
report nine passing tests. One test includes 100 random examples with seed
554.

### 2. Inspect one row and one column

From the project directory run `explorer.exe .` and open `trace.html` in
a browser. The viewer reads the PE trace embedded by the last successful
demo. No server or installation is required. If you edit `example.json`,
rerun the demo and reload the page.

For the supplied inputs, W has rows [1, 2, 3], [4, 5, 6] and [7, 8, 10].
The top vector x is [1, 2, -1]. The left vector delta is [2, -1, 1].
Indices start at zero.

| Operation | First check | Expected output |
|---|---|---|
| mmpy | Follow row 0. Its partial sums are 1, 5 and 2. | RV1 = [2, 8, 13] |
| mmpyt | Follow column 0. Its partial sums are 2, -2 and 5. | BV1 = [5, 7, 10] |
| outprod | Cell [1, 2] multiplies -1 by -1. | W2 = [[2, 4, -2], [-1, -2, 1], [1, 2, -1]] |

For a quick experiment, set delta to [1, 2, -1], the same as x.
Predict the results, rerun the demo, and compare RV1 with BV1.
RV1 stays [2, 8, 13]. BV1 becomes [2, 4, 5]. This difference exposes a
transpose error that an identity matrix would hide. Restore delta to
[2, -1, 1] for the original trace.

### 3. Read the code

Start with `demo.py` to follow each call. Compare the direct equations in
`reference.py` with the directional accumulation in `gim.py`. Use
`test_gim.py` for examples with known answers and invalid operands.
The template in `viewer.template` displays the recorded results. It does
not compute the products. The viewer rounds values to five significant
digits for readability. Hover over a cell for its full value.

## Baseline assumptions

The architecture follows the weight PE, vector PE and linear operation
examples in the Meeting 06 GIM slides, PDF pages 3, 4, 6 and 8. The scope
follows section II of the Team Projects Preliminary Report, pages 2 and 3.
The following choices define this software model and can be changed.

* Each of the nine W PEs holds one weight per local slot. Each of the four
  edges has three V PEs. Each PE has 16 slots by default, including a
  read-only zero slot. A complete matrix occupies the same slot in nine
  different PEs. The six LUT PEs are reserved for the nonlinear stage.
* The matrix uses output rows and input columns. TV, RV, LV and BV denote
  the top, right, left and bottom edges. The numeric suffix denotes a
  register slot shared across a bank, and a bracketed index selects a lane.
* Matrix and vector loads copy host values into a slot. Stores return
  separate copies. There is no binary instruction encoding or byte-addressed
  memory interface in this exercise.
* `mmpy` computes RV[i] = sum over j of W[i,j] times TV[j]. It starts
  at zero and accumulates from left to right. `mmpyt` computes BV[j] =
  sum over i of W[i,j] times LV[i], from top to bottom. No transpose
  copy of W is required. The partial sums are internal to each call.
* `outprod` writes G[i,j] = LV[i] times TV[j] to the specified slot.
  The demo uses W2 for G and preserves W1 for the backward projection.
  All three operations overwrite their destinations. A weight update,
  bias addition and activation are outside this example.
* The PE model uses Python floating-point numbers. The reference computes
  each dot product with math.fsum. The checks use absolute and relative
  tolerances of 1e-10. Each trace entry contains row, column, previous
  sum, first factor, second factor and result. Stages show the order of
  arithmetic and make no claim about hardware clock cycles.

## Scope

The Python prototype illustrates dataflow. The compiler and simulator in
the parent directory implement the integer experiment and weight retention.
The rectangular tiling demo runs in Python only.
