"""Validate guest traces and report coverage from the executed cases."""

import csv
from pathlib import Path
import re
import sys

logs, template = map(Path, sys.argv[1:])
def read(name):
    return (logs / name).read_text(errors="replace")

def require(condition, message):
    if not condition:
        raise SystemExit(f"FAIL: {message}\nLogs: {logs}")

def trace(name, expected):
    text = read(name)
    pairs = re.findall(r"\b(pc|x\d+)\s*=\s*(?:0x)?([0-9a-f]+)\s*$", text, re.I | re.M)
    actual = [(reg.lower(), int(val, 16)) for reg, val in pairs]
    require(actual == expected, f"{name} register trace differs. Observed {actual}")
    return text

require("Hello World" in read("hello.log"), "missing Hello World")
trace("add.log", [
    ("pc", 0x80000000), ("x3", 12), ("pc", 0x80000004),
    ("x4", 12), ("x5", 0), ("pc", 0x80000010)])
array = trace("array_sum.log", [
    ("pc", 0x80000000), ("x5", 0x80001000), ("x6", 4), ("x7", 0),
    ("pc", 0x8000000c), ("x7", 1), ("pc", 0x80000020), ("x6", 0),
    ("x7", 10), ("pc", 0x80000028), ("x5", 0x80001010), ("x10", 10)])
require(re.search(r"\[(?:0x)?80001010\]\s*=\s*(?:0x)?0*a\s*$", array, re.I | re.M),
        "memory[0x80001010] did not contain 10")

test = read("rv32i_test.log")
cases = re.findall(r"^PASS (T\d+) ([A-Z]+) (.+)$", test, re.M)
require([i for i, _, _ in cases] == [f"T{i:02d}" for i in range(1, 71)],
        "expected all directed cases T01 through T70")
groups = {}
for case_id, op, state in cases:
    groups.setdefault(op, []).append((case_id, state))
require(len(groups) == 40, f"observed {len(groups)} distinct mnemonics")

# Populate a fresh copy of the coverage worksheet on every run.
rows = [{"Mnemonic": op} for op in groups]
if template.is_file():
    with template.open(encoding="utf-8-sig", newline="") as src:
        sheet = list(csv.DictReader(src))
    if len(sheet) == 40 and {r.get("Mnemonic") for r in sheet} == set(groups):
        rows = sheet
    else:
        print("Coverage template mismatch. Using the 40 tested mnemonics.")
for row in rows:
    results = groups[row["Mnemonic"]]
    row["Team implementation / origin"] = "Local MPACT-Sim codelab modules (codelab-deps.txt)"
    row["Test ID"] = ", ".join(i for i, _ in results)
    row["Actual state or log"] = " | ".join(f"{i} {s}" for i, s in results)
    row["Status"] = "PASS"
with (logs / "RV32I_coverage.csv").open("x", encoding="utf-8-sig", newline="") as dst:
    writer = csv.DictWriter(dst, fieldnames=rows[0].keys())
    writer.writeheader()
    writer.writerows(rows)
print(f"PASS: RV32I {len(groups)}/40 instructions, {len(cases)} directed cases")
print("PASS: Hello World | ADD x3=12 | Array Sum x10=10, memory[0x80001010]=10")
print(f"Coverage: {logs / 'RV32I_coverage.csv'}")
