// ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
// ELEC 554: one instruction per independent RV32ITop instance. Each word
// was assembled by Clang for rv32i, without compressed encodings or relaxation.
// Expected state is fixed separately, without using the simulator as an oracle.
#include <array>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <set>
#include <string>

#include "sim/other/rv32i_top.h"
#include "sim/riscv_isa_decoder/riscv32i_enums.h"

namespace {
using Word = std::uint32_t;
using Op = mpact::sim::codelab::OpcodeEnum;
using mpact::sim::codelab::RV32ITop;
using mpact::sim::generic::Instruction;

struct Vector {
  const char *mnemonic;
  Op op;
  Word code, x1, x2;
  int rd;  // -1 means no general-purpose register changes.
  Word result;
  Word pc, next_pc;
  Word initial_memory, final_memory;  // Word at 0x3000, little-endian.
  int cause;  // -1 means no trap. The test handler consumes each trap.
};

constexpr Vector kCases[] = {
    // add x3, x1, x2
    {"ADD", Op::kAdd, 0x002081b3, 5, 7, 3, 0xc,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // sub x3, x1, x2
    {"SUB", Op::kSub, 0x402081b3, 0, 1, 3, 0xffffffff,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // sll x3, x1, x2
    {"SLL", Op::kSll, 0x002091b3, 1, 0x21, 3, 2,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // slt x3, x1, x2
    {"SLT", Op::kSlt, 0x0020a1b3, 0xffffffff, 1, 3, 1,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // sltu x3, x1, x2
    {"SLTU", Op::kSltu, 0x0020b1b3, 0xffffffff, 1, 3, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // xor x3, x1, x2
    {"XOR", Op::kXor, 0x0020c1b3, 0x55, 0xf, 3, 0x5a,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // srl x3, x1, x2
    {"SRL", Op::kSrl, 0x0020d1b3, 0x80000000, 1, 3, 0x40000000,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // sra x3, x1, x2
    {"SRA", Op::kSra, 0x4020d1b3, 0x80000000, 1, 3, 0xc0000000,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // or x3, x1, x2
    {"OR", Op::kOr, 0x0020e1b3, 0x50, 0xf, 3, 0x5f,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // and x3, x1, x2
    {"AND", Op::kAnd, 0x0020f1b3, 0x55, 0xf, 3, 5,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // addi x3, x1, -1
    {"ADDI", Op::kAddi, 0xfff08193, 1, 0, 3, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // slti x3, x1, -1
    {"SLTI", Op::kSlti, 0xfff0a193, 0, 0, 3, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // sltiu x3, x1, -1
    {"SLTIU", Op::kSltiu, 0xfff0b193, 0, 0, 3, 1,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // xori x3, x1, -1
    {"XORI", Op::kXori, 0xfff0c193, 0x55, 0, 3, 0xffffffaa,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // ori x3, x1, 15
    {"ORI", Op::kOri, 0x00f0e193, 0x50, 0, 3, 0x5f,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // andi x3, x1, 15
    {"ANDI", Op::kAndi, 0x00f0f193, 0x55, 0, 3, 5,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // slli x3, x1, 31
    {"SLLI", Op::kSlli, 0x01f09193, 1, 0, 3, 0x80000000,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // srli x3, x1, 31
    {"SRLI", Op::kSrli, 0x01f0d193, 0xffffffff, 0, 3, 1,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // srai x3, x1, 31
    {"SRAI", Op::kSrai, 0x41f0d193, 0xffffffff, 0, 3, 0xffffffff,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // lui x3, 0x80001
    {"LUI", Op::kLui, 0x800011b7, 0, 0, 3, 0x80001000,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // auipc x3, 1
    {"AUIPC", Op::kAuipc, 0x00001197, 0, 0, 3, 0x80001000,
     0x80000000, 0x80000004, 0xaabbccdd, 0xaabbccdd, -1},
    // jal x3, 8
    {"JAL", Op::kJal, 0x008001ef, 0, 0, 3, 0x1004,
     0x1000, 0x1008, 0xaabbccdd, 0xaabbccdd, -1},
    // jalr x3, 0(x1)
    {"JALR", Op::kJalr, 0x000081e7, 0x2001, 0, 3, 0x1004,
     0x1000, 0x2000, 0xaabbccdd, 0xaabbccdd, -1},
    // beq x1, x2, -8
    {"BEQ", Op::kBeq, 0xfe208ce3, 1, 1, -1, 0,
     0x1000, 0xff8, 0xaabbccdd, 0xaabbccdd, -1},
    // beq x1, x2, 8
    {"BEQ", Op::kBeq, 0x00208463, 1, 2, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // bne x1, x2, -8
    {"BNE", Op::kBne, 0xfe209ce3, 1, 0, -1, 0,
     0x1000, 0xff8, 0xaabbccdd, 0xaabbccdd, -1},
    // bne x1, x2, 8
    {"BNE", Op::kBne, 0x00209463, 0, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // blt x1, x2, -8
    {"BLT", Op::kBlt, 0xfe20cce3, 0xffffffff, 1, -1, 0,
     0x1000, 0xff8, 0xaabbccdd, 0xaabbccdd, -1},
    // blt x1, x2, 8
    {"BLT", Op::kBlt, 0x0020c463, 1, 0xffffffff, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // bge x1, x2, -8
    {"BGE", Op::kBge, 0xfe20dce3, 1, 1, -1, 0,
     0x1000, 0xff8, 0xaabbccdd, 0xaabbccdd, -1},
    // bge x1, x2, 8
    {"BGE", Op::kBge, 0x0020d463, 0xffffffff, 1, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // bltu x1, x2, -8
    {"BLTU", Op::kBltu, 0xfe20ece3, 1, 0xffffffff, -1, 0,
     0x1000, 0xff8, 0xaabbccdd, 0xaabbccdd, -1},
    // bltu x1, x2, 8
    {"BLTU", Op::kBltu, 0x0020e463, 0xffffffff, 1, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // bgeu x1, x2, -8
    {"BGEU", Op::kBgeu, 0xfe20fce3, 0xffffffff, 1, -1, 0,
     0x1000, 0xff8, 0xaabbccdd, 0xaabbccdd, -1},
    // bgeu x1, x2, 8
    {"BGEU", Op::kBgeu, 0x0020f463, 1, 0xffffffff, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // lb x3, -4(x1)
    {"LB", Op::kLb, 0xffc08183, 0x3004, 0, 3, 0xffffff80,
     0x1000, 0x1004, 0xaabbcc80, 0xaabbcc80, -1},
    // lh x3, -4(x1)
    {"LH", Op::kLh, 0xffc09183, 0x3004, 0, 3, 0xffff8001,
     0x1000, 0x1004, 0xaabb8001, 0xaabb8001, -1},
    // lw x3, -4(x1)
    {"LW", Op::kLw, 0xffc0a183, 0x3004, 0, 3, 0x80000001,
     0x1000, 0x1004, 0x80000001, 0x80000001, -1},
    // lbu x3, -4(x1)
    {"LBU", Op::kLbu, 0xffc0c183, 0x3004, 0, 3, 0x80,
     0x1000, 0x1004, 0xaabbcc80, 0xaabbcc80, -1},
    // lhu x3, -4(x1)
    {"LHU", Op::kLhu, 0xffc0d183, 0x3004, 0, 3, 0x8001,
     0x1000, 0x1004, 0xaabb8001, 0xaabb8001, -1},
    // sb x2, -4(x1)
    {"SB", Op::kSb, 0xfe208e23, 0x3004, 0x123456ab, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccab, -1},
    // sh x2, -4(x1)
    {"SH", Op::kSh, 0xfe209e23, 0x3004, 0x123456ab, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabb56ab, -1},
    // sw x2, -4(x1)
    {"SW", Op::kSw, 0xfe20ae23, 0x3004, 0x123456ab, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0x123456ab, -1},
    // fence iorw, iorw
    {"FENCE", Op::kFence, 0x0ff0000f, 0x11223344, 0x55667788, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // ecall
    {"ECALL", Op::kEcall, 0x00000073, 0, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, 8},
    // ebreak
    {"EBREAK", Op::kEbreak, 0x00100073, 0, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, 3},
    // sra x3, x1, x2
    {"SRA", Op::kSra, 0x4020d1b3, 0x80000001, 0x20, 3, 0x80000001,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // srl x3, x1, x2
    {"SRL", Op::kSrl, 0x0020d1b3, 0x80000000, 0x3f, 3, 1,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // slli x3, x1, 0
    {"SLLI", Op::kSlli, 0x00009193, 0xdeadbeef, 0, 3, 0xdeadbeef,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // srai x3, x1, 4
    {"SRAI", Op::kSrai, 0x4040d193, 0x81234567, 0, 3, 0xf8123456,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // sltiu x3, x1, -1
    {"SLTIU", Op::kSltiu, 0xfff0b193, 0x1000, 0, 3, 1,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // slti x3, x1, -2048
    {"SLTI", Op::kSlti, 0x8000a193, 0x80000000, 0, 3, 1,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // auipc x3, 1
    {"AUIPC", Op::kAuipc, 0x00001197, 0, 0, 3, 0,
     0xfffff000, 0xfffff004, 0xaabbccdd, 0xaabbccdd, -1},
    // jal x3, -2048
    {"JAL", Op::kJal, 0x801ff1ef, 0, 0, 3, 0x1004,
     0x1000, 0x800, 0xaabbccdd, 0xaabbccdd, -1},
    // jal x0, 0
    {"JAL", Op::kJal, 0x0000006f, 0, 0, -1, 0,
     0x1000, 0x1000, 0xaabbccdd, 0xaabbccdd, -1},
    // jal x3, 524288
    {"JAL", Op::kJal, 0x000801ef, 0, 0, 3, 0x1004,
     0x1000, 0x81000, 0xaabbccdd, 0xaabbccdd, -1},
    // jalr x1, -4(x1)
    {"JALR", Op::kJalr, 0xffc080e7, 0x2005, 0, 1, 0x1004,
     0x1000, 0x2000, 0xaabbccdd, 0xaabbccdd, -1},
    // bne x1, x2, 2048
    {"BNE", Op::kBne, 0x002090e3, 1, 2, -1, 0,
     0x1000, 0x1800, 0xaabbccdd, 0xaabbccdd, -1},
    // bne x1, x2, 2
    {"BNE", Op::kBne, 0x00209163, 1, 1, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // lb x3, 3(x1)
    {"LB", Op::kLb, 0x00308183, 0x3000, 0, 3, 0xffffffaa,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // lh x3, 2(x1)
    {"LH", Op::kLh, 0x00209183, 0x3000, 0, 3, 0xffffaabb,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // sb x2, 1(x1)
    {"SB", Op::kSb, 0x002080a3, 0x3000, 0xee, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbeedd, -1},
    // sh x2, 2(x1)
    {"SH", Op::kSh, 0x00209123, 0x3000, 0x123456ab, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0x56abccdd, -1},
    // lw x0, 0(x1)
    {"LW", Op::kLw, 0x0000a003, 0x3000, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, -1},
    // lw x3, 1(x1)
    {"LW", Op::kLw, 0x0010a183, 0x3000, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, 4},
    // sh x2, 1(x1)
    {"SH", Op::kSh, 0x002090a3, 0x3000, 0x12, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, 6},
    // jal x3, 2
    {"JAL", Op::kJal, 0x002001ef, 0, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, 0},
    // jalr x3, 2(x1)
    {"JALR", Op::kJalr, 0x002081e7, 0x2001, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, 0},
    // beq x1, x2, 2
    {"BEQ", Op::kBeq, 0x00208163, 0, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, 0},
    // lw x3, 2(x1)
    {"LW", Op::kLw, 0x0020a183, 0x3000, 0, -1, 0,
     0x1000, 0x1004, 0xaabbccdd, 0xaabbccdd, 4},
};

bool RunCase(const Vector &v, unsigned id) {
  RV32ITop cpu("rv32i_case");
  auto fail = [&](const std::string &what) {
    std::cerr << "FAIL T" << id << " " << v.mnemonic << " " << what
              << ", word=0x" << std::hex << v.code << std::dec << '\n';
    return false;
  };
  std::array<Word, 32> expected{};
  expected[1] = v.x1;
  expected[2] = v.x2;
  expected[3] = 0x51515151;  // detect missing writes, including a zero result
  for (unsigned i = 1; i <= 3; ++i) {
    if (!cpu.WriteRegister("x" + std::to_string(i), expected[i]).ok())
      return fail("register initialization");
  }
  if (v.rd >= 0) expected[v.rd] = v.result;
  auto text = cpu.WriteMemory(v.pc, &v.code, 4);
  auto data = cpu.WriteMemory(0x3000, &v.initial_memory, 4);
  if (!text.ok() || *text != 4 || !data.ok() || *data != 4 ||
      !cpu.WriteRegister("pc", v.pc).ok()) return fail("initialization");

  int traps = 0;
  int cause = -1;
  bool trap_pc_ok = true;
  // Consume the exception and resume at PC + 4 in this test environment.
  // The interactive simulator's default handler stops at the faulting PC.
  cpu.state()->set_on_trap([&](bool interrupt, std::uint64_t, std::uint64_t code,
                                std::uint64_t epc, const Instruction *inst) {
    ++traps;
    cause = static_cast<int>(code);
    trap_pc_ok = !interrupt && inst && inst->address() == v.pc && epc == v.pc;
    return true;
  });

  auto inst = cpu.GetInstruction(v.pc);
  if (!inst.ok() || !*inst || (*inst)->opcode() != static_cast<int>(v.op) ||
      (*inst)->size() != 4) return fail("decode");
  auto count = cpu.Step(1);
  if (!count.ok() || *count != 1) return fail("Step(1)");
  if (!trap_pc_ok || traps != (v.cause >= 0 ? 1 : 0) || cause != v.cause)
    return fail("unexpected trap " + std::to_string(cause));
  auto pc = cpu.ReadRegister("pc");
  if (!pc.ok() || *pc != v.next_pc) return fail("PC");
  for (unsigned i = 0; i < expected.size(); ++i) {
    const auto name = "x" + std::to_string(i);
    auto got = cpu.ReadRegister(name);
    if (!got.ok() || *got != expected[i]) return fail(name);
  }
  Word value = 0;
  auto bytes = cpu.ReadMemory(0x3000, &value, sizeof(value));
  if (!bytes.ok() || *bytes != sizeof(value) || value != v.final_memory)
    return fail("memory");

  std::cout << "PASS T" << std::setw(2) << std::setfill('0') << id << " "
            << v.mnemonic << " pc=0x" << std::hex << *pc;
  if (v.rd >= 0) {
    auto rd = cpu.ReadRegister("x" + std::to_string(v.rd));
    std::cout << " x" << std::dec << v.rd << "=0x" << std::hex << *rd;
  }
  if (v.initial_memory != v.final_memory) std::cout << " mem[0x3000]=0x" << value;
  if (traps) std::cout << " cause=" << std::dec << cause;
  std::cout << std::dec << '\n';
  return true;
}
}  // namespace

int main() {
  std::set<Op> covered;
  unsigned count = 0;
  for (const auto &v : kCases) {
    if (!RunCase(v, ++count)) return 1;
    covered.insert(v.op);
  }
  if (covered.size() != 40) {
    std::cerr << "FAIL: expected 40 distinct base opcodes\n";
    return 1;
  }
  std::cout << "PASS: RV32I " << covered.size() << "/40 instructions, "
            << count << " directed cases\n";
  return 0;
}
