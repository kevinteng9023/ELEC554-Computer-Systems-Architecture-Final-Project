#!/usr/bin/env python3
"""Cross-check the simulator's counters and test instruction limits on real ELFs."""

import csv
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

# Both CSRRS variants in the codelab implement the same ISA mnemonic.
ALIASES = {"Csrs": "CSRRS", "CsrsNw": "CSRRS", "CsrwNr": "CSRRW", "none": "ILLEGAL"}
ARRAY = {"ADDI": 10, "LW": 5, "ADD": 4, "BNE": 4, "LUI": 1, "SW": 1}


def require(condition, message):
    if not condition:
        raise SystemExit("FAIL: " + message)


def read_statistics(folder, program):
    """Verify the CSV against the original counters, including zero executions."""
    raw = (folder / (program + ".proto")).read_text()
    pairs = re.findall(r'name:\s*"num_([^"]+)"\s+uint64_value:\s*(\d+)', raw)
    counters = {key: int(value) for key, value in pairs}
    total = counters.pop("instructions", -1)
    expected = Counter()
    for name, value in counters.items():
        if value:
            expected[ALIASES.get(name, name.upper())] += value
    path = folder / (program + ".stats.csv")
    with path.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    require(rows and rows[-1]["Instruction"] == "TOTAL", f"{path} missing TOTAL")
    require(sum(expected.values()) == total and int(rows[-1]["Count"]) == total,
            f"{path} total differs from the raw counters")
    counts = {r["Instruction"]: int(r["Count"]) for r in rows[:-1]}
    require(counts == expected and len(counts) == len(rows) - 1,
            f"{path} opcode counts differ from the raw counters")
    for row in rows:
        percent = 100 * int(row["Count"]) / total if total else 0
        require(abs(float(row["Percentage"]) - percent) <= 0.000001,
                f"{path} incorrect share for {row['Instruction']}")
    return counts, total, rows[:-1]


def save_csv(path, header, rows):
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        writer.writerow(header)
        writer.writerows(rows)


def main(root, logs):
    repo = root
    sim = repo / "bazel-bin/other/rv32i_sim"
    array = root / "build/array_sum.elf"
    hello = repo / "other/hello_rv32i.elf"
    checks = logs / "limits"
    checks.mkdir(exist_ok=True)
    loop = checks / "infinite_loop.elf"
    subprocess.run([
        "clang", "-x", "assembler", "--target=riscv32-unknown-elf",
        "-march=rv32i", "-mabi=ilp32", "-nostdlib", "-fuse-ld=lld",
        "-Wl,--no-relax,-e,_start,-Ttext=0x80000000",
        str(repo / "other/infinite_loop.S"), "-o", str(loop)], check=True)

    # The combined instruction mix uses only the three normal runs.
    mix = []
    totals = {}
    for program in ("hello_rv32i", "add", "array_sum"):
        counts, total, rows = read_statistics(logs, program)
        totals[program] = total
        if program == "add":
            require(counts == {"ADD": 4}, "ADD instruction mix")
        if program == "array_sum":
            require(counts == ARRAY, f"Array Sum instruction mix {counts}")
        if program == "hello_rv32i":
            require(total > 1 and "ILLEGAL" not in counts, "Hello World counters")
        for row in rows:
            mix.append([program, row["Instruction"], row["Count"], row["Percentage"]])

    results = []

    def check(case, elf, budget, expected, reason, *, stop=None, commands=None,
              expected_mix=None, next_pc=None, last_pc=None):
        out = checks / case
        out.mkdir(exist_ok=True)
        args = [str(sim), f"--max_instructions={budget}", f"--output_dir={out}"]
        if stop is not None:
            args.append(f"--stop_pc={stop}")
        if commands is not None:
            args.append("-i")
        args.append(str(elf))
        # The wall-clock timeout is an independent guard. A timeout fails the test.
        run = subprocess.run(args, input=commands, text=True, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, timeout=30)
        text = run.stdout
        (out / "run.log").write_text(text)
        rc = 2 if reason == "instruction_limit" else 0
        require(run.returncode == rc, f"{case} exit {run.returncode}, expected {rc}. See {out}")
        fields = dict(re.findall(r"^(Stop reason|Instruction limit|Instructions executed|"
                                 r"Last PC|Next PC):\s*(\S+)", text, re.M))
        require(fields.get("Stop reason") == reason, f"{case} unexpected stop reason")
        require(fields.get("Instruction limit") == str(budget), f"{case} budget")
        require(fields.get("Instructions executed") == str(expected), f"{case} count")
        require(("ERROR: Instruction limit reached" in text) == (rc == 2), f"{case} diagnostic")
        if last_pc is not None:
            require(fields.get("Last PC") == last_pc, f"{case} last PC")
        if next_pc is not None:
            require(fields.get("Next PC") == next_pc, f"{case} next PC")
        if elf == hello and rc == 0:
            require("Hello World" in text, "Hello World output missing at exact limit")
        counts, total, _ = read_statistics(out, elf.stem)
        require(total == expected, f"{case} CSV count")
        if expected_mix is not None:
            require(counts == expected_mix, f"{case} incorrect mix {counts}")
        results.append([case, elf.name, budget, total, fields["Last PC"], fields["Next PC"],
                        fields["Stop reason"], run.returncode, "PASS"])
        print(f"PASS: {case:<20} count={total:<6} next={fields['Next PC']}  {reason}")

    # Discover the supplied Hello World length before testing both boundaries.
    n = totals["hello_rv32i"]
    check("hello_exact", hello, n, n, "program_exit")
    check("hello_short", hello, n - 1, n - 1, "instruction_limit")
    check("array_exact", array, 25, 25, "stop_pc", stop="0x80000028",
          expected_mix=ARRAY, last_pc="0x80000024", next_pc="0x80000028")
    check("array_short", array, 24, 24, "instruction_limit", stop="0x80000028",
          expected_mix={**ARRAY, "LW": 4}, last_pc="0x80000020", next_pc="0x80000024")
    check("array_at_entry", array, 1, 0, "stop_pc", stop="0x80000000",
          expected_mix={}, last_pc="N/A", next_pc="0x80000000")
    check("infinite_loop", loop, 10000, 10000, "instruction_limit",
          expected_mix={"JAL": 10000}, last_pc="0x80000000", next_pc="0x80000000")
    check("one_instruction", loop, 1, 1, "instruction_limit",
          expected_mix={"JAL": 1}, next_pc="0x80000000")
    check("mixed_step_run", loop, 7, 7, "instruction_limit",
          commands="step 2\nstep 3\nrun\nstep 1\nquit\n",
          expected_mix={"JAL": 7}, next_pc="0x80000000")

    for flag in ("--max_instructions=0", "--max_instructions=-1", "--stop_pc=0x80000002"):
        bad = subprocess.run([str(sim), flag, str(loop)], cwd=checks, text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=10)
        require(bad.returncode == 1 and "Instructions executed:" not in bad.stdout,
                f"invalid argument accepted: {flag}")
    print("PASS: rejected zero and negative limits and a misaligned stop PC")
    save_csv(logs / "instruction_statistics.csv",
             ["Program", "Instruction", "Count", "Percentage"], mix)
    save_csv(logs / "limit_checks.csv",
             ["Case", "Program", "Limit", "Executed", "Last PC", "Next PC",
              "Stop reason", "Exit code", "Test result"], results)
    print(f"PASS: {len(results)} execution-limit checks and 3 normal instruction profiles")
    print(f"Instruction counts: Hello World={n} | ADD={totals['add']} | Array Sum={totals['array_sum']}")
    print(f"Statistics: {logs / 'instruction_statistics.csv'}")
    print(f"Limit checks: {logs / 'limit_checks.csv'}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: verify_limits.py PROJECT_DIRECTORY LOG_DIRECTORY")
    main(Path(sys.argv[1]).absolute(), Path(sys.argv[2]).absolute())
