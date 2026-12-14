"""Build the local RV32I MPACT-Sim simulator and verify instruction behavior."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

import toolchain
from toolchain import ROOT

SIM = ROOT / "bazel-bin/other/rv32i_sim"
TARGETS = [
    "other/rv32i_test", "other/array_sum_test", "other/instruction_limit_test",
    "riscv_bin_decoder/add_decode_test", "riscv_full_decoder/add_integrated_test",
    "riscv_semantic_functions/add_execute_test",
]
MODULES = {
    "//riscv_isa_decoder:riscv32i_isa",
    "//riscv_bin_decoder:riscv32i_bin_fmt",
    "//riscv_full_decoder:riscv32i_decoder",
    "//riscv_semantic_functions:riscv32i",
}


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


def check_dependencies(binary, out):
    args = toolchain.launch(binary) + [
        "query", "--color=no", "--noimplicit_deps", "--repository_disable_download",
        f"--distdir={toolchain.DIST}", "deps(//other:rv32i_sim)",
    ]
    with (out / "deps.txt").open("w") as dst, (out / "query.log").open("w") as log:
        result = subprocess.run(args, cwd=ROOT, stdout=dst, stderr=log)
    require(result.returncode == 0, f"Dependency query failed. See {out / 'query.log'}")
    deps = (out / "deps.txt").read_text().splitlines()
    local = sorted(d for d in deps if d.startswith("//riscv_"))
    (out / "codelab-deps.txt").write_text("\n".join(local) + "\n")
    missing = sorted(MODULES.difference(local))
    require(not missing, f"Missing local dependencies {missing}")
    require(not any("/solution:" in d for d in deps), "A tutorial solution target was linked")
    print("PASS: all four local decoder and semantic modules are linked")


def programs(out):
    run(["bash", "build_tests.sh"], out / "guest_build.log")
    for name in ("hello", "add", "array_sum"):
        command = [str(SIM), f"--output_dir={out}"]
        commands = None
        if name == "hello":
            command.append(str(ROOT / "other/hello_rv32i.elf"))
        else:
            command.extend(["-i", str(ROOT / f"build/{name}.elf")])
            commands = (ROOT / f"tests/{name}.cmd").read_text()
        result = subprocess.run(command, input=commands, text=True, timeout=60,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=out)
        log = out / f"{name}.log"
        log.write_text(result.stdout)
        require(result.returncode == 0, f"{name} failed. See {log}")
    run([sys.executable, "scripts/check_traces.py", out, "tests/coverage_template.csv"],
        out / "traces.log", show=True)
    run([sys.executable, "other/verify_limits.py", ROOT, out],
        out / "limit_verification.log", show=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="require a local Bazel executable")
    parser.add_argument("--jobs", type=int, default=4, help="Bazel jobs (default 4)")
    args = parser.parse_args()
    require(args.jobs > 0, "--jobs must be positive")
    require(sys.version_info >= (3, 8), "Use Python 3.8 or later")
    os.environ["LC_ALL"] = "C"
    os.environ["PYTHONUTF8"] = "1"
    require(not re.search(r"[\s:]", str(ROOT)), "Use a Linux path without spaces or colons.")
    required = ["gcc", "g++", "clang", "ld.lld", "readelf", "grep", "bash"]
    missing = [name for name in required if not shutil.which(name)]
    require(not missing, "Missing tools " + ", ".join(missing) + ". See README.md for setup.")
    toolchain.check_archives()
    binary = toolchain.tool(args.offline)
    folder = ROOT / "results"
    folder.mkdir(exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="run-", dir=folder))
    print(f"Run directory: {out}")
    with (out / "environment.log").open("w") as f:
        for prog in (binary, "clang", "g++", sys.executable):
            subprocess.run([str(prog), "--version"], stdout=f, stderr=subprocess.STDOUT, check=True)
    print(f"Building the RV32I simulator with Bazel {toolchain.VERSION} and {args.jobs} jobs")
    run(toolchain.command(binary, "build", args.jobs) + ["//other:rv32i_sim"],
        out / "build.log", progress=True)
    check_dependencies(binary, out)
    run(toolchain.command(binary, "test", args.jobs) +
        ["--nocache_test_results", "--test_output=errors", "//other:rv32i_tests"],
        out / "suite.log", progress=True)
    for name in TARGETS:
        log = ROOT / "bazel-testlogs" / name / "test.log"
        require("PASS" in log.read_text(), f"Missing passing output for {name}")
        shutil.copyfile(log, out / (Path(name).name + ".log"))
    print("PASS: 6/6 RV32I Bazel test targets")
    programs(out)
    message = "PASS: Project 1 RV32I verification complete"
    (out / "status.txt").write_text(message + "\n")
    print(message)
    print(f"Results: {out}")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, OSError, subprocess.SubprocessError) as exc:
        sys.exit(f"FAIL: {exc}")
