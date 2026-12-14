# ELEC 554 | Compiler for GIM

Compile one batched 3 × 3 matrix-vector kernel, run two instruction schedules on
a C++ model, and check both against an independent integer reference. The two
schedules use the same W and the same ordered batch of K input vectors.

## 1. Start in Ubuntu or WSL

From the release root, use the following commands to check only the compiler.

```bash
cd compiler
make demo
```

Use GNU Make and a C++17 compiler with standard filesystem support, such as
GCC 9 or newer. If the tools are missing on Ubuntu, install them with
`sudo apt update && sudo apt install -y build-essential unzip`.
The compiler, model and tests use the C++ standard library. The CLI checks use
a POSIX shell, grep and cmp.

## 2. Read the first execution trace

The demo compiles `matvec W X Y 2`. The matrix stays fixed while the two input
vectors change. Each `mmpy` line shows all three row sums after each column.

| Input | After column 0 | After column 1 | Final result |
|---|---|---|---|
| [1, 2, -1] | [1, 4, 7] | [5, 14, 23] | [2, 8, 13] |
| [2, -1, 1] | [2, 8, 14] | [0, 3, 6] | [3, 9, 16] |

Look directly after the store to Y[0]. Retention goes straight to the next
vector load. Reload inserts another matrix load. Both multiply the original
matrix by each input. For instance, row 0 of Y[1] gives
`1 × 2 + 2 × (-1) + 3 × 1 = 3`.

Print either assembly listing in isolation with these commands.

```bash
./build/gimc emit retention 'matvec W X Y 2'
./build/gimc emit reload 'matvec W X Y 2'
```

The listings are symbolic text. The C++ runner executes the same typed records
that produced each listing.

## 3. Verify the submitted workload

```bash
make check
cat results/traffic.csv
```

The final line should read `PASS: regenerated files match the supplied baseline`.
The test executable checks both schedules for every K from 1 to 8. It includes
800 random batches with seed 554. The traffic experiment uses K = 1, 2, 4 and 8.
Each case uses the first K vectors from `examples/batch8.txt`. The 30 recorded
output vectors count both schedules. The results include 15 distinct batch/index
positions.

| K | Instructions, reload → retention | Weight elements, reload → retention | Weight traffic saved | All data bytes, reload → retention |
|---:|---:|---:|---:|---:|
| 1 | 4 → 4 | 9 → 9 | 0% | 48 → 48 |
| 2 | 8 → 7 | 18 → 9 | 50% | 96 → 78 |
| 4 | 16 → 13 | 36 → 9 | 75% | 192 → 138 |
| 8 | 32 → 25 | 72 → 9 | 87.5% | 384 → 258 |

For K = 8 both schedules still move 24 input and 24 output elements.
Removing seven 18-byte matrix loads saves 126 bytes. That reduces total
modeled payload traffic by 32.8125%. The model does not predict cycles,
runtime speedup, or energy.

Open `schedules.html` in a browser to explore the supplied measurements. On
WSL, `explorer.exe .` opens this directory. Choose a batch size and expand an
input to see the two listings aligned by operation. To regenerate a new offline
page under `results/`, run `make view` with Python 3.8 or newer.

## 4. Try a different kernel

```bash
./build/gimc compare examples/demo.txt 'matvec A data result 2'
./build/gimc compare examples/demo.txt < examples/demo.gim
./build/gimc emit retention 'matvec A data result 5'
```

The first two commands should agree numerically. The third emits a program
without loading any data. For a custom run, supply exactly three rows of
weights and K rows of inputs. Each row contains three signed 16-bit integers.
The runner allocates the output buffer. The full interface is in `SPEC.md`.

## Where to look

| Path or command | Purpose |
|---|---|
| `include/gim.hpp` | Kernel description, instruction types, memories and PE state |
| `src/compiler.cpp` | Syntax checks, schedule generation and symbolic assembly |
| `src/model.cpp` | Execute one record at a time and count transfers |
| `src/reference.cpp` | Direct integer dot products |
| `src/data.cpp`, `src/main.cpp` | Data validation, CLI, demo and CSV export |
| `tests/`, `examples/*.golden` | Directed, random and command-line checks plus hand-written K = 2 listings |
| `make test` | Run C++ and CLI tests |
| `make sweep` | Generate eight .asm files, traffic.csv and outputs.csv |
| `make verify` | Run tests, demo, and sweep without comparing to the supplied baseline |
| `make check` | Run verification and compare the regenerated files with expected/ |
| `expected/` | Supplied reference run for unmodified examples |
| `results/` | Outputs from your current run |

Keep the supplied examples intact for `make check`. Create a separate input
file for custom runs. The simulator in `../sim/` uses the same compiler sources. Its
front end turns the four typed matvec operations into machine words.
It also accepts assembly for all seven linear operations. See
[the integration guide](../README.md) and [the instruction encoding](../docs/ISA.md).
