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

#ifndef MPACT_SIM_CODELABS_SEMANTIC_FUNCTIONS_RV32I_INSTRUCTIONS_H_
#define MPACT_SIM_CODELABS_SEMANTIC_FUNCTIONS_RV32I_INSTRUCTIONS_H_

#include "mpact/sim/generic/instruction.h"

// This file contains the declarations of the instruction semantic functions
// for the RiscV 32i instructions.

namespace mpact {
namespace sim {
namespace codelab {

using ::mpact::sim::generic::Instruction;

//
// All semantic functions must have the signature void(Instruction *).
//

// For the following, source operand 0 refers to the register specified in rs1,
// and source operand 1 refers to either the register specified in rs2, or the
// immediate. Destination operand 0 refers to the register specified in rd.

// Register and immediate ALU operations.
void RV32IAdd(Instruction *instruction);
void RV32ISub(Instruction *instruction);
void RV32ISll(Instruction *instruction);
void RV32ISlt(Instruction *instruction);
void RV32ISltu(Instruction *instruction);
void RV32IXor(Instruction *instruction);
void RV32ISrl(Instruction *instruction);
void RV32ISra(Instruction *instruction);
void RV32IOr(Instruction *instruction);
void RV32IAnd(Instruction *instruction);

// Source 0 holds the upper immediate shifted left by 12.
void RV32ILui(Instruction *instruction);
void RV32IAuipc(Instruction *instruction);

// Branches read rs1, rs2 and the signed offset. Destination 0 is PC.
void RV32IBeq(Instruction *instruction);
void RV32IBne(Instruction *instruction);
void RV32IBlt(Instruction *instruction);
void RV32IBge(Instruction *instruction);
void RV32IBltu(Instruction *instruction);
void RV32IBgeu(Instruction *instruction);

// Jumps also write the link address to destination 1.
void RV32IJal(Instruction *instruction);
void RV32IJalr(Instruction *instruction);

// Store sources are the base register, offset and value.
void RV32ISb(Instruction *instruction);
void RV32ISh(Instruction *instruction);
void RV32ISw(Instruction *instruction);

// Load parents read the address. Each child writes its destination.
void RV32ILb(Instruction *instruction);
void RV32ILbChild(Instruction *instruction);
void RV32ILh(Instruction *instruction);
void RV32ILhChild(Instruction *instruction);
void RV32ILw(Instruction *instruction);
void RV32ILwChild(Instruction *instruction);
void RV32ILbu(Instruction *instruction);
void RV32ILbuChild(Instruction *instruction);
void RV32ILhu(Instruction *instruction);
void RV32ILhuChild(Instruction *instruction);

// Ordering, environment and illegal instruction handling.
void RV32IFence(Instruction *instruction);
void RV32IEcall(Instruction *instruction);
void RV32IEbreak(Instruction *instruction);
void RV32IllegalInstruction(Instruction *instruction);

}  // namespace codelab
}  // namespace sim
}  // namespace mpact

#endif  // MPACT_SIM_CODELABS_SEMANTIC_FUNCTIONS_RV32I_INSTRUCTIONS_H_
