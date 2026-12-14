// ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
// ELEC 554: exercise the local decoders and semantic functions through
// RV32ITop::Step. The test loads RV32 machine words directly into memory.
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>

#include "sim/other/rv32i_top.h"

namespace {
using mpact::sim::codelab::RV32ITop;
using Word = std::uint32_t;
constexpr Word kText = 0x80000000;
constexpr Word kData = 0x80001000;

// The .text words assembled from the starter's tests/array_sum.S.
constexpr std::array<Word, 11> kProgram = {
    0x800012b7,  // lui  x5, 0x80001
    0x00400313,  // addi x6, x0, 4
    0x00000393,  // addi x7, x0, 0
    0x0002ae03,  // lw   x28, 0(x5)
    0x01c383b3,  // add  x7, x7, x28
    0x00428293,  // addi x5, x5, 4
    0xfff30313,  // addi x6, x6, -1
    0xfe0318e3,  // bne  x6, x0, -16
    0x0072a023,  // sw   x7, 0(x5)
    0x0002a503,  // lw   x10, 0(x5)
    0x0000006f,  // done: jal x0, done (stop before executing it)
};

template <std::size_t N>
bool Store(RV32ITop &cpu, Word address, const std::array<Word, N> &words) {
  const auto bytes = N * sizeof(Word);
  auto written = cpu.WriteMemory(address, words.data(), bytes);
  if (written.ok() && *written == bytes) return true;
  std::cerr << "FAIL: could not initialize memory\n";
  return false;
}

bool Check(RV32ITop &cpu, const std::string &name, Word expected) {
  auto actual = cpu.ReadRegister(name);
  if (actual.ok() && *actual == expected) return true;
  std::cerr << "FAIL: " << name << " expected 0x" << std::hex << expected;
  if (actual.ok()) std::cerr << ", got 0x" << *actual;
  std::cerr << std::dec << '\n';
  return false;
}

bool CheckMemory(RV32ITop &cpu, Word address, Word expected) {
  Word actual = 0;
  auto n = cpu.ReadMemory(address, &actual, sizeof(actual));
  if (n.ok() && *n == sizeof(actual) && actual == expected) return true;
  std::cerr << "FAIL: memory[0x" << std::hex << address << "] expected 0x"
            << expected << ", got 0x" << actual << std::dec << '\n';
  return false;
}

bool Step(RV32ITop &cpu, int count, Word next_pc) {
  auto steps = cpu.Step(count);
  if (!steps.ok() || *steps != count) {
    std::cerr << "FAIL: could not execute " << count << " instructions\n";
    return false;
  }
  return Check(cpu, "pc", next_pc) && Check(cpu, "x0", 0);
}

bool ArraySum() {
  RV32ITop cpu("array_sum");
  constexpr std::array<Word, 5> data = {1, 2, 3, 4, 0};
  if (!Store(cpu, kText, kProgram) || !Store(cpu, kData, data) ||
      !cpu.WriteRegister("pc", kText).ok() ||
      !cpu.WriteRegister("x7", 99).ok() || !cpu.WriteRegister("x10", 99).ok())
    return false;

  if (!Step(cpu, 3, kText + 12) || !Check(cpu, "x5", kData) ||
      !Check(cpu, "x6", 4) || !Check(cpu, "x7", 0)) return false;
  std::cout << "PASS: step 3  x5=0x80001000, x6=4, x7=0\n";

  // Inspect the machine after each actual BNE. No test code sets the loop PC.
  constexpr std::array<Word, 4> partial = {1, 3, 6, 10};
  for (unsigned i = 0; i < 4; ++i) {
    const Word pc = kText + (i < 3 ? 12 : 32);
    if (!Step(cpu, 5, pc) || !Check(cpu, "x28", data[i]) ||
        !Check(cpu, "x5", kData + 4 * (i + 1)) ||
        !Check(cpu, "x6", 3 - i) || !Check(cpu, "x7", partial[i]))
      return false;
    std::cout << "PASS: step " << 8 + 5 * i << "  pc=0x" << std::hex << pc
              << std::dec << ", x6=" << 3 - i << ", x7=" << partial[i] << '\n';
  }

  if (!CheckMemory(cpu, kData + 16, 0) || !Step(cpu, 1, kText + 36) ||
      !CheckMemory(cpu, kData + 16, 10) || !Check(cpu, "x10", 99)) return false;
  std::cout << "PASS: step 24  SW wrote 10 to memory[0x80001010]\n";
  if (!Step(cpu, 1, kText + 40) || !Check(cpu, "x10", 10) ||
      !CheckMemory(cpu, kData + 16, 10)) return false;
  for (unsigned i = 0; i < 4; ++i) {
    if (!CheckMemory(cpu, kData + 4 * i, data[i])) return false;
  }
  std::cout << "PASS: step 25  pc=0x80000028, x10=10 (0x0a)\n";

  // Reuse cached instructions with new inputs and a single bounded Step call.
  constexpr std::array<Word, 5> other = {0xffffffff, 5, 0x80000000, 0x80000002, 99};
  if (!Store(cpu, kData, other) || !cpu.WriteRegister("pc", kText).ok() ||
      !Step(cpu, 25, kText + 40) || !CheckMemory(cpu, kData + 16, 6) ||
      !Check(cpu, "x10", 6)) return false;
  std::cout << "PASS: second array with 32-bit wraparound gives 6\n";
  return true;
}

bool OffsetsAndBranches() {
  RV32ITop cpu("offsets");
  constexpr std::array<Word, 10> code = {
      0x800010b7,  // lui  x1, 0x80001
      0xfff00113,  // addi x2, x0, -1
      0xfe20ae23,  // sw   x2, -4(x1)
      0xffc0a183,  // lw   x3, -4(x1)
      0xffc0a003,  // lw   x0, -4(x1)
      0x00019463,  // bne  x3, x0, +8 (taken)
      0x06300493,  // addi x9, x0, 99 (skipped)
      0x80000213,  // addi x4, x0, -2048
      0x00219463,  // bne  x3, x2, +8 (not taken)
      0x7ff00293,  // addi x5, x0, 2047
  };
  if (!Store(cpu, kText, code) || !cpu.WriteRegister("pc", kText).ok() ||
      !Step(cpu, 6, kText + 28) || !CheckMemory(cpu, kData - 4, 0xffffffff) ||
      !Check(cpu, "x3", 0xffffffff) || !Step(cpu, 3, kText + 40) ||
      !Check(cpu, "x9", 0) || !Check(cpu, "x4", 0xfffff800) ||
      !Check(cpu, "x5", 2047)) return false;
  std::cout << "PASS: signed offsets, forward BNE, x0 and ADDI limits\n";
  return true;
}
}  // namespace

int main() {
  return ArraySum() && OffsetsAndBranches() ? 0 : 1;
}
