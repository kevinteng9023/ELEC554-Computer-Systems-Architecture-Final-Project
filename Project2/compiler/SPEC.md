# Kernel and operand specification

## Source and buffers

A kernel is one line of the form `matvec W X Y K`. Whitespace separates
tokens. One optional LF or CRLF may end the line. The opcode is lowercase.
W, X and Y are placeholders for distinct, case-sensitive identifiers matching
`[A-Za-z_][A-Za-z0-9_]*`. K is an unsigned decimal token with value 1 through 8.
The compiler rejects extra arguments, comments, multiple lines, aliased buffer
names, nonintegers and invalid sizes. No loop instruction is needed because K
is known at compile time.

| Buffer | Shape | Element type | Access |
|---|---|---|---|
| W | 3 × 3 | int16 | Read-only row-major matrix |
| X | K × 3 | int16 | Read-only input vectors |
| Y | K × 3 | int64 | Destination vectors |

The text data format lists the three rows of W followed by K rows of X.
Each row contains exactly three base-10 integers separated by spaces or tabs.
A minus sign is allowed. The valid input range is -32768 through 32767.
The parser rejects extra or missing rows and elements. The C++ types fix each
row width at three and the runner checks the batch length at execution time.
The runner allocates K output vectors and requires every vector to be written.

## Local state

Nine weight PEs form a 3 × 3 array. Each PE stores two independently valid
signed weights, one each in w1 and w2. The top edge holds three int16 lanes
in tv1. The right edge holds three int64 lanes in rv1. All slots start
uninitialized in each fresh run. An invalid slot, uninitialized operand,
unknown buffer or out-of-range index raises an exception. Failed instructions
do not count toward traffic. The compiler emits w1 for this single-matrix
kernel. The model also supports w2 for an independent slot-lifetime test.

## Symbolic instructions

| Instruction | Effect | Shared-buffer transfers |
|---|---|---|
| `mld wS, W` | Write W[r,c] into slot S of PE[r,c] for all r,c. Preserve the other slot. | Read 9 weights |
| `vld tv1, X[i]` | Write X[i,c] into top lane c for all c. | Read 3 inputs |
| `mmpy rv1, wS, tv1` | Start each row sum at zero. Add one product per column from left to right and overwrite rv1. | None |
| `vst rv1, Y[i]` | Copy all three right-edge lanes into Y[i]. | Write 3 outputs |

S is 1 or 2. Index i runs from 0 through K - 1. The array reads
`PE[r,c].wS` and `tv1[c]` as signed values and widens operands to int64
before multiplying. Each output is the sum of three products. A magnitude
bound of `3 × 32768² = 3221225472` fits in int64 and exceeds INT32_MAX.
No narrowing, rounding or saturation is applied. Each multiply resets the
row sums and preserves both weight slots and tv1.

## Lowering and validation

For retention, emit one matrix load and K consecutive groups of
`vld, mmpy, vst`. For reload, emit K groups of `mld, vld, mmpy, vst`.
The compiler returns typed instruction records. The printer and the array
consume those same records. The array never receives the schedule name.
This interface does not parse assembly text or produce RISC-V binary code.

The direct reference computes each row dot product from the original input
buffers. All three output lanes must agree exactly for every vector. A
separate test loads two distinct matrices, selects w1, w2 and w1 again,
then overwrites w1 and verifies that w2 retains its previous matrix.

## Accounting and replay

The runner increments counters as instructions execute. The expected counts
below serve as independent checks. Let L be 1 for retention and K for reload.

| Quantity | Expected count |
|---|---:|
| Emitted and executed instructions | L + 3K |
| Weight elements | 9L |
| Input elements | 3K |
| Output elements | 3K |
| Total payload bytes | 18L + 30K |

Only shared-buffer data transfers enter the byte count. Instruction fetch,
PE forwarding, cache lines, protocol overhead and host-side reference checks
are outside this model. The reduction in weight elements is 1 - 1/K.
The reduction in total payload bytes is 18(K - 1)/(48K).

Run `make check` for the four measured batch sizes and the supporting tests.
Each random batch uses the next samples from a single std::mt19937 stream
seeded with 554. For K increasing from 1 to 8, generate 100 batches at each K.
Draw the matrix in row-major order followed by the K vectors, taking the low
16 bits of each generator output and subtracting 32768. Both schedules use
the same data. The CLI returns 0 on success, 1 on invalid data or execution
failure, and 2 for an unsupported command form.
