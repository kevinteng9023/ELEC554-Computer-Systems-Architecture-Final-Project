// ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
// ELEC 554, Step 4.4. Decode and execute real machine words through MPACT-Sim.
#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>

#include "mpact/sim/generic/decode_cache.h"
#include "sim/other/riscv_register.h"
#include "sim/other/riscv_simple_state.h"
#include "sim/riscv_full_decoder/riscv32_decoder.h"
#include "sim/riscv_isa_decoder/riscv32i_enums.h"

using mpact::sim::codelab::OpcodeEnum;
using mpact::sim::codelab::RiscV32Decoder;
using mpact::sim::generic::DecodeCache;
using mpact::sim::riscv::RV32Register;
using mpact::sim::riscv::RiscVState;
using mpact::sim::riscv::RiscVXlen;
using Word = std::uint32_t;

int main() {
  constexpr Word base = 0x80000000;
  // The first five words match tests/add.S. The last three exercise overlap.
  constexpr std::array<Word, 8> code = {
      0x002081b3,  // add x3, x1, x2
      0x00208033,  // add x0, x1, x2
      0x00300233,  // add x4, x0, x3
      0x002082b3,  // add x5, x1, x2
      0x00000033,  // add x0, x0, x0
      0x002080b3,  // add x1, x1, x2
      0x00208133,  // add x2, x1, x2
      0x001080b3,  // add x1, x1, x1
  };

  RiscVState state("rv32i_add", RiscVXlen::RV32);
  RiscV32Decoder decoder(&state, state.memory());
  std::unique_ptr<DecodeCache> cache(DecodeCache::Create({16, 4}, &decoder));
  if (!cache) return 1;
  auto *program = state.db_factory()->Allocate<Word>(code.size());
  for (unsigned i = 0; i < code.size(); ++i) program->Set<Word>(i, code[i]);
  state.memory()->Store(base, program);
  program->DecRef();

  std::array<RV32Register *, 32> regs;
  for (unsigned i = 0; i < regs.size(); ++i) {
    regs[i] = state.GetRegister<RV32Register>("x" + std::to_string(i)).first;
  }
  auto set = [&](unsigned i, Word value) {
    regs[i]->data_buffer()->Set<Word>(0, value);
  };
  auto get = [&](unsigned i) { return regs[i]->data_buffer()->Get<Word>(0); };
  auto *pc = state.GetRegister<RV32Register>(RiscVState::kPcName).first;

  // The driver selects the fetch address. ADD must not redirect the PC.
  auto run = [&](unsigned index, unsigned rd, Word result) {
    const Word address = base + 4 * index;
    pc->data_buffer()->Set<Word>(0, address);
    std::array<Word, 32> expected;
    for (unsigned i = 0; i < regs.size(); ++i) expected[i] = get(i);
    expected[rd] = result;
    auto *inst = cache->GetDecodedInstruction(address);
    if (!inst || inst->size() != 4 || inst->address() != address ||
        inst->opcode() != static_cast<int>(OpcodeEnum::kAdd)) {
      std::cerr << "FAIL: could not decode ADD at word " << index << '\n';
      return false;
    }
    inst->Execute(nullptr);
    if (pc->data_buffer()->Get<Word>(0) != address) {
      std::cerr << "FAIL: ADD changed the PC\n";
      return false;
    }
    for (unsigned i = 0; i < regs.size(); ++i) {
      if (get(i) != expected[i]) {
        std::cerr << "FAIL: word " << index << ", x" << i << " expected 0x"
                  << std::hex << expected[i] << ", got 0x" << get(i) << '\n';
        return false;
      }
    }
    return true;
  };

  // Set nonzero initial destinations so an empty semantic function fails.
  set(1, 5);
  set(2, 7);
  set(3, 99);
  set(4, 99);
  if (!run(0, 3, 12)) return 1;
  std::cout << "PASS: ADD x3, x1, x2 -> 5 + 7 = 12 (0x0c)\n";
  if (!run(1, 0, 0) || !run(2, 4, 12)) return 1;
  std::cout << "PASS: x0 stays zero and ADD x4, x0, x3 writes 12\n";
  set(1, 0xffffffff);
  set(2, 1);
  set(5, 99);
  if (!run(3, 5, 0) || !run(4, 0, 0)) return 1;
  std::cout << "PASS: 0xffffffff + 1 wraps to 0 in x5\n";

  // Reuse the first cached instruction with different input data.
  set(1, 0x7fffffff);
  if (!run(0, 3, 0x80000000)) return 1;
  set(1, 0x80000000);
  set(2, 0x80000000);
  if (!run(0, 3, 0)) return 1;
  std::cout << "PASS: cached ADD reads new inputs at both 32-bit boundaries\n";

  set(1, 5);
  set(2, 7);
  if (!run(5, 1, 12) || !run(6, 2, 19) || !run(7, 1, 24)) return 1;
  std::cout << "PASS: rd may equal rs1, rs2 or both\n";
  return 0;
}
