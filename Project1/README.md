# ELEC 554 Project 1 | RV32I simulator with MPACT-Sim

This project implements the 40 RV32I base instructions in Google's MPACT-Sim framework. The simulator loads 32-bit RISC-V ELF programs, supports interactive stepping, limits execution and records dynamic instruction counts. The test suite checks decoding, operand binding, arithmetic, control flow, memory, exceptions and execution limits.

## Build and verify

Use an x86-64 Ubuntu or WSL 2 terminal with Python 3.8 or newer. This directory contains a complete Bazel workspace, the local simulator sources and all 16 pinned dependency archives. It runs independently of the other project. The full checks use only the Python standard library.

Install missing system tools once.

```bash
sudo apt update
sudo apt install -y build-essential python3 clang lld binutils unzip curl ca-certificates
```

From the [repository root](../), enter this project directory. Use a path on the Linux filesystem without whitespace or colons. If you are already in `Project1/`, skip the first command.

```bash
cd Project1
bash run.sh
```

The first build can take several minutes and needs a few GB of free disk space. The runner prints the location of a new `results/run-.../` directory. A successful run writes `status.txt` there and prints the following line.

```text
PASS: Project 1 RV32I verification complete
```

- `make check` runs the same checks. Use `bash run.sh --jobs 2` on a laptop with limited memory.
- The build uses Bazel 7.1.2. The repository omits the host executable. On first use, the runner looks for the official binary on the system or in the cache. If needed, it downloads it over HTTPS and verifies its SHA-256 digest. All Bazel repository downloads are disabled.
- For an offline build with the host tools already installed, use `BAZEL_BIN=/absolute/path/to/bazel bash run.sh --offline`. Point the variable to a native Bazel 7.1.2 executable. A cached copy also works with `bash run.sh --offline`.
- To verify the original checkout before running, use `sha256sum --check --quiet SHA256SUMS`. The command prints no output on success.

## Expected results

The runner executes all six Bazel test targets with test-result reuse disabled. It then runs guest programs, checks their register and memory traces and verifies eight execution-limit scenarios.

| Check | Expected result | Output in the run directory |
|---|---|---|
| RV32I coverage | 40 mnemonics, 70 directed cases | `RV32I_coverage.csv` |
| Hello World | Prints `Hello World` in 1,710 instructions | `hello.log` |
| ADD | `x3 = 12`, `x4 = 12` and `x5 = 0` in 4 instructions | `add.log` |
| Array Sum | `x10 = 10` and memory word at `0x80001010 = 10` in 25 instructions | `array_sum.log` |
| Execution limits | 8 boundary and loop cases, plus invalid argument checks | `limit_checks.csv` |
| Instruction statistics | Per-mnemonic counts and shares for all three programs | `instruction_statistics.csv` |

[Reference outputs](docs/reference-run/) show the expected CSVs and local dependency list. Each verification run generates fresh results. The illegal-instruction diagnostic in the limit test is intentional.

## Source map

| Component | Entry points |
|---|---|
| ISA and binary decoding | [ISA description](riscv_isa_decoder/riscv32i.isa), [binary formats](riscv_bin_decoder/riscv32i.bin_fmt) |
| Operand mapping and instruction construction | [Encoding](riscv_full_decoder/riscv32i_encoding.cc), [decoder](riscv_full_decoder/riscv32_decoder.cc) |
| Instruction behavior | [RV32I semantics](riscv_semantic_functions/rv32i_instructions.cc), [CSR support](riscv_semantic_functions/zicsr_instructions.cc) |
| Execution and state | [Simulator CLI](other/rv32i_sim.cc), [core](other/rv32i_top.cc), [state](other/riscv_simple_state.cc) |
| Tests and workloads | [Directed cases](other/rv32i_test.cc), [limit tests](other/instruction_limit_test.cc), [assembly and debugger scripts](tests/) |
| Verification | [Build and test runner](scripts/verify.py), [trace checks](scripts/check_traces.py), [limit checks](other/verify_limits.py) |

## Run a guest program

After the full build, run these commands from `Project1/`. The debugger commands in `tests/array_sum.cmd` step through the loop and inspect registers and memory.

```bash
sim=./bazel-bin/other/rv32i_sim
mkdir -p results/manual
"$sim" --output_dir=results/manual other/hello_rv32i.elf
"$sim" --output_dir=results/manual -i build/array_sum.elf < tests/array_sum.cmd
```

See the [execution guide](docs/EXECUTION.md) for the 24- and 25-instruction Array Sum examples, stop reasons, CSV fields and validation scope. Rebuild the two assembly examples on their own with `bash build_tests.sh`.

## Build notes

The runner stores Bazel files under `~/.cache/elec554`. Set `ELEC554_CACHE` to change that location. For a failed run, check `build.log`, `suite.log` and the individual test logs in the printed directory. The [source and dependency notes](THIRD_PARTY.md) describe the codelab base, local changes and third-party inputs. The original [Apache license](LICENSE) is included.
