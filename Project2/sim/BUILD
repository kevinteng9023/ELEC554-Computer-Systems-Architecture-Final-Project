# ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
package(default_visibility = ["//visibility:public"])

cc_library(
    name = "core",
    hdrs = ["core.h"],
)

cc_library(
    name = "frontend",
    srcs = ["frontend.cc"],
    hdrs = ["frontend.h"],
    deps = ["//compiler:compiler", ":core"],
)

cc_library(
    name = "runner",
    srcs = ["runner.cc"],
    hdrs = ["runner.h"],
    deps = [
        "//compiler:compiler",
        ":core",
        ":frontend",
        "//sim/other:rv32i_top",
        "//sim/other:riscv_simple_state",
        "//sim/riscv_isa_decoder:riscv32i_isa",
        "@com_google_mpact-sim//mpact/sim/generic:instruction",
    ],
)

cc_binary(
    name = "gim_mpact",
    srcs = ["main.cc"],
    deps = ["//compiler:compiler", ":core", ":frontend", ":runner"],
)

cc_test(
    name = "gim_mpact_test",
    size = "small",
    srcs = ["test.cc"],
    deps = [
        "//compiler:compiler",
        ":core",
        ":frontend",
        ":runner",
        "//sim/other:rv32i_top",
        "//sim/other:riscv_simple_state",
        "//sim/riscv_bin_decoder:riscv32i_bin_fmt",
        "//sim/riscv_isa_decoder:riscv32i_isa",
        "@com_google_mpact-sim//mpact/sim/generic:instruction",
    ],
)
