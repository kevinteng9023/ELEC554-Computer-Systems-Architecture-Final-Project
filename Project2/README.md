# ELEC 554 Project 2 | Compiler for GIM

The compiler translates `matvec W X Y K` into custom RISC-V instructions for a 3 × 3 GIM array. A C++ model and MPACT-Sim execute two schedules. Reload fetches the matrix for every input vector. Retention loads it once per batch. At K = 8, retention reduces the instruction count from 32 to 25 and the data transferred from 384 to 258 bytes.

## Build and verify

Use an x86-64 Ubuntu or WSL 2 terminal with Python 3.8 or newer. This directory contains a complete Bazel workspace, the local simulator sources and all 16 pinned dependency archives. It runs independently of the other project. The full checks use only the Python standard library.

Install missing system tools once.

```bash
sudo apt update
sudo apt install -y build-essential python3 clang lld binutils unzip curl ca-certificates
```

From the [repository root](../), enter this project directory. Use a path on the Linux filesystem without whitespace or colons. If you are already in `Project2/`, skip the first command.

```bash
cd Project2
bash run.sh
```

The first build can take several minutes and needs a few GB of free disk space. The runner prints the location of a new `results/run-.../` directory. A successful run writes `status.txt` there and prints the following line.

```text
PASS: Project 2 GIM verification complete
```

- `make check` runs the same checks. Use `bash run.sh --jobs 2` on a laptop with limited memory.
- The build uses Bazel 7.1.2. The repository omits the host executable. On first use, the runner looks for the official binary on the system or in the cache. If needed, it downloads it over HTTPS and verifies its SHA-256 digest. All Bazel repository downloads are disabled.
- For an offline build with the host tools already installed, use `BAZEL_BIN=/absolute/path/to/bazel bash run.sh --offline`. Point the variable to a native Bazel 7.1.2 executable. A cached copy also works with `bash run.sh --offline`.
- To verify the original checkout before running, use `sha256sum --check --quiet SHA256SUMS`. The command prints no output on success.

## Expected results

| Check | Expected result |
|---|---|
| Python prototype | 20 unit tests and two demos for single and tiled arrays |
| C++ compiler and model | 8 test groups, hand-written schedules and 5 invalid CLI cases |
| Combined MPACT-Sim build | 7 Bazel targets, including RV32I regression tests and GIM integration |
| GIM instructions | 7 opcode types in 9 issued instructions, 15 output elements checked and original weights preserved |
| Random inputs | 128 input sets for the linear program and 800 matvec batches tested with both schedules |
| Batch sweep | 30 output vectors for K = 1, 2, 4 and 8. The model and simulator CSV files match byte for byte. |
| Mixed scalar and GIM programs | 3 passing ELF programs and a deliberately corrupted case that reaches the failure loop |

For a quick check of the Python and C++ components, run `bash run.sh --quick`. This mode skips MPACT-Sim and the mixed ELF tests. It needs only Python, GNU Make, a C++17 compiler and standard shell utilities.

## What to inspect

| Question | File or directory |
|---|---|
| How does the compiler choose a schedule? | [compiler/src/compiler.cpp](compiler/src/compiler.cpp) and [kernel specification](compiler/SPEC.md) |
| Where does the compiler emit 32-bit words? | [sim/frontend.cc](sim/frontend.cc) |
| How are the instructions decoded? | [binary formats](sim/riscv_bin_decoder/riscv32i.bin_fmt), [ISA definitions](sim/riscv_isa_decoder/riscv32i.isa) and [operand mapping](sim/riscv_full_decoder/riscv32i_encoding.cc) |
| What does each operation do? | [ISA guide](docs/ISA.md), [array state](sim/core.h) and [semantic functions](sim/riscv_semantic_functions/gim_semantics.cc) |
| What runs on the simulator? | [compiled batch runner](sim/runner.cc), [seven-opcode assembly example](examples/linear.gim) and [ELF checks](scripts/elf_checks.py) |
| How are results verified? | [verification guide](docs/VERIFICATION.md), [GIM integration tests](sim/test.cc) and [reference run](docs/reference-run/) |
| Where are the plots and traces? | [three experimental figures](docs/figures/GIM_Experimental_Figures.pdf), [schedule viewer](compiler/schedules.html) and [linear trace](docs/reference-run/linear_trace.txt) |
| How does tiling work? | [Python prototype](prototype/README.md) and [rectangular examples](prototype/STEP2.md) |

Open the HTML viewers directly in a browser. They use local data. In WSL, `explorer.exe .` opens the current directory.

## Reproduce a single experiment

Run the following commands from the Project2 directory after a full build.

```bash
app=./bazel-bin/sim/gim_mpact
"$app" demo examples/linear.gim compiler/examples/demo.txt
"$app" assemble examples/linear.gim
"$app" compile retention compiler/examples/demo.gim
"$app" run retention compiler/examples/demo.gim compiler/examples/demo.txt
"$app" run reload compiler/examples/demo.gim compiler/examples/demo.txt
```

The `matvec W X Y K` front end emits `mld`, `vld`, `mmpy` and `vst`. The assembly front end also accepts `mst`, `mmpyt` and `outprod`. Both paths reach the generated MPACT-Sim decoders. The executable `bazel-bin/sim/other/rv32i_sim` runs mixed RV32I and GIM ELF files. The two data vectors in the linear demo represent the top and left inputs. For the compiled matvec demo, both vectors enter from the top.

To inspect the compiler alone, run the following commands.

```bash
make -C compiler check
./compiler/build/gimc emit retention 'matvec W X Y 2'
./compiler/build/gimc emit reload 'matvec W X Y 2'
```

## Regenerate the three figures

The full run writes `compiler/results/traffic.csv` and `compiler/results/outputs.csv`. To generate the charts again, run the optional commands below in a Python environment with pip. The plotting packages are independent of the simulator tests.

```bash
python3 -m pip install reportlab pymupdf
python3 scripts/plot_figures.py
```

The [plotting script](scripts/plot_figures.py) checks the two schedules, then writes the comparison table, PDF, PNG and SVG figures to `results/figures/`. The curves and bars show instruction counts, weight traffic and total traffic reduction. The included [figures](docs/figures/) can be viewed without installing anything.

## Scope and setup notes

- The C++ compiler handles a single 3 × 3 tile and K from 1 through 8. The Python prototype separately demonstrates rectangular tiling. The simulator models sequential functional execution. The byte counts exclude instruction fetch and internal PE forwarding. No cycle, energy or parallel VLIW performance claims are implied.
- Bazel writes its build cache to `~/.cache/elec554` by default. Set `ELEC554_CACHE` to change it. You can share a local Bazel action cache across checkouts with `ELEC554_DISK_CACHE`. The source archives remain in `third_party/dist/` and Bazel repository downloads stay disabled.
- If an archive checksum fails, extract a clean copy. For a build failure, inspect `build.log` or `bazel_tests.log` in the printed run directory. Warning messages from dependencies are retained there.
- [Third-party notices](THIRD_PARTY.md) identify the Google sources, modifications, versions and tool licenses. The original Apache license is included in [LICENSE](LICENSE).
