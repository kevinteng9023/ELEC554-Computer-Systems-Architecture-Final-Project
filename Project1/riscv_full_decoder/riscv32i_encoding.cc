// ELEC 554 modifications implement and verify the RV32I simulator.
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

#include "riscv_full_decoder/riscv32i_encoding.h"

#include <cstdint>

#include "absl/strings/str_cat.h"
#include "mpact/sim/generic/devnull_operand.h"
#include "mpact/sim/generic/immediate_operand.h"
#include "other/riscv_register.h"
#include "riscv_bin_decoder/riscv32i_bin_decoder.h"

namespace mpact::sim::codelab {

using riscv::RV32Register;
using riscv::RiscVState;

void RiscV32IEncoding::ParseInstruction(std::uint32_t word) {
  word_ = word;
  opcode_ = DecodeRiscVInst32(word);
}

// ELEC 554: retain a handle to the register so a cached instruction sees
// the current contents on each execution. x0 always supplies a literal zero.
SourceOperandInterface *RiscV32IEncoding::ReadRegister(unsigned index) {
  if (index == 0) return new generic::ImmediateOperand<std::uint32_t>(0, "x0");
  auto name = absl::StrCat(RiscVState::kXregPrefix, index);
  return state_->GetRegister<RV32Register>(name).first->CreateSourceOperand();
}

// Keep the starter CSR operands separate from the integer registers.
// These are simple backing registers, without privileged CSR side effects.
RV32Register *RiscV32IEncoding::CsrRegister() {
  const auto name = absl::StrCat("csr", word_ >> 20);
  return state_->GetRegister<RV32Register>(name).first;
}

SourceOperandInterface *RiscV32IEncoding::GetSource(
    SlotEnum, int, OpcodeEnum opcode, SourceOpEnum op, int) {
  switch (op) {
    case SourceOpEnum::kRs1:
      return ReadRegister(inst32_format::ExtractRs1(word_));
    case SourceOpEnum::kRs2:
      return ReadRegister(inst32_format::ExtractRs2(word_));
    case SourceOpEnum::kImm12:
      if (opcode == OpcodeEnum::kFence) {
        return new generic::ImmediateOperand<std::uint32_t>(word_ >> 20);
      }
      return new generic::ImmediateOperand<std::int32_t>(
          i_type::ExtractImm12(word_));
    case SourceOpEnum::kShamt:
      return new generic::ImmediateOperand<std::uint32_t>(
          r_type::ExtractRs2(word_));
    case SourceOpEnum::kJimm20:
      return new generic::ImmediateOperand<std::int32_t>(
          j_type::ExtractJumpOffset(word_));
    case SourceOpEnum::kUimm20: {
      // LUI consumes the shifted value but displays the original 20 bits.
      const std::uint32_t upper = u_type::ExtractUimm20(word_);
      return new generic::ImmediateOperand<std::uint32_t>(
          upper << 12, absl::StrCat("0x", absl::Hex(upper)));
    }
    case SourceOpEnum::kBimm12:
      return new generic::ImmediateOperand<std::int32_t>(
          b_type::ExtractBranchOffset(word_));
    case SourceOpEnum::kSimm12:
      return new generic::ImmediateOperand<std::int32_t>(
          s_type::ExtractStoreOffset(word_));
    case SourceOpEnum::kCsr:
      return CsrRegister()->CreateSourceOperand();
    default:
      return nullptr;
  }
}

DestinationOperandInterface *RiscV32IEncoding::GetDestination(
    SlotEnum, int, OpcodeEnum, DestOpEnum op, int, int latency) {
  switch (op) {
    case DestOpEnum::kRd: {
      const unsigned rd = inst32_format::ExtractRd(word_);
      // Keep destination 0 present even when its result is discarded.
      if (rd == 0) {
        return new generic::DevNullOperand<std::uint32_t>(state_, {1}, "x0");
      }
      auto name = absl::StrCat(RiscVState::kXregPrefix, rd);
      auto *reg = state_->GetRegister<RV32Register>(name).first;
      return reg->CreateDestinationOperand(latency);
    }
    case DestOpEnum::kNextPc:
      // RV32ITop detects a taken branch by a new data buffer on pc.
      return state_->GetRegister<RV32Register>(RiscVState::kPcName)
          .first->CreateDestinationOperand(latency);
    case DestOpEnum::kCsr:
      return CsrRegister()->CreateDestinationOperand(latency);
    default:
      return nullptr;
  }
}

}  // namespace mpact::sim::codelab
