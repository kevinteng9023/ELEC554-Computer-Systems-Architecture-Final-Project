// ELEC 554 changes adapt the MPACT-Sim codelab for the combined RV32I and GIM simulator.
// ELEC 554. Exercise both execution paths without using the host clock.
#include <cstdint>
#include <iostream>

#include "sim/other/rv32i_top.h"

namespace {
using Cpu = mpact::sim::codelab::RV32ITop;
using Reason = Cpu::HaltReason;
constexpr uint32_t kStart = 0x1000;
constexpr uint32_t kAddi = 0x00108093;  // addi x1, x1, 1
constexpr uint32_t kSpin = 0x0000006f;  // jal x0, 0

bool Prepare(Cpu &cpu, uint32_t first = kAddi) {
  const uint32_t program[] = {first, kAddi, kSpin};
  auto n = cpu.WriteMemory(kStart, program, sizeof(program));
  return n.ok() && *n == sizeof(program) &&
         cpu.WriteRegister("pc", kStart).ok();
}

bool State(Cpu &cpu, uint64_t n, uint32_t pc, uint32_t x1, Reason reason) {
  auto p = cpu.ReadRegister("pc");
  auto x = cpu.ReadRegister("x1");
  return p.ok() && *p == pc && x.ok() && *x == x1 &&
         cpu.instruction_count() == n && cpu.halt_reason() == reason;
}

bool Step(Cpu &cpu, int request, int expected) {
  auto actual = cpu.Step(request);
  return actual.ok() && *actual == expected;
}

bool Run(Cpu &cpu) { return cpu.Run().ok() && cpu.Wait().ok(); }

bool LimitOne() {
  Cpu cpu("one", 1);
  return Prepare(cpu) && Run(cpu) &&
         State(cpu, 1, kStart + 4, 1, Cpu::kInstructionLimit) &&
         cpu.last_pc() == kStart;
}

bool StepBudget() {
  Cpu cpu("step", 2);
  return Prepare(cpu) && Step(cpu, 1, 1) && Step(cpu, 9, 1) &&
         State(cpu, 2, kStart + 8, 2, Cpu::kInstructionLimit) &&
         Step(cpu, 1, 0) && Run(cpu) &&
         State(cpu, 2, kStart + 8, 2, Cpu::kInstructionLimit);
}

bool MixedBudget() {
  Cpu cpu("mixed", 7);
  return Prepare(cpu) && Step(cpu, 1, 1) && Run(cpu) &&
         State(cpu, 7, kStart + 8, 2, Cpu::kInstructionLimit) &&
         cpu.last_pc() == kStart + 8;
}

bool Boundary() {
  Cpu cpu("exact", 2, kStart + 8);
  Cpu empty("empty", 2, kStart);
  Cpu stepped("stepped", 2);
  return Prepare(cpu) && Run(cpu) &&
         State(cpu, 2, kStart + 8, 2, Reason::kProgramDone) &&
         Prepare(empty) && Run(empty) &&
         State(empty, 0, kStart, 0, Reason::kProgramDone) &&
         Prepare(stepped) && Step(stepped, 2, 2) &&
         State(stepped, 2, kStart + 8, 2, Reason::kNone);
}

bool TrapOnFinalInstruction() {
  std::cerr << "Expected diagnostic for this test: exception 2 at PC 0x1000\n";
  Cpu cpu("trap", 1);
  return Prepare(cpu, 0xffffffff) && Run(cpu) &&
         State(cpu, 1, kStart, 0, Reason::kSimulatorError);
}

bool Breakpoint() {
  Cpu cpu("breakpoint", 2);
  return Prepare(cpu) && cpu.SetSwBreakpoint(kStart + 4).ok() && Run(cpu) &&
         State(cpu, 1, kStart + 4, 1, Reason::kSoftwareBreakpoint) &&
         Step(cpu, 1, 1) && Run(cpu) &&
         State(cpu, 2, kStart + 8, 2, Cpu::kInstructionLimit);
}
}  // namespace

int main() {
  struct Test { const char *name; bool (*run)(); };
  const Test tests[] = {
      {"limit 1 prevents the second ADDI from writing x1", LimitOne},
      {"multiple step commands share one nonrenewable limit", StepBudget},
      {"step followed by run uses only the remaining instructions", MixedBudget},
      {"exact and zero-step completion take precedence", Boundary},
      {"an exception at the limit remains an exception", TrapOnFinalInstruction},
      {"debugger breakpoints do not consume the budget", Breakpoint}};
  for (const auto &test : tests) {
    if (!test.run()) {
      std::cerr << "FAIL: " << test.name << '\n';
      return 1;
    }
    std::cout << "PASS: " << test.name << '\n';
  }
  return 0;
}
