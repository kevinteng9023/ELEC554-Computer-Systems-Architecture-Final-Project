// ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
/*
 * Copyright 2023 Google LLC
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef MPACT_SIM_CODELABS_FULL_DECODER_RISCV32_DECODER_H_
#define MPACT_SIM_CODELABS_FULL_DECODER_RISCV32_DECODER_H_

#include <cstdint>
#include <memory>

#include "mpact/sim/generic/data_buffer.h"
#include "mpact/sim/generic/decoder_interface.h"
#include "mpact/sim/generic/instruction.h"
#include "mpact/sim/util/memory/memory_interface.h"
#include "sim/other/riscv_simple_state.h"
#include "sim/riscv_full_decoder/riscv32i_encoding.h"
#include "sim/riscv_isa_decoder/riscv32i_decoder.h"

namespace mpact::sim::codelab {

// ELEC 554, Exercise 1. The generated ISA has a single instruction slot.
class RiscV32IsaFactory final : public RiscV32IInstructionSetFactory {
 public:
  std::unique_ptr<Riscv32Slot> CreateRiscv32Slot(ArchState *state) override {
    return std::make_unique<Riscv32Slot>(state);
  }
};

class RiscV32Decoder final : public generic::DecoderInterface {
 public:
  RiscV32Decoder(riscv::RiscVState *state, util::MemoryInterface *memory);
  ~RiscV32Decoder() override;
  RiscV32Decoder(const RiscV32Decoder &) = delete;
  RiscV32Decoder &operator=(const RiscV32Decoder &) = delete;

  // The caller owns one reference to the returned instruction.
  generic::Instruction *DecodeInstruction(std::uint64_t address) override;

 private:
  util::MemoryInterface *memory_;  // Borrowed from the simulator.
  RiscV32IsaFactory factory_;
  RiscV32IInstructionSet isa_;
  RiscV32IEncoding encoding_;
  generic::DataBuffer *fetch_buffer_;
};

}  // namespace mpact::sim::codelab

#endif  // MPACT_SIM_CODELABS_FULL_DECODER_RISCV32_DECODER_H_
