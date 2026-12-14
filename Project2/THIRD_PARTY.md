# Source and dependency notes

## Simulator sources

The Bazel workspace, RV32I decoder infrastructure, execution state and debug interfaces derive from Google's [MPACT-Sim codelabs](https://github.com/google/mpact-sim-codelabs/tree/a94e8a401f81b3aec03fe4327dfbce407a6e429b) at revision `a94e8a401f81b3aec03fe4327dfbce407a6e429b`. The upstream [Apache License 2.0](LICENSE) and copyright headers are included. The file `sim/other/hello_rv32i.elf` is the codelab's RV32I Hello World guest fixture. The guest runs under the simulator.

ELEC 554 changes include the RV32I instruction implementations, operand handling, execution limits, statistics, GIM instruction definitions and semantics, compiler integration and tests. The standalone layout uses `//sim` and `//compiler` in one Bazel workspace. The runtime has no dependency on a separate course repository. The GIM instruction encoding is a project design.

## Build inputs

[The archive manifest](third_party/archives.tsv) records each original archive name, SHA-256 digest and source URL. The 16 unmodified files under `third_party/dist/` are input distributions for Bazel. They retain their original notices. The verification script checks each file before compiling. The Bazel workspace uses the original dependency declarations and their pinned hashes.

| Component | Revision or version |
|---|---|
| Google MPACT-RISC-V | `d56ccd7b7ad310c32f0200bc51c022f435e00353` |
| Google MPACT-Sim | `07b997e11d6aafeb3839f5085708907b03a98e64` |
| Abseil C++, Protobuf, RE2 | 20240116.1, 27.0, 2023-11-01 |
| ELFIO, zlib | 3.9, 1.2.13 |
| ANTLR tool and C++ runtime | 4.13.1, with [ANTLR license](third_party/ANTLR-LICENSE.txt) |
| Bazel rules and tooling | rules_cc, rules_java, rules_license, rules_pkg, rules_python, bazel-skylib and the coverage output generator at the versions in the manifest |

## Bazel

The build script uses [Bazel 7.1.2](https://releases.bazel.build/7.1.2/release/bazel-7.1.2-linux-x86_64). The executable is a host tool and is omitted from the submission. On Linux x86-64 the script can download it once and validates the SHA-256 digest `0a96c4f0a121417e0aad666a3a3a1ef1d72de388463f9f4ddbb496b52e1a0232` before installation in the user's cache. The [Bazel component notices](third_party/Bazel-LICENSES.txt) come from `bazel license`, with machine-specific directory prefixes removed. The [Bazel source release](https://github.com/bazelbuild/bazel/releases/tag/7.1.2) is also available.
