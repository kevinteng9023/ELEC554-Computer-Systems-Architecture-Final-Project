// ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
// ELEC 554: exercise the generated binary decoder, without executing the ALU.
#include <cstdint>
#include <iostream>

#include "sim/riscv_bin_decoder/riscv32i_bin_decoder.h"
#include "sim/riscv_isa_decoder/riscv32i_enums.h"

namespace rv = mpact::sim::codelab;

int main() {
  constexpr std::uint32_t kAdd = 0x002081b3;  // add x3, x1, x2
  constexpr std::uint32_t kSub = 0x402081b3;  // sub x3, x1, x2
  if (rv::DecodeRiscVInst32(kAdd) != rv::OpcodeEnum::kAdd ||
      rv::r_type::ExtractOpcode(kAdd) != 0x33 ||
      rv::r_type::ExtractFunc3(kAdd) != 0 ||
      rv::r_type::ExtractFunc7(kAdd) != 0 ||
      rv::r_type::ExtractRd(kAdd) != 3 ||
      rv::r_type::ExtractRs1(kAdd) != 1 ||
      rv::r_type::ExtractRs2(kAdd) != 2) {
    std::cerr << "FAIL: incorrect decoding of 0x002081b3\n";
    return 1;
  }
  std::cout << "PASS: 0x002081b3 -> ADD x3, x1, x2\n";

  // SUB may be unimplemented at this point. It must never decode as ADD.
  if (rv::DecodeRiscVInst32(kSub) == rv::OpcodeEnum::kAdd) {
    std::cerr << "FAIL: SUB was decoded as ADD\n";
    return 1;
  }
  std::cout << "PASS: 0x402081b3 (SUB) is distinct from ADD\n";

  // Every combination of the three 5-bit register fields is valid for ADD.
  for (unsigned rd = 0; rd < 32; ++rd) {
    for (unsigned rs1 = 0; rs1 < 32; ++rs1) {
      for (unsigned rs2 = 0; rs2 < 32; ++rs2) {
        const auto word = (rs2 << 20) | (rs1 << 15) | (rd << 7) | 0x33u;
        if (rv::DecodeRiscVInst32(word) != rv::OpcodeEnum::kAdd ||
            rv::r_type::ExtractRd(word) != rd ||
            rv::r_type::ExtractRs1(word) != rs1 ||
            rv::r_type::ExtractRs2(word) != rs2) {
          std::cerr << "FAIL: register fields in 0x" << std::hex << word << '\n';
          return 1;
        }
      }
    }
  }
  std::cout << "PASS: all 32768 ADD register combinations\n";

  // Keep x3, x1, x2 fixed and sweep opcode, func3 and func7.
  for (unsigned op = 0; op < 128; ++op) {
    for (unsigned f3 = 0; f3 < 8; ++f3) {
      for (unsigned f7 = 0; f7 < 128; ++f7) {
        const auto word = (f7 << 25) | (f3 << 12) | 0x00208180u | op;
        const bool is_add = rv::DecodeRiscVInst32(word) == rv::OpcodeEnum::kAdd;
        if (is_add != (word == kAdd)) {
          std::cerr << "FAIL: encoding 0x" << std::hex << word << '\n';
          return 1;
        }
      }
    }
  }
  std::cout << "PASS: opcode, func3 and func7 select ADD correctly\n";
  return 0;
}
