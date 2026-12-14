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

#include "sim/riscv_full_decoder/riscv32_decoder.h"

#include <cstdint>

namespace mpact::sim::codelab {

// ELEC 554, Exercise 1. Reuse one word-sized buffer for synchronous fetches.
RiscV32Decoder::RiscV32Decoder(riscv::RiscVState *state,
                               util::MemoryInterface *memory)
    : memory_(memory),
      isa_(state, &factory_),
      encoding_(state),
      fetch_buffer_(state->db_factory()->Allocate<std::uint32_t>(1)) {}

RiscV32Decoder::~RiscV32Decoder() { fetch_buffer_->DecRef(); }

generic::Instruction *RiscV32Decoder::DecodeInstruction(std::uint64_t address) {
  memory_->Load(address, fetch_buffer_, nullptr, nullptr);
  encoding_.ParseInstruction(fetch_buffer_->Get<std::uint32_t>(0));

  // The ISA decoder attaches operands and the semantic function. An unknown
  // word selects the default illegal instruction defined in riscv32i.isa.
  return isa_.Decode(address, &encoding_);
}

}  // namespace mpact::sim::codelab
