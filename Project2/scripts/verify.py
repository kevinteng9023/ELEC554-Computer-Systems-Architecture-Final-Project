"""Build and check the ELEC 554 GIM release from one directory."""

import argparse
import csv
from decimal import Decimal
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

import elf_checks
import rv32i_checks
import toolchain
from toolchain import ROOT

COMPILER = ROOT / "compiler"
INPUT = COMPILER / "examples"


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def run(command, log, cwd=ROOT, show=False, progress=False):
    """Save full diagnostics. Print occasional progress on long cold builds."""
    last = time.monotonic()
    with log.open("w") as f:
        with subprocess.Popen([str(arg) for arg in command], cwd=cwd, text=True, errors="replace",
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as proc:
            for line in proc.stdout:
                f.write(line)
                if show or (progress and " PASSED " in line):
                    print(line, end="")
                if progress and line.startswith("[") and time.monotonic() - last > 20:
                    print("  " + line.strip()[:160])
                    f.flush()
                    last = time.monotonic()
            status = proc.wait()
    if status:
        lines = log.read_text().splitlines()
        errors = [x for x in lines if re.search(r"\berror:|^ERROR|^FAIL", x, re.I)]
        print("\n".join(errors[:4] + lines[-12:]), file=sys.stderr)
        raise RuntimeError(f"{command[0]} exited with status {status}. See {log}")


def baseline(out):
    print("Checking the Python dataflow, rectangular tiling and C++ compiler")
    prototype = ROOT / "prototype"
    run([sys.executable, "-m", "unittest", "-v"], out / "python.log", prototype)
    report = (out / "python.log").read_text()
    require(re.search(r"Ran 20 tests\b", report) and report.rstrip().endswith("OK"),
            "The 20 Python tests must all run and pass")
    print("PASS: 20 Python tests")
    for demo in ("demo", "demo_tiled"):
        run([sys.executable, demo + ".py"], out / (demo + ".log"), prototype)
    run(["make", "-C", COMPILER, "check"], out / "compiler.log")
    for line in (out / "compiler.log").read_text().splitlines():
        if any(t in line for t in ("8/8 C++", "hand-written", "regenerated files match")):
            print(line)
    for name in ("traffic.csv", "outputs.csv", "demo.txt"):
        shutil.copyfile(COMPILER / "results" / name, out / name)
    compare_figures(out)


def compare_figures(out):
    """Recalculate all chart values, including savings and pair counts."""
    def rows(name):
        with name.open(newline="") as f:
            return list(csv.DictReader(f))
    traffic = rows(out / "traffic.csv")
    vectors = rows(out / "outputs.csv")
    require(len(traffic) == 8 and len(vectors) == 30, "Expected eight schedules and 30 vectors")
    require(all(r["reference_match"] == "PASS" for r in traffic + vectors), "Reference mismatch")
    actual = {}
    for k in ("1", "2", "4", "8"):
        pair = {r["schedule"]: r for r in traffic if r["K"] == k}
        grouped = {}
        for sched in ("reload", "retention"):
            grouped[sched] = [(v["index"], v["y0"], v["y1"], v["y2"])
                              for v in vectors if v["schedule"] == sched and v["K"] == k]
        require(grouped["reload"] == grouped["retention"] and len(grouped["reload"]) == int(k),
                f"Invalid schedule pair for K={k}")
        values = [Decimal(k)]
        for field in ("instructions", "weight_elements", "total_bytes"):
            r, t = (Decimal(pair[s][field]) for s in ("reload", "retention"))
            values.extend((r, t, (r - t) * 100 / r))
        actual[k] = values + [values[7] - values[8], Decimal(len(grouped["reload"]))]
    table = ROOT / "docs/figures/schedule_comparison.csv"
    expected = rows(table)
    require([row["K"] for row in expected] == list(actual), "Unexpected chart batch sizes")
    for row in expected:
        require([Decimal(n) for n in row.values()] == actual[row["K"]], f"Chart data mismatch at K={row['K']}")
    shutil.copyfile(table, out / table.name)
    print("PASS: all chart data and paired vectors agree for K = 1, 2, 4 and 8")


def bazel(out, binary, jobs):
    print(f"Building MPACT-Sim with Bazel {toolchain.VERSION}, {jobs} jobs and local archives")
    targets = ["//sim:gim_mpact_test", "//sim/other:rv32i_tests"]
    run(toolchain.command(binary, "build", jobs) + ["//sim:gim_mpact", "//sim/other:rv32i_sim"],
        out / "build.log", progress=True)
    run(toolchain.command(binary, "test", jobs) +
        ["--nocache_test_results", "--test_output=errors"] + targets,
        out / "bazel_tests.log", progress=True)
    logs = ROOT / "bazel-testlogs/sim"
    for target in ("gim_mpact_test", "other/rv32i_test", "other/instruction_limit_test",
                   "other/array_sum_test", "riscv_bin_decoder/add_decode_test",
                   "riscv_full_decoder/add_integrated_test", "riscv_semantic_functions/add_execute_test"):
        text = (logs / target / "test.log").read_text()
        require("PASS" in text, f"No successful output for {target}")
        (out / (Path(target).name + ".log")).write_text(text)
        if target == "gim_mpact_test":
            for line in text.splitlines():
                if line.startswith("PASS:"):
                    print(line)
    print("PASS: 7/7 Bazel test targets on the combined simulator")


def experiments(out):
    app = ROOT / "bazel-bin/sim/gim_mpact"
    sim = ROOT / "bazel-bin/sim/other/rv32i_sim"
    print("Checking RV32I execution and the shared instruction budget")
    rv32i_checks.verify(ROOT, sim, out)
    print("Running the seven GIM opcodes")
    linear = ROOT / "examples/linear.gim"
    run([app, "demo", linear, INPUT / "demo.txt"], out / "linear_trace.txt", show=True)
    run([app, "assemble", linear], out / "linear.inc")
    for schedule in ("retention", "reload"):
        run([app, "run", schedule, INPUT / "demo.gim", INPUT / "demo.txt"],
            out / f"k2_{schedule}.trace.txt")
        run([app, "compile", schedule, INPUT / "demo.gim"], out / f"k2_{schedule}.inc")
    run([app, "sweep", INPUT / "batch8.txt", out], out / "sweep.txt", show=True)
    for name in ("traffic.csv", "outputs.csv"):
        require((out / name).read_bytes() == (out / ("mpact_" + name)).read_bytes(),
                f"Simulator and compiler disagree on {name}")
    print("PASS: both MPACT-Sim CSV files match the C++ model byte for byte")
    print("Executing three mixed RV32I/GIM ELFs and one negative control")
    elf_checks.verify(sim, out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--quick", action="store_true", help="check the Python and C++ models only")
    parser.add_argument("--offline", action="store_true", help="never download the Bazel executable")
    parser.add_argument("--jobs", type=int, default=4, help="Bazel parallel jobs (default 4)")
    args = parser.parse_args()
    require(args.jobs > 0, "--jobs must be positive")
    require(sys.version_info >= (3, 8), "Use Python 3.8 or later")
    os.environ["LC_ALL"] = "C"
    os.environ["PYTHONUTF8"] = "1"
    required = ["make", "g++", "cmp", "grep", "sh"]
    if not args.quick:
        required.extend(["gcc", "clang", "ld.lld", "readelf"])
        require(not re.search(r"[\s:]", str(ROOT)), "Extract into a Linux path without spaces or colons.")
    missing = [tool for tool in required if not shutil.which(tool)]
    require(not missing, "Missing tools " + ", ".join(missing) + ". See README.md for Ubuntu setup.")
    if not args.quick:
        toolchain.check_archives()
        binary = toolchain.tool(args.offline)
    folder = ROOT / "results"
    folder.mkdir(exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="quick-" if args.quick else "run-", dir=folder))
    print(f"Run directory: {out}")
    baseline(out)
    if args.quick:
        message = "PASS: quick verification complete (MPACT-Sim skipped)"
    else:
        bazel(out, binary, args.jobs)
        experiments(out)
        message = "PASS: Project 2 GIM verification complete"
    (out / "status.txt").write_text(message + "\n")
    print(message)
    print(f"Results: {out}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.SubprocessError, KeyError, ValueError) as exc:
        sys.exit(f"FAIL: {exc}")
