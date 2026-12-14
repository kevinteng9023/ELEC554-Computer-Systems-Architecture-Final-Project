// ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
// ELEC 554, Step 4.3. Test the real memory, decoder and register operands.
// Step 4.4 will exercise the ADD semantic function via Execute().
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>

#include "mpact/sim/generic/instruction.h"
#include "sim/other/riscv_register.h"
#include "sim/other/riscv_simple_state.h"
#include "sim/riscv_full_decoder/riscv32_decoder.h"
#include "sim/riscv_isa_decoder/riscv32i_enums.h"

namespace {
using mpact::sim::codelab::OpcodeEnum;
using mpact::sim::codelab::RiscV32Decoder;
using mpact::sim::generic::Instruction;
using mpact::sim::riscv::RV32Register;
using mpact::sim::riscv::RiscVState;
using mpact::sim::riscv::RiscVXlen;

using Word = std::uint32_t;
struct Release {
  void operator()(Instruction *inst) const { inst->DecRef(); }
};
using InstPtr = std::unique_ptr<Instruction, Release>;

void StoreWord(RiscVState &state, Word address, Word word) {
  auto *db = state.db_factory()->Allocate<Word>(1);
  db->Set<Word>(0, word);
  state.memory()->Store(address, db);
  db->DecRef();
}

bool IsAdd(const InstPtr &inst, Word address) {
  return inst && inst->address() == address && inst->size() == 4 &&
         inst->opcode() == static_cast<int>(OpcodeEnum::kAdd) &&
         inst->SourcesSize() == 2 && inst->DestinationsSize() == 1 &&
         inst->Source(0) && inst->Source(1) && inst->Destination(0);
}

// A distinct test pattern checks the destination independently of arithmetic.
void ProbeDestination(Instruction *inst, Word pattern) {
  auto *db = inst->Destination(0)->AllocateDataBuffer();
  db->Set<Word>(0, pattern);
  db->Submit();
}
}  // namespace

int main() {
  constexpr Word pc = 0x80000000;
  RiscVState state("rv32i_test", RiscVXlen::RV32);
  RiscV32Decoder decoder(&state, state.memory());
  auto *x0 = state.GetRegister<RV32Register>("x0").first;
  auto *x1 = state.GetRegister<RV32Register>("x1").first;
  auto *x2 = state.GetRegister<RV32Register>("x2").first;
  auto *x3 = state.GetRegister<RV32Register>("x3").first;
  x1->data_buffer()->Set<Word>(0, 5);
  x2->data_buffer()->Set<Word>(0, 7);
  x3->data_buffer()->Set<Word>(0, 0);

  StoreWord(state, pc,      0x002081b3);  // add x3, x1, x2
  StoreWord(state, pc + 4,  0x00118fb3);  // add x31, x3, x1
  StoreWord(state, pc + 8,  0x00208033);  // add x0, x1, x2
  StoreWord(state, pc + 12, 0x00000233);  // add x4, x0, x0
  StoreWord(state, pc + 16, 0xffffffff);  // unknown encoding

  InstPtr first(decoder.DecodeInstruction(pc));
  if (!IsAdd(first, pc) || first->Source(0)->AsUint32(0) != 5 ||
      first->Source(1)->AsUint32(0) != 7 || first->Destination(0)->latency() != 0 ||
      first->AsString().find("x3, x1, x2") == std::string::npos ||
      x3->data_buffer()->Get<Word>(0) != 0) {
    std::cerr << "FAIL: ADD fetch, operands or unexpected write during decode\n";
    return 1;
  }
  std::cout << "PASS: 0x80000000 -> ADD x3, x1, x2 (x1=5, x2=7)\n";

  InstPtr next(decoder.DecodeInstruction(pc + 4));
  if (!IsAdd(next, pc + 4) || next->Source(0)->AsUint32(0) != 0 ||
      next->Destination(0)->AsString() != "x31") {
    std::cerr << "FAIL: second instruction fetch or register selection\n";
    return 1;
  }
  constexpr Word pattern = 0xa5a55a5a;
  ProbeDestination(first.get(), pattern);
  if (x3->data_buffer()->Get<Word>(0) != pattern ||
      x1->data_buffer()->Get<Word>(0) != 5 || x2->data_buffer()->Get<Word>(0) != 7) {
    std::cerr << "FAIL: incorrect write destination\n";
    return 1;
  }
  std::cout << "PASS: destination 0 writes x3 and preserves x1 and x2\n";

  // A decoded operand must not store a snapshot of a register's old value.
  x1->data_buffer()->Set<Word>(0, 9);
  if (next->Source(0)->AsUint32(0) != pattern ||
      next->Source(1)->AsUint32(0) != 9 || first->Source(0)->AsUint32(0) != 9) {
    std::cerr << "FAIL: stale register data or changed operand binding\n";
    return 1;
  }
  std::cout << "PASS: previously decoded instructions see updated register values\n";

  InstPtr write_zero(decoder.DecodeInstruction(pc + 8));
  InstPtr read_zero(decoder.DecodeInstruction(pc + 12));
  if (!IsAdd(write_zero, pc + 8) || !IsAdd(read_zero, pc + 12)) {
    std::cerr << "FAIL: could not decode x0 cases\n";
    return 1;
  }
  ProbeDestination(write_zero.get(), 0xffffffff);
  if (x0->data_buffer()->Get<Word>(0) != 0 ||
      read_zero->Source(0)->AsUint32(0) != 0 ||
      read_zero->Source(1)->AsUint32(0) != 0) {
    std::cerr << "FAIL: x0 did not stay zero\n";
    return 1;
  }
  std::cout << "PASS: x0 discards writes and reads as zero\n";

  InstPtr unknown(decoder.DecodeInstruction(pc + 16));
  if (!unknown || unknown->opcode() != static_cast<int>(OpcodeEnum::kNone) ||
      unknown->AsString().find("Illegal instruction") == std::string::npos) {
    std::cerr << "FAIL: unknown word did not select the ISA default\n";
    return 1;
  }
  std::cout << "PASS: unknown instruction uses the illegal-instruction decoder\n";
  return 0;
}
