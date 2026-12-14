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

#ifndef MPACT_SIM_CODELABS_FULL_DECODER_RISCV32I_ENCODING_H_
#define MPACT_SIM_CODELABS_FULL_DECODER_RISCV32I_ENCODING_H_

#include <cstdint>

#include "sim/other/riscv_simple_state.h"
#include "sim/riscv_isa_decoder/riscv32i_decoder.h"
#include "sim/riscv_isa_decoder/riscv32i_enums.h"

namespace mpact::sim::codelab {

// ELEC 554, Exercise 2. The binary decoder selects the opcode. The generated
// ISA decoder then requests operands by their names in the .isa file.
class RiscV32IEncoding final : public RiscV32IEncodingBase {
 public:
  explicit RiscV32IEncoding(riscv::RiscVState *state) : state_(state) {}
  void ParseInstruction(std::uint32_t word);

  OpcodeEnum GetOpcode(SlotEnum, int) override { return opcode_; }
  SourceOperandInterface *GetSource(SlotEnum, int, OpcodeEnum,
                                    SourceOpEnum op, int) override;
  DestinationOperandInterface *GetDestination(SlotEnum, int, OpcodeEnum,
                                              DestOpEnum op, int,
                                              int latency) override;

  // No predicates, resource reservations or variable latencies in this model.
  PredicateOperandInterface *GetPredicate(SlotEnum, int, OpcodeEnum,
                                          PredOpEnum) override {
    return nullptr;
  }
  ResourceOperandInterface *GetSimpleResourceOperand(
      SlotEnum, int, OpcodeEnum, SimpleResourceVector &, int) override {
    return nullptr;
  }
  ResourceOperandInterface *GetComplexResourceOperand(
      SlotEnum, int, OpcodeEnum, ComplexResourceEnum, int, int) override {
    return nullptr;
  }
  int GetLatency(SlotEnum, int, OpcodeEnum, DestOpEnum, int) override {
    return 0;
  }

 private:
  SourceOperandInterface *ReadRegister(unsigned index);
  riscv::RV32Register *CsrRegister();

  riscv::RiscVState *state_;
  std::uint32_t word_ = 0;
  OpcodeEnum opcode_ = OpcodeEnum::kNone;
};

}  // namespace mpact::sim::codelab

#endif  // MPACT_SIM_CODELABS_FULL_DECODER_RISCV32I_ENCODING_H_
