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

#include "sim/riscv_semantic_functions/rv32i_instructions.h"

#include <cstdint>

#include "mpact/sim/generic/data_buffer.h"
#include "sim/other/riscv_simple_state.h"

namespace mpact::sim::codelab {
namespace {
using Word = std::uint32_t;
using riscv::RiscVState;

RiscVState *State(Instruction *inst) {
  return static_cast<RiscVState *>(inst->state());
}
Word Src(Instruction *inst, int index) {
  return inst->Source(index)->AsUint32(0);
}
Word Pc(Instruction *inst) {
  return static_cast<Word>(inst->address());
}

// A new buffer signals a PC redirect to RV32ITop. The decoder supplies
// a discard destination for x0, including a load or jump to x0.
void Write(Instruction *inst, Word value, int dest = 0) {
  auto *db = inst->Destination(dest)->AllocateDataBuffer();
  db->Set<Word>(0, value);
  db->Submit();
}

// Flipping the sign bit maps signed order to unsigned order.
bool SignedLess(Word a, Word b) {
  return (a ^ 0x80000000u) < (b ^ 0x80000000u);
}
Word ArithmeticRight(Word value, Word amount) {
  const Word n = amount & 31u;
  // Complementing a logical shift fills the high bits with ones.
  return (value >> 31) ? ~(~value >> n) : value >> n;
}

bool CheckAlignment(Instruction *inst, Word address, Word size, Word cause) {
  if ((address & (size - 1)) == 0) return true;
  State(inst)->Trap(false, address, cause, Pc(inst), inst);
  return false;
}

void Branch(Instruction *inst, bool take) {
  if (!take) return;  // The top level performs the ordinary PC increment.
  const Word target = Pc(inst) + Src(inst, 2);
  if (CheckAlignment(inst, target, 4, 0)) Write(inst, target);
}

void Jump(Instruction *inst, Word target) {
  if (!CheckAlignment(inst, target, 4, 0)) return;
  // Compute the target before writing rd in case JALR has rd == rs1.
  Write(inst, Pc(inst) + 4, 1);
  Write(inst, target);
}

template <typename T>
void Store(Instruction *inst) {
  const Word address = Src(inst, 0) + Src(inst, 1);
  if (!CheckAlignment(inst, address, sizeof(T), 6)) return;
  auto *data = State(inst)->db_factory()->Allocate<T>(1);
  data->template Set<T>(0, static_cast<T>(Src(inst, 2)));
  State(inst)->StoreMemory(inst, address, data);
  data->DecRef();
}

template <typename T>
void Load(Instruction *inst) {
  const Word address = Src(inst, 0) + Src(inst, 1);
  if (!CheckAlignment(inst, address, sizeof(T), 4)) return;
  auto *data = State(inst)->db_factory()->Allocate<T>(1);
  data->set_latency(0);
  // LoadContext owns the buffer while the memory system invokes the child.
  auto *context = new riscv::LoadContext(data);
  State(inst)->LoadMemory(inst, address, data, inst->child(), context);
  context->DecRef();
}

template <typename T>
void LoadChild(Instruction *inst) {
  auto *context = static_cast<riscv::LoadContext *>(inst->context());
  // Reading a signed byte/halfword before conversion sign-extends it.
  Write(inst, static_cast<Word>(context->value_db->Get<T>(0)));
}
}  // namespace

// Register and immediate forms share handlers. The encoding layer has
// already sign-extended the I-type immediate, including the one for SLTIU.
void RV32IAdd(Instruction *i) { Write(i, Src(i, 0) + Src(i, 1)); }
void RV32ISub(Instruction *i) { Write(i, Src(i, 0) - Src(i, 1)); }
void RV32IXor(Instruction *i) { Write(i, Src(i, 0) ^ Src(i, 1)); }
void RV32IOr(Instruction *i) { Write(i, Src(i, 0) | Src(i, 1)); }
void RV32IAnd(Instruction *i) { Write(i, Src(i, 0) & Src(i, 1)); }
void RV32ISll(Instruction *i) { Write(i, Src(i, 0) << (Src(i, 1) & 31u)); }
void RV32ISrl(Instruction *i) { Write(i, Src(i, 0) >> (Src(i, 1) & 31u)); }
void RV32ISra(Instruction *i) { Write(i, ArithmeticRight(Src(i, 0), Src(i, 1))); }
void RV32ISlt(Instruction *i) { Write(i, SignedLess(Src(i, 0), Src(i, 1))); }
void RV32ISltu(Instruction *i) { Write(i, Src(i, 0) < Src(i, 1)); }

void RV32ILui(Instruction *i) { Write(i, Src(i, 0)); }
void RV32IAuipc(Instruction *i) { Write(i, Pc(i) + Src(i, 0)); }

void RV32IBeq(Instruction *i) { Branch(i, Src(i, 0) == Src(i, 1)); }
void RV32IBne(Instruction *i) { Branch(i, Src(i, 0) != Src(i, 1)); }
void RV32IBlt(Instruction *i) { Branch(i, SignedLess(Src(i, 0), Src(i, 1))); }
void RV32IBge(Instruction *i) { Branch(i, !SignedLess(Src(i, 0), Src(i, 1))); }
void RV32IBltu(Instruction *i) { Branch(i, Src(i, 0) < Src(i, 1)); }
void RV32IBgeu(Instruction *i) { Branch(i, Src(i, 0) >= Src(i, 1)); }
void RV32IJal(Instruction *i) { Jump(i, Pc(i) + Src(i, 0)); }
void RV32IJalr(Instruction *i) { Jump(i, (Src(i, 0) + Src(i, 1)) & ~Word{1}); }

void RV32ISb(Instruction *i) { Store<std::uint8_t>(i); }
void RV32ISh(Instruction *i) { Store<std::uint16_t>(i); }
void RV32ISw(Instruction *i) { Store<Word>(i); }

void RV32ILb(Instruction *i) { Load<std::int8_t>(i); }
void RV32ILh(Instruction *i) { Load<std::int16_t>(i); }
void RV32ILw(Instruction *i) { Load<Word>(i); }
void RV32ILbu(Instruction *i) { Load<std::uint8_t>(i); }
void RV32ILhu(Instruction *i) { Load<std::uint16_t>(i); }
void RV32ILbChild(Instruction *i) { LoadChild<std::int8_t>(i); }
void RV32ILhChild(Instruction *i) { LoadChild<std::int16_t>(i); }
void RV32ILwChild(Instruction *i) { LoadChild<Word>(i); }
void RV32ILbuChild(Instruction *i) { LoadChild<std::uint8_t>(i); }
void RV32ILhuChild(Instruction *i) { LoadChild<std::uint16_t>(i); }

// All memory accesses complete in order before the next instruction.
void RV32IFence(Instruction *i) {
  const Word fields = Src(i, 0);
  State(i)->Fence(i, (fields >> 8) & 15, (fields >> 4) & 15, fields & 15);
}
void RV32IEcall(Instruction *i) { State(i)->ECall(i); }
void RV32IEbreak(Instruction *i) { State(i)->EBreak(i); }
void RV32IllegalInstruction(Instruction *i) {
  State(i)->Trap(false, 0, 2, Pc(i), i);
}

}  // namespace mpact::sim::codelab
