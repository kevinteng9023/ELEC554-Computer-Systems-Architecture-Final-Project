// ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
// Copyright 2023 Google LLC
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "sim/riscv_semantic_functions/zicsr_instructions.h"

#include <cstdint>

namespace mpact::sim::codelab {
namespace {
void Set(Instruction *inst, int index, std::uint32_t value) {
  auto *db = inst->Destination(index)->AllocateDataBuffer();
  db->Set<std::uint32_t>(0, value);
  db->Submit();
}
}  // namespace

// Simple storage for the three CSR forms used by the codelab startup code.
// This model does not implement privilege checks or device-specific CSRs.
void RV32ZiCsrs(Instruction *inst) {
  const auto mask = inst->Source(0)->AsUint32(0);
  const auto old = inst->Source(1)->AsUint32(0);
  Set(inst, 0, old);
  Set(inst, 1, old | mask);
}

void RV32ZiCsrwNr(Instruction *inst) {
  Set(inst, 0, inst->Source(0)->AsUint32(0));
}

void RV32ZiCsrsNw(Instruction *inst) {
  Set(inst, 0, inst->Source(0)->AsUint32(0));
}

}  // namespace mpact::sim::codelab
