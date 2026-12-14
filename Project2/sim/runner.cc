#include "sim/runner.h"

#include <iomanip>
#include <numeric>
#include <ostream>
#include <stdexcept>
#include <string>

#include "sim/other/rv32i_top.h"
#include "sim/other/riscv_simple_state.h"
#include "sim/riscv_isa_decoder/riscv32i_enums.h"
#include "mpact/sim/generic/instruction.h"

namespace gim_mpact {
namespace {
using Cpu = mpact::sim::codelab::RV32ITop;
using Enum = mpact::sim::codelab::OpcodeEnum;
constexpr Enum expected[] = {Enum::kMld, Enum::kMst, Enum::kVld, Enum::kVst,
                             Enum::kMmpy, Enum::kMmpyt, Enum::kOutprod};

void check(bool ok, const std::string& msg) {
  if (!ok) throw std::runtime_error(msg);
}

void put(Cpu& cpu, Word at, const void* src, std::size_t bytes) {
  const auto n = cpu.WriteMemory(at, src, bytes);
  check(n.ok() && *n == bytes, "Failed to initialize memory");
}

template <class T>
T get(Cpu& cpu, Word at) {
  T v{};
  const auto n = cpu.ReadMemory(at, &v, sizeof(v));
  check(n.ok() && *n == sizeof(v), "Failed to read memory");
  return v;
}

void execute(Cpu& cpu, const Code& code, const gim::Data& data, std::ostream* trace) {
  static_assert(sizeof(gim::Input) == 6 && sizeof(gim::Matrix) == 18 &&
                sizeof(gim::Result) == 24, "Unexpected array layout");
  const std::uint16_t one = 1;
  check(*reinterpret_cast<const unsigned char*>(&one) == 1, "Use a little-endian host");
  check(!code.empty() && code.size() <= 1024, "Code must fit the 4 KiB text region");
  check(!data.inputs.empty() && data.inputs.size() <= 8, "Expected 1 to 8 input vectors");
  put(cpu, kText, code.data(), code.size() * 4);
  put(cpu, kBase[0], &data.weights, sizeof(data.weights));
  put(cpu, kBase[1], data.inputs.data(), data.inputs.size() * 6);
  if (data.inputs.size() >= 2) put(cpu, kBase[3], &data.inputs[1], 6);
  for (unsigned j = 0; j < 6; ++j) {
    check(cpu.WriteRegister("x" + std::to_string(j + 10), kBase[j]).ok(), "Cannot set base");
  }
  check(cpu.WriteRegister("pc", kText).ok(), "Cannot set entry PC");
  for (std::size_t j = 0; j < code.size(); ++j) {
    const Word pc = kText + 4 * j;
    auto inst = cpu.GetInstruction(pc);
    const Word f3 = (code[j] >> 12) & 7;
    check(inst.ok() && *inst && (*inst)->size() == 4 && f3 < 7 &&
          (*inst)->opcode() == static_cast<int>(expected[f3]), "MPACT decode mismatch");
    if (trace) {
      *trace << std::hex << std::setfill('0') << "0x" << std::setw(8) << pc
             << "  0x" << std::setw(8) << code[j] << std::dec << std::setfill(' ')
             << "  " << (*inst)->AsString() << '\n';
    }
  }
  const auto n = cpu.Step(static_cast<int>(code.size()));
  const auto next = cpu.ReadRegister("pc");
  check(n.ok() && std::size_t(*n) == code.size() && next.ok() &&
        *next == kText + 4 * code.size(), "MPACT execution stopped early");
  const auto& c = cpu.state()->gim.count;
  check(cpu.instruction_count() == code.size() &&
        std::accumulate(c.begin(), c.end(), std::uint64_t{}) == code.size(),
        "A decoded operation did not complete");
  for (unsigned j = 0; j < 6; ++j) {
    const auto reg = cpu.ReadRegister("x" + std::to_string(j + 10));
    check(reg.ok() && *reg == kBase[j], "Custom instruction modified a base register");
  }
}
}  // namespace

BatchResult run_batch(const gim::Kernel& k, gim::Schedule schedule,
                      const gim::Data& data, std::ostream* trace) {
  const auto program = gim::compile(k, schedule);
  check(k.batch == data.inputs.size(), "Mismatched kernel and input lengths");
  const auto code = lower(k, program);
  Cpu cpu("batch");
  execute(cpu, code, data, trace);
  const auto& g = cpu.state()->gim;
  const auto original = gim::execute(k, program, data);
  const auto& t = original.traffic;
  gim::Results y;
  for (std::size_t j = 0; j < k.batch; ++j) {
    y.push_back(get<gim::Result>(cpu, kBase[2] + 24 * j));
    if (trace) *trace << "Y[" << j << "] = " << gim::show(y.back()) << '\n';
  }
  check(gim::reference(data) == y && original.results == y, "Matvec result mismatch");
  check(cpu.instruction_count() == t.count() && g.count[MLD] == t.mld &&
        g.count[VLD] == t.vld && g.count[MMPY] == t.mmpy && g.count[VST] == t.vst &&
        g.bytes_read == 2 * (t.weights + t.inputs) && g.bytes_written == 8 * t.outputs,
        "Matvec counter mismatch");
  return {y, g, cpu.instruction_count()};
}

void run_linear(const Code& code, const gim::Data& data, bool wide, std::ostream* trace) {
  check(data.inputs.size() == 2, "Linear demo needs a top vector and a left vector");
  Cpu cpu("linear");
  execute(cpu, code, data, trace);
  const auto& g = cpu.state()->gim;
  const auto rv = get<gim::Result>(cpu, kBase[2]);
  const auto bv = get<gim::Result>(cpu, kBase[4]);
  const auto& w = data.weights;
  const auto& tv = data.inputs[0];
  const auto& lv = data.inputs[1];
  const auto reference = gim::reference(data).front();
  const std::array<std::uint64_t, 7> counts{1, 1, 2, 2, 1, 1, 1};
  check(g.count == counts && g.bytes_read == 30 && g.bytes_written == (wide ? 84u : 66u),
        "Unexpected linear instruction mix or byte total");
  check(rv == reference && g.edge[RV].ready(1) && g.edge[RV].value[1] == reference, "Wrong W x TV");
  check(g.weights.ready(1) && g.weights.ready(2) && g.edge[BV].ready(1), "Missing results");
  check(get<gim::Matrix>(cpu, kBase[0]) == w, "Input memory changed");
  for (int c = 0; c < 3; ++c) {
    const auto dot = std::int64_t(w[0][c]) * lv[0] + std::int64_t(w[1][c]) * lv[1] +
                     std::int64_t(w[2][c]) * lv[2];
    check(bv[c] == dot && g.edge[BV].value[1][c] == dot, "Wrong transpose result");
    for (int r = 0; r < 3; ++r) {
      const int j = 3 * r + c;
      const auto product = std::int32_t(lv[r]) * tv[c];
      const auto stored = wide ? get<std::int32_t>(cpu, kBase[5] + 4 * j)
                               : get<std::int16_t>(cpu, kBase[5] + 2 * j);
      check(stored == product && g.weights.value[2][j] == product, "Wrong outer product");
      check(g.weights.value[1][j] == w[r][c], "W1 was overwritten");
    }
  }
  if (trace) {
    *trace << "RV1 = " << gim::show(rv) << "\nBV1 = " << gim::show(bv) << "\nW2 =\n";
    for (int r = 0; r < 3; ++r) {
      const auto& a = g.weights.value[2];
      *trace << "  [" << a[3*r] << ", " << a[3*r+1] << ", " << a[3*r+2] << "]\n";
    }
    *trace << "PASS: all 7 GIM opcodes, " << cpu.instruction_count()
           << " issued instructions, " << g.bytes_read << " bytes read, "
           << g.bytes_written << " bytes written\nPASS: all 15 output elements and original W1\n";
  }
}
}  // namespace gim_mpact
