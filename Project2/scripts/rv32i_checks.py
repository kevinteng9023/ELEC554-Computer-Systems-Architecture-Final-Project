#!/usr/bin/env python3
"""Cross-check the simulator's counters and test instruction limits on real ELFs."""

import csv
import re
import subprocess
from collections import Counter
from elf_checks import build_elf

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


def check_traces(logs):
    def read(name):
        return (logs / name).read_text(errors="replace")

    def trace(name, expected):
        text = read(name)
        pairs = re.findall(r"\b(pc|x\d+)\s*=\s*(?:0x)?([0-9a-f]+)\s*$", text, re.I | re.M)
        actual = [(reg.lower(), int(val, 16)) for reg, val in pairs]
        require(actual == expected, f"{name} register trace differs. Observed {actual}")
        return text

    require("Hello World" in read("hello.log"), "Hello World output")
    trace("add.log", [
        ("pc", 0x80000000), ("x3", 12), ("pc", 0x80000004),
        ("x4", 12), ("x5", 0), ("pc", 0x80000010)])
    array = trace("array_sum.log", [
        ("pc", 0x80000000), ("x5", 0x80001000), ("x6", 4), ("x7", 0),
        ("pc", 0x8000000c), ("x7", 1), ("pc", 0x80000020), ("x6", 0),
        ("x7", 10), ("pc", 0x80000028), ("x5", 0x80001010), ("x10", 10)])
    require(re.search(r"\[(?:0x)?80001010\]\s*=\s*(?:0x)?0*a\s*$", array, re.I | re.M),
            "Array Sum memory result")
    cases = re.findall(r"^PASS (T\d+) ([A-Z]+) (.+)$", read("rv32i_test.log"), re.M)
    require([i for i, _, _ in cases] == [f"T{i:02d}" for i in range(1, 71)],
            "Expected directed tests T01 through T70")
    groups = {}
    for number, op, state in cases:
        groups.setdefault(op, []).append((number, state))
    require(len(groups) == 40, "Expected 40 distinct RV32I mnemonics")
    rows = [(op, ", ".join(i for i, _ in items), " | ".join(s for _, s in items), "PASS")
            for op, items in groups.items()]
    save_csv(logs / "RV32I_coverage.csv", ["Mnemonic", "Test ID", "State", "Status"], rows)
    print("PASS: RV32I 40/40 instructions, 70 directed cases, Hello World, ADD and Array Sum")


def verify(root, sim, logs):
    src = root / "examples/rv32i"
    hello = root / "sim/other/hello_rv32i.elf"
    array = logs / "array_sum.elf"
    checks = logs / "limits"
    checks.mkdir()
    loop = checks / "infinite_loop.elf"
    build_elf(src / "infinite_loop.S", loop)
    for name in ("hello", "add", "array_sum"):
        args = [str(sim), f"--output_dir={logs}"]
        commands = None
        if name == "hello":
            args.append(str(hello))
        else:
            program = logs / (name + ".elf")
            build_elf(src / (name + ".S"), program)
            commands = (src / (name + ".cmd")).read_text()
            args.extend(["-i", str(program)])
        p = subprocess.run(args, input=commands, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, timeout=30, text=True)
        (logs / (name + ".log")).write_text(p.stdout)
        require(p.returncode == 0, f"{name} execution failed. See {name}.log")
    check_traces(logs)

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
