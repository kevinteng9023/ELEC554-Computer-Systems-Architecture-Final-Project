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

# riscv_full_decoder codelab project

package(
    default_applicable_licenses = ["//:license"],
    default_visibility = ["//visibility:public"],
)

cc_library(
    name = "riscv32i_decoder",
    srcs = [
        "riscv32_decoder.cc",
        "riscv32i_encoding.cc",
    ],
    hdrs = [
        "riscv32_decoder.h",
        "riscv32i_encoding.h",
    ],
    # ELEC 554: use the two locally generated decoders.
    deps = [
        "//sim/other:riscv_simple_state",
        "//sim/riscv_bin_decoder:riscv32i_bin_fmt",
        "//sim/riscv_isa_decoder:riscv32i_isa",
        "@com_google_absl//absl/strings",
        "@com_google_mpact-sim//mpact/sim/generic:arch_state",
        "@com_google_mpact-sim//mpact/sim/generic:core",
        "@com_google_mpact-sim//mpact/sim/generic:instruction",
        "@com_google_mpact-sim//mpact/sim/util/memory",
    ],
)

cc_test(
    name = "add_integrated_test",
    size = "small",
    srcs = ["add_integrated_test.cc"],
    deps = [
        ":riscv32i_decoder",
        "//sim/other:riscv_simple_state",
        "//sim/riscv_isa_decoder:riscv32i_isa",
        "@com_google_mpact-sim//mpact/sim/generic:core",
        "@com_google_mpact-sim//mpact/sim/generic:instruction",
    ],
)
