# ELEC 554 · Computer Systems Architecture

Two projects explore instruction execution in RISC-V. The first implements and tests RV32I. The second adds a compiler for matrix–vector products and runs its output on an extended simulator. Each project has a separate Bazel workspace and can run on its own.

| Project | What to inspect | Results |
| --- | --- | --- |
| [1. RISC-V Simulator](Project1/) | [Instruction semantics](Project1/riscv_semantic_functions/rv32i_instructions.cc) and [execution controls](Project1/docs/EXECUTION.md) | [70 directed cases across 40 base instructions](Project1/docs/reference-run/RV32I_coverage.csv) and [eight execution-limit checks](Project1/docs/reference-run/limit_checks.csv) |
| [2. Compiler for GIM](Project2/) | [Compiler](Project2/compiler/src/compiler.cpp) and [seven GIM instructions](Project2/docs/ISA.md) | [Schedule comparison](Project2/docs/reference-run/mpact_traffic.csv) and [experimental figures](Project2/docs/figures/GIM_Experimental_Figures.pdf) |

## Run the projects

Clone the repository or extract the source ZIP on an x86-64 Ubuntu or WSL 2 filesystem. Use a path without spaces or colons. Install the host tools listed in the [simulator setup](Project1/README.md#build-and-verify) or [compiler setup](Project2/README.md#build-and-verify). Run either command from the repository root.

```bash
bash Project1/run.sh
bash Project2/run.sh
```

For a shorter test of the Python prototype and the C++ compiler without building MPACT-Sim, run `bash Project2/run.sh --quick`. A full build uses Bazel 7.1.2. The runner can download and verify the Bazel executable on first use. Each workspace includes 16 pinned dependency archives in `third_party/dist/`.

## Two experiments to reproduce

- **Stopping at the correct instruction.** In [Array Sum](Project1/tests/array_sum.S), instruction 24 writes 10 to memory. Instruction 25 reads it into register `x10`. Stopping before the self-loop preserves a useful instruction profile. See the [execution guide](Project1/docs/EXECUTION.md).
- **Keeping weights in the array.** Compare the [reload trace](Project2/docs/reference-run/k2_reload.trace.txt) and [retention trace](Project2/docs/reference-run/k2_retention.trace.txt). The latter omits the second matrix load. For eight vectors, retention reduces the kernel from 32 to 25 instructions and payload traffic from 384 to 258 bytes. Both schedules produce the same outputs.

## Attribution

The simulators build on Google's MPACT-Sim codelabs. Each project includes its own license, dependency manifest and source notes. See the [Project 1 notices](Project1/THIRD_PARTY.md) and [Project 2 notices](Project2/THIRD_PARTY.md).
