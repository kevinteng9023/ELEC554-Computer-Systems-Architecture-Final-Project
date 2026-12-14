# Execution controls and instruction statistics

## Limit execution

`--max_instructions=N` sets the maximum number of guest instructions for the entire simulator process. The default is **10,000**. Use a positive integer. Increase it for longer programs. Repeated `step` and `run` commands share the same budget.

`--stop_pc=ADDRESS` defines a successful stopping point before the instruction at that address executes. The address must be four-byte aligned. By default this check is disabled. A guest exit or arrival at the target after exactly N instructions counts as success. A debugger command that requests exactly the remaining number of steps may also finish normally. If execution would need instruction N+1, the simulator stops without executing it and returns exit code 2. Inspect the summary after leaving the debugger.

The Array Sum ELF has a self-loop at `0x80000028`. Stop before it. Run these examples from the Project1 directory after running `bash run.sh`.

~~~bash
sim=./bazel-bin/other/rv32i_sim
mkdir -p results/manual/complete results/manual/short
"$sim" --max_instructions=25 --stop_pc=0x80000028 \
  --output_dir=results/manual/complete build/array_sum.elf
"$sim" --max_instructions=24 --stop_pc=0x80000028 \
  --output_dir=results/manual/short build/array_sum.elf
echo "Expected exit code 2 for the second command. Observed $?"
~~~

| Program | Limit | Executed | Last PC | Next PC | Reason | Exit code |
|---|---:|---:|---|---|---|---:|
| Array Sum | 25 | 25 | `0x80000024` | `0x80000028` | `stop_pc` | 0 |
| Array Sum | 24 | 24 | `0x80000020` | `0x80000024` | `instruction_limit` | 2 |
| Infinite loop | 10,000 | 10,000 | `0x80000000` | `0x80000000` | `instruction_limit` | 2 |

The first run loads the stored sum into `x10`. The second stops just after the store and before the final load. The loop has no target PC and consists of one repeated `jal x0, _start`. The test harness accepts an expected limit only after checking the exit code, count, stop reason, PC, and instruction mix. A host timeout fails the test.

## Read the instruction statistics

Each run prints the count and share of each executed instruction and writes `<program>.stats.csv` beside the existing `<program>.proto`. The default destination is the working directory. Use an existing `--output_dir` to keep multiple runs of the same ELF separate. The simulator writes partial statistics when the limit stops execution.

The counters measure dynamic guest instructions. A loop contributes once per iteration. A dispatched instruction that triggers a fault counts once. A debugger-inserted breakpoint contributes zero. A load's completion callback does not count as a second instruction. These measurements describe execution frequency and do not measure cycles or latency.

The simulator checks that opcode counts add up to the total. It merges the two CSRRS decoder variants and labels the startup write variant CSRRW. It reports unknown words as ILLEGAL. The CSV stores percentage points with six decimal places. A run stopped at the entry point contains just a zero total. When aggregating individual CSVs, exclude their TOTAL rows.

| File in the new run directory | Contents |
|---|---|
| `instruction_statistics.csv` | One row per executed mnemonic for each of the three normal programs. No total rows or negative tests. |
| `limit_checks.csv` | Eight ELF checks with the limit, executed count, last and next PC, reason, exit code, and result. |
| `limits/<case>/` | Isolated logs, raw counters, and CSV files for each limit test. |
| `RV32I_coverage.csv` | The 40 base mnemonics and results of cases T01 through T70. The input template remains unchanged. |
| `suite.log` and `instruction_limit_test.log` | Six Bazel targets and the detailed core-level limit checks. |
| `hello.log`, `add.log`, `array_sum.log` | ELF output and interactive register and memory traces. |
| `environment.log` and `codelab-deps.txt` | Build environment and the four local codelab dependencies. |

### Array Sum example

The first three instructions initialize the pointer, count, and accumulator. Each of the four loop iterations executes five instructions. The final store and load bring the total to 25. The running sums are 1, 3, 6, and 10.

| Instruction | Count | Share |
|---|---:|---:|
| ADDI | 10 | 40% |
| LW | 5 | 20% |
| ADD | 4 | 16% |
| BNE | 4 | 16% |
| LUI | 1 | 4% |
| SW | 1 | 4% |
| **Total** | **25** | **100%** |

The debugger displays `x10 = a` and `[80001010] = 0000000a` in hexadecimal. Both are decimal 10. Only three of the four BNE instructions take the backward branch.

## Validation scope

Five Bazel tests cover ADD decoding, operand binding, ADD execution, Array Sum, and 70 directed cases across 40 base instructions. The sixth tests a one-instruction limit, cumulative stepping, mixed execution modes, exact completion, traps, and breakpoint handling. The command-line tests also reject zero and negative limits and an unaligned target PC. All tests use the local implementation. The verification script checks the dependency graph for accidental links to the reference solution.

This is a single-core functional model with synchronous memory. FENCE has no outstanding requests to wait for. ECALL and EBREAK reach exception handlers with causes 8 and 3. Unhandled exceptions stop at the faulting PC. The directed tests can install a handler that consumes the exception. Misaligned halfword and word accesses and misaligned taken control transfers raise exceptions. The starter CSR subset supports the supplied program. The simulator does not provide a full privileged architecture or Linux system calls. The coverage table records directed tests and does not certify ISA compliance.
