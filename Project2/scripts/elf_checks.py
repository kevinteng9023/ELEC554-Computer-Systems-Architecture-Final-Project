#!/usr/bin/env python3
"""Run mixed scalar/GIM ELF programs and check the simulator's instruction CSV."""

import csv
from pathlib import Path
import subprocess
import sys

# The scalar loop checks every byte of output before reaching success.
# Failure spins at a different PC until the execution limit is reached.
PROGRAM = """\
.option norvc
.section .text
.globl _start
.globl success
_start:
  lui  x10, 0x80001
  addi x11, x10, 32
  addi x12, x10, 128
  addi x13, x10, 96
  addi x14, x12, 24
  addi x15, x12, 48
{instructions}
  addi x5, x10, 256
  addi x6, x0, {length}
compare:
  lbu  x7, 0(x12)
  lbu  x28, 0(x5)
  bne  x7, x28, failure
  addi x5, x5, 1
  addi x12, x12, 1
  addi x6, x6, -1
  bne  x6, x0, compare
success:
  jal x0, success
failure:
  jal x0, failure

.section .data
  .short 1, 2, 3, 4, 5, 6, 7, 8, 10
  .org 32
  .short 1, 2, -1, 2, -1, 1
  .org 96
  .short 2, -1, 1
  .org 128
  .fill {length}, 1, 0x55
  .org 256
  {expected}
"""

CASES = {
    "linear": (66, ".quad 2, 8, 13, 5, 7, 10\n  .short 2, 4, -2, -1, -2, 1, 1, 2, -1",
               {"MLD": 1, "VLD": 2, "MMPY": 1, "MMPYT": 1, "OUTPROD": 1, "VST": 2, "MST": 1}),
    "k2_retention": (48, ".quad 2, 8, 13, 3, 9, 16",
                     {"MLD": 1, "VLD": 2, "MMPY": 2, "VST": 2}),
    "k2_reload": (48, ".quad 2, 8, 13, 3, 9, 16",
                  {"MLD": 2, "VLD": 2, "MMPY": 2, "VST": 2}),
}


def build_elf(source, elf):
    subprocess.run(["clang", "-x", "assembler", "--target=riscv32-unknown-elf", "-march=rv32i",
                    "-mabi=ilp32", "-nostdlib", "-fuse-ld=lld", "-Wl,--no-relax,-e,_start",
                    "-Wl,-Ttext=0x80000000,-Tdata=0x80001000", str(source), "-o", str(elf)],
                   check=True)


def symbol(elf, name):
    symbols = subprocess.check_output(["readelf", "-sW", str(elf)], text=True)
    value, = [int(line.split()[1], 16) for line in symbols.splitlines() if line.split() and line.split()[-1] == name]
    return value


def check_case(sim, out, name, length, expected, mix):
    source = out / (name + ".S")
    elf = out / (name + ".elf")
    words = (out / (name + ".inc")).read_text()
    source.write_text(PROGRAM.format(length=length, expected=expected, instructions=words))
    build_elf(source, elf)
    success = symbol(elf, "success")
    command = [str(sim), f"--output_dir={out}", f"--stop_pc={success}", "--max_instructions=512", str(elf)]
    p = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=30)
    (out / (name + ".log")).write_text(p.stdout)
    if p.returncode or "Stop reason: stop_pc" not in p.stdout or f"next pc: 0x{success:08x}" not in p.stdout.lower():
        raise SystemExit(f"FAIL: {name} did not reach the success PC. See {name}.log")
    with (out / (name + ".stats.csv")).open() as f:
        counts = {row["Instruction"]: int(row["Count"]) for row in csv.DictReader(f)}
    want = {**mix, "LUI": 1, "ADDI": 7 + 3 * length, "LBU": 2 * length, "BNE": 2 * length}
    want["TOTAL"] = sum(want.values())
    if counts != want:
        raise SystemExit(f"FAIL: unexpected opcode counts in {name}.stats.csv\n{counts}\n{want}")
    print(f"PASS: {name}.elf checked {length} bytes, {sum(mix.values())} GIM instructions, "
          f"{counts['TOTAL']} total instructions, PC 0x{success:08x}")


def verify_failure_path(sim, out):
    """A deliberately wrong first golden byte must trip the scalar check."""
    source = out / "negative.S"
    elf = out / "negative.elf"
    golden = (out / "linear.S").read_text()
    changed = golden.replace(".quad 2, 8, 13", ".quad 3, 8, 13", 1)
    if golden == changed:
        raise RuntimeError("Expected the linear test fixture")
    source.write_text(changed)
    build_elf(source, elf)
    success = symbol(elf, "success")
    failure = symbol(elf, "failure")
    p = subprocess.run([str(sim), f"--output_dir={out}", f"--stop_pc={success}",
                        "--max_instructions=512", str(elf)], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True, timeout=30)
    (out / "negative.log").write_text(p.stdout)
    if (p.returncode != 2 or "Stop reason: instruction_limit" not in p.stdout or
            "Instructions executed: 512" not in p.stdout or
            f"next pc: 0x{failure:08x}" not in p.stdout.lower()):
        raise RuntimeError("A corrupted reference must reach the failure loop")
    print("PASS: the scalar checker rejected a deliberately corrupted reference")


def verify(sim, out):
    for label, case in CASES.items():
        check_case(sim, out, label, *case)
    verify_failure_path(sim, out)


if __name__ == "__main__":
    executable, results = (Path(value).resolve() for value in sys.argv[1:])
    verify(executable, results)
