#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>

#include "sim/other/rv32i_top.h"
#include "sim/other/riscv_simple_state.h"
#include "sim/riscv_bin_decoder/riscv32i_bin_decoder.h"
#include "sim/riscv_isa_decoder/riscv32i_enums.h"
#include "sim/runner.h"
#include "mpact/sim/generic/instruction.h"

namespace {
using namespace gim_mpact;
using rvTop = mpact::sim::codelab::RV32ITop;
using Enum = mpact::sim::codelab::OpcodeEnum;
using mpact::sim::codelab::DecodeRiscVInst32;
using mpact::sim::generic::Instruction;

void check(bool ok, const std::string& why) {
  if (!ok) throw std::runtime_error(why);
}

Code parse(const std::string& text) {
  std::istringstream input(text);
  return assemble(input);
}

template <class T>
void put(rvTop& cpu, Word addr, const T& value) {
  auto status = cpu.WriteMemory(addr, &value, sizeof(value));
  check(status.ok() && *status == sizeof(value), "Memory write");
}

template <class T>
T get(rvTop& cpu, Word addr) {
  T v{};
  auto status = cpu.ReadMemory(addr, &v, sizeof(v));
  check(status.ok() && *status == sizeof(v), "Memory read");
  return v;
}

void set(rvTop& cpu, const std::string& reg, Word value) {
  check(cpu.WriteRegister(reg, value).ok(), "Register write");
}

void start(rvTop& cpu, const Code& code) {
  auto n = cpu.WriteMemory(kText, code.data(), 4 * code.size());
  check(n.ok() && *n == 4 * code.size(), "Text initialization");
  set(cpu, "pc", kText);
  set(cpu, "x10", kData);
}

void advance(rvTop& cpu, int n) {
  const auto before = cpu.ReadRegister("pc");
  const auto retired = cpu.Step(n);
  const auto pc = cpu.ReadRegister("pc");
  check(before.ok() && retired.ok() && *retired == n && pc.ok() &&
        *pc == *before + 4 * n, "Step count or next PC");
}

void encoding() {
  const auto code = parse("mld w1, x10\nvld tv1, 0(x11)\nvld lv1, x13\n"
                          "mmpy rv1, w1, tv1\nmmpyt bv1, w1, lv1\n"
                          "outprod w2, tv1, lv1\nvst rv1, x12\nvst bv1, x14\nmst w2, x15\n");
  const Code golden{0x0005008b, 0x0005a08b, 0x0006a88b, 0x0010c08b, 0x0010d08b,
                    0x0010e10b, 0x0006348b, 0x00073c8b, 0x0007910b};
  check(code == golden, "Hand-encoded instruction words");
  check(parse("mld w0, -2048(x0)\nvst bv2, 2047(x31)") == Code{0x8000000b, 0x7fffbd0b},
        "Signed offset limits");
  const Enum ops[] = {Enum::kMld, Enum::kMst, Enum::kVld, Enum::kVst,
                      Enum::kMmpy, Enum::kMmpyt, Enum::kOutprod, Enum::kNone};
  for (unsigned f3 = 0; f3 < 8; ++f3) {
    for (unsigned f7 = 0; f7 < 128; ++f7) {
      const Word word = (f7 << 25) | (f3 << 12) | 0x0b;
      const auto op = (f3 < 4 || f7 == 0) ? ops[f3] : Enum::kNone;
      check(DecodeRiscVInst32(word) == op, "Incorrect funct3/funct7 decode");
    }
  }
  check(DecodeRiscVInst32(0x002081b3) == Enum::kAdd, "RV32I ADD affected");
  for (const auto* bad : {"", "# comment", "mld w1, x32", "mst w1, -2049(x1)",
                          "vld bv0, 2048(x31)", "vst w0, x0", "vld tv3, x3", "mld w1, (x-1)",
                          "mmpy bv1, w1, tv1", "mmpyt bv1, w1, tv1", "outprod w1, lv1, tv1",
                          "mmpy rv1, w1", "vld rv1, x1, x2", "unknown w2, x1"}) {
    try {
      parse(bad);
    } catch (const std::invalid_argument&) {
      continue;
    }
    throw std::runtime_error("Accepted invalid assembly " + std::string(bad));
  }
  std::cout << "PASS: hand-encoded words, 1024 decode patterns and 14 assembly rejections\n";
}

void memory_paths() {
  for (unsigned bank = 0; bank < 4; ++bank) {
    rvTop cpu("edge");
    const unsigned sel = (bank << 3) + 2;
    const unsigned zero = bank << 3;
    const bool narrow = bank == TV || bank == LV;
    const gim::Input in{-32768, 31, 32767};
    const gim::Result out{std::numeric_limits<std::int64_t>::min(), -3,
                          std::numeric_limits<std::int64_t>::max()};
    if (narrow) put(cpu, kData, in);
    else put(cpu, kData, out);
    put(cpu, kData + 128, out);
    start(cpu, {memory(VLD, sel, 10, -32), memory(VST, sel, 10, 32),
                memory(VLD, zero, 10, -32), memory(VST, zero, 10, 96)});
    set(cpu, "x10", kData + 32);
    advance(cpu, 4);
    const auto& g = cpu.state()->gim;
    check(g.bytes_read == (narrow ? 12u : 48u) && g.bytes_read == g.bytes_written, "Transfer counters");
    check(g.edge[bank].value[0] == Vector{}, "Vector zero changed");
    if (narrow) {
      check(get<gim::Input>(cpu, kData + 64) == in &&
            get<gim::Input>(cpu, kData + 128) == gim::Input{}, "Narrow vector transfer");
    } else {
      check(get<gim::Result>(cpu, kData + 64) == out &&
            get<gim::Result>(cpu, kData + 128) == gim::Result{}, "Wide vector transfer");
    }
  }
  rvTop cpu("weights");
  const Matrix m{2147483647, -2147483647-1, -3, 0, 1, 2, 8, 9, 10};
  put(cpu, kData, m);
  put(cpu, kData + 128, m);
  put(cpu, kData + 192, gim::Input{-32768, 32767, 1});
  start(cpu, parse("mld w2.w, x10\nmst w2.w, 64(x10)\nmld w0.w, x10\n"
                   "mst w0.w, 128(x10)\nvld tv2, 192(x10)\nmmpy rv2, w2, tv2\n"
                   "mmpy rv0, w2, tv2\noutprod w0, tv2, lv0\nmmpyt bv2, w0, lv0"));
  advance(cpu, 9);
  const auto& g = cpu.state()->gim;
  check(get<Matrix>(cpu, kData + 64) == m && get<Matrix>(cpu, kData + 128) == Matrix{},
        "Wide weight transfer or W0");
  check(g.weights.value[0] == Matrix{} && g.edge[RV].value[0] == Vector{} &&
        g.edge[BV].ready(2) && g.edge[BV].value[2] == Vector{}, "Zero destination");
  check(g.edge[RV].value[2][0] == std::int64_t(m[0]) * -32768 + std::int64_t(m[1]) * 32767 - 3,
        "Wide weights must be multiplied in 64 bits");
  std::cout << "PASS: TV/RV/LV/BV load and store, zero slots, slot 2, signed 16/32/64-bit values\n";
}

void cached() {
  rvTop cpu("cached");
  const gim::Input a{1, 2, 3}, b{10, 11, 12};
  put(cpu, kData, a);
  put(cpu, kData + 6, b);
  set(cpu, "x1", 0x77);
  start(cpu, {0x00650513, memory(VLD, 1, 10, -6), memory(VST, 1, 10, 122)});
  advance(cpu, 3);  // addi x10, x10, 6 followed by a GIM load and store
  check(get<gim::Input>(cpu, kData + 128) == a, "Negative offset");
  set(cpu, "pc", kText);
  advance(cpu, 3);
  check(get<gim::Input>(cpu, kData + 134) == b, "Stale cached base register");
  const auto reg = cpu.ReadRegister("x1");
  check(reg.ok() && *reg == 0x77, "Slot 1 clobbered x1");
  rvTop other("independent");
  check(!other.state()->gim.edge[TV].ready(1), "Cross-hart state leak");

  rvTop limited("budget", 1);
  start(limited, {memory(MLD, 1, 10), memory(MLD, 2, 10)});
  const auto n = limited.Step(2);
  check(n.ok() && *n == 1 && limited.halt_reason() == rvTop::kInstructionLimit &&
        limited.state()->gim.weights.ready(1) && !limited.state()->gim.weights.ready(2),
        "GIM instructions must consume the RV32I budget");
  std::cout << "PASS: scalar ADDI, cached operands, signed offsets, per-hart state and instruction limit\n";
}

void faults() {
  struct Bad { Word word; Word base; unsigned cause; };
  const Bad cases[] = {
      {0x0000700b, kData, 2}, {0x0200400b, kData, 2}, {0x0005018b, kData, 2},
      {0x0005218b, kData, 2}, {0x0000418b, kData, 2}, {0x000fc08b, kData, 2},
      {0x01f0608b, kData, 2}, {memory(MST, 1, 10), kData, 2},
      {memory(VST, 9, 10), kData, 2}, {arithmetic(MMPY, 1, 1, 1), kData, 2},
      {arithmetic(MMPYT, 1, 0, 1), kData, 2}, {arithmetic(OUTPROD, 1, 1, 0), kData, 2},
      {memory(MLD, 1, 10), kData + 1, 4}, {memory(VLD, 9, 10), kData + 4, 4},
      {memory(MST, 0, 10), kData + 1, 6}, {memory(VST, 24, 10), kData + 4, 6},
      {memory(VLD, 1, 10), 0xfffffffe, 5}, {memory(MST, 0, 10), 0xfffffff0, 7}
  };
  for (const auto& bad : cases) {
    rvTop cpu("invalid");
    start(cpu, {bad.word});
    set(cpu, "x10", bad.base);
    put(cpu, kData, Word{0x65432100});
    int traps = 0;
    bool matched = false;
    cpu.state()->set_on_trap([&](bool irq, std::uint64_t value, std::uint64_t cause,
                                std::uint64_t pc, const Instruction* i) {
      ++traps;
      matched = !irq && cause == bad.cause && pc == kText && i && i->address() == pc &&
                (cause == 2 || value == bad.base);
      return true;
    });
    advance(cpu, 1);
    const auto& g = cpu.state()->gim;
    check(traps == 1 && matched && g.bytes_read == 0 && g.bytes_written == 0 &&
          g.count == decltype(g.count){} && !g.weights.ready(1) &&
          get<Word>(cpu, kData) == 0x65432100, "Wrong trap or side effect for " + std::to_string(bad.word));
  }
  rvTop cpu("overflow");
  start(cpu, parse("vld tv1, x10\nvld lv1, x10\noutprod w2, tv1, lv1\n"
                   "mst w2, 64(x10)\nmst w2.w, 96(x10)"));
  put(cpu, kData, gim::Input{-32768, 1, 32767});
  put(cpu, kData + 64, Word{0xdeadbeef});
  int traps = 0;
  cpu.state()->set_on_trap([&](bool, std::uint64_t, std::uint64_t cause, std::uint64_t pc,
                              const Instruction*) {
    if (cause == 2 && pc == kText + 12) ++traps;
    return true;
  });
  advance(cpu, 5);
  check(traps == 1 && get<Word>(cpu, kData + 64) == 0xdeadbeef &&
        get<Matrix>(cpu, kData + 96)[0] == 1073741824 && cpu.state()->gim.count[MST] == 1,
        "Lossy store must fail atomically and wide retry must succeed");
  std::cout << "PASS: 18 invalid encodings, operands or accesses plus lossless wide-store recovery\n";
}

void random_programs() {
  std::mt19937 random(554);
  auto fill = [&](auto& row) {
    for (auto& x : row) x = static_cast<int>(random() & 0xffffu) - 32768;
  };
  const auto code = parse("mld w1, x10\nvld tv1, x11\nvld lv1, x13\n"
                          "mmpy rv1, w1, tv1\nmmpyt bv1, w1, lv1\noutprod w2, tv1, lv1\n"
                          "vst rv1, x12\nvst bv1, x14\nmst w2.w, x15");
  for (int trial = 0; trial < 128; ++trial) {
    gim::Data data{};
    data.inputs.resize(2);
    for (auto& row : data.weights) fill(row);
    for (auto& row : data.inputs) fill(row);
    run_linear(code, data, true);
  }
  std::cout << "PASS: 128 full-range linear programs with forward, transpose and outer product, seed 554\n";
  for (unsigned k = 1; k <= 8; ++k) {
    const gim::Kernel spec{"Weights", "Inputs", "Results", k};
    for (int trial = 0; trial < 100; ++trial) {
      gim::Data data{};
      data.inputs.resize(k);
      for (auto& row : data.weights) fill(row);
      for (auto& row : data.inputs) fill(row);
      const auto a = run_batch(spec, gim::Schedule::retention, data);
      const auto b = run_batch(spec, gim::Schedule::reload, data);
      check(a.results == b.results && a.instructions == 1 + 3*k && b.instructions == 4*k &&
            a.core.bytes_read == 18 + 6*k && b.core.bytes_read == 24*k &&
            a.core.bytes_written == 24*k && b.core.bytes_written == 24*k, "Schedule formulas");
    }
  }
  std::cout << "PASS: 800 random matvec batches, K=1..8, both schedules on MPACT-Sim, seed 554\n";
}
}  // namespace

int main() try {
  encoding();
  memory_paths();
  cached();
  faults();
  random_programs();
  std::cout << "PASS: GIM integration tests\n";
  return 0;
} catch (const std::exception& e) {
  std::cerr << "FAIL: " << e.what() << '\n';
  return 1;
}
