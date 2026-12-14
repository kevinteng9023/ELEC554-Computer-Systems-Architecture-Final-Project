# ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
# Copyright 2023 Google LLC
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Semantic functions for the MPACT-Sim codelab

package(
    default_applicable_licenses = ["//:license"],
    default_visibility = ["//visibility:public"],
)

cc_library(
    name = "riscv32i",
    srcs = [
        "rv32i_instructions.cc",
        "gim_semantics.cc",
        "zicsr_instructions.cc",
    ],
    hdrs = [
        "rv32i_instructions.h",
        "gim_semantics.h",
        "zicsr_instructions.h",
    ],
    copts = ["-O3"],
    deps = [
        "//sim:core",
        "//sim/other:riscv_simple_state",
        "@com_google_mpact-sim//mpact/sim/generic:arch_state",
        "@com_google_mpact-sim//mpact/sim/generic:core",
        "@com_google_mpact-sim//mpact/sim/generic:instruction",
        "@com_google_mpact-sim//mpact/sim/util/memory",
    ],
)

# ELEC 554: test ADD through the local decoder and generated semantic binding.
cc_test(
    name = "add_execute_test",
    size = "small",
    srcs = ["add_execute_test.cc"],
    deps = [
        "//sim/other:riscv_simple_state",
        "//sim/riscv_full_decoder:riscv32i_decoder",
        "//sim/riscv_isa_decoder:riscv32i_isa",
        "@com_google_mpact-sim//mpact/sim/generic:core",
        "@com_google_mpact-sim//mpact/sim/generic:decode_cache",
        "@com_google_mpact-sim//mpact/sim/generic:instruction",
    ],
)
