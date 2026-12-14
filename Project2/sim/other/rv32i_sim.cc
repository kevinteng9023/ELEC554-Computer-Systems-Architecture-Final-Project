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

#include <signal.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "absl/flags/flag.h"
#include "absl/flags/parse.h"
#include "mpact/sim/proto/component_data.pb.h"
#include "mpact/sim/util/program_loader/elf_program_loader.h"
#include "sim/other/rv32i_top.h"
#include "riscv/debug_command_shell.h"
#include "riscv/riscv32_htif_semihost.h"
#include "src/google/protobuf/text_format.h"

using ::mpact::sim::proto::ComponentData;
using ::mpact::sim::riscv::RiscV32HtifSemiHost;
using ::mpact::sim::codelab::RV32ITop;
using HaltReason = RV32ITop::HaltReason;

// Flags for specifying interactive mode.
ABSL_FLAG(bool, i, false, "Interactive mode");
ABSL_FLAG(bool, interactive, false, "Interactive mode");
ABSL_FLAG(std::string, output_dir, "", "Directory for counter and CSV files");
ABSL_FLAG(uint64_t, max_instructions, RV32ITop::kDefaultMaxInstructions,
          "Positive instruction budget shared by all run and step commands");
ABSL_FLAG(int64_t, stop_pc, -1,
          "Stop successfully before fetching this RV32I address (-1 disables)");

// Static pointer to the top instance. Used by the control-C handler.
static mpact::sim::codelab::RV32ITop *top = nullptr;

// Control-c handler to interrupt any running simulation.
static void sim_sigint_handler(int arg) {
  if (top != nullptr) {
    (void)top->Halt();
    return;
  } else {
    exit(-1);
  }
}

// Helper function to get the magic semihosting addresses from the loader.
static bool GetMagicAddresses(mpact::sim::util::ElfProgramLoader *loader,
                              RiscV32HtifSemiHost::SemiHostAddresses *magic) {
  auto result = loader->GetSymbol("tohost_ready");
  if (!result.ok()) return false;
  magic->tohost_ready = result.value().first;

  result = loader->GetSymbol("tohost");
  if (!result.ok()) return false;
  magic->tohost = result.value().first;

  result = loader->GetSymbol("fromhost_ready");
  if (!result.ok()) return false;
  magic->fromhost_ready = result.value().first;

  result = loader->GetSymbol("fromhost");
  if (!result.ok()) return false;
  magic->fromhost = result.value().first;

  return true;
}

static std::string HexPC(uint32_t pc) {
  std::ostringstream os;
  os << "0x" << std::hex << std::setfill('0') << std::setw(8) << pc;
  return os.str();
}

static std::string Mnemonic(std::string name) {
  // Normalize the codelab's separate decoder variants for the same CSR op.
  if (name == "Csrs" || name == "CsrsNw") return "CSRRS";
  if (name == "CsrwNr") return "CSRRW";
  if (name == "none") return "ILLEGAL";
  for (char &c : name) c = std::toupper(static_cast<unsigned char>(c));
  return name;
}

static bool SaveStatistics(RV32ITop &cpu, const std::string &prefix) {
  ComponentData data;
  const auto status = cpu.Export(&data);
  if (!status.ok()) {
    std::cerr << "Could not export counters: " << status.message() << '\n';
    return false;
  }
  std::string serialized;
  if (!google::protobuf::TextFormat::PrintToString(data, &serialized))
    return false;
  std::ofstream proto(prefix + ".proto");
  proto << serialized;
  proto.close();
  if (!proto) {
    std::cerr << "Cannot write " << prefix << ".proto\n";
    return false;
  }

  // Use the simulator's existing counters, including a partial run on failure.
  const uint64_t total = cpu.instruction_count();
  uint64_t sum = 0;
  std::map<std::string, uint64_t> counts;
  for (const auto &entry : data.statistics()) {
    const auto &key = entry.name();
    if (key.compare(0, 4, "num_") != 0 || key == "num_instructions" ||
        !entry.has_uint64_value() || entry.uint64_value() == 0) continue;
    counts[Mnemonic(key.substr(4))] += entry.uint64_value();
    sum += entry.uint64_value();
  }
  if (sum != total) {
    std::cerr << "Opcode counts do not match the instruction count\n";
    return false;
  }

  std::vector<std::pair<std::string, uint64_t>> rows(counts.begin(), counts.end());
  std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
    return a.second != b.second ? a.second > b.second : a.first < b.first;
  });
  std::ofstream csv(prefix + ".stats.csv");
  csv << "Instruction,Count,Percentage\n" << std::fixed << std::setprecision(6);
  std::ostringstream table;
  table << "\nInstruction         Count     Share\n"
        << std::fixed << std::setprecision(2);
  auto emit = [&](const std::string &name, uint64_t n) {
    const double percent = total == 0 ? 0.0 : (100.0 * n) / total;
    csv << name << ',' << n << ',' << percent << '\n';
    table << std::left << std::setw(14) << name << std::right
          << std::setw(11) << n << std::setw(9) << percent << "%\n";
  };
  for (const auto &row : rows) emit(row.first, row.second);
  emit("TOTAL", total);
  csv.close();
  if (!csv) {
    std::cerr << "Cannot write " << prefix << ".stats.csv\n";
    return false;
  }
  std::cout << table.str() << "Statistics: " << prefix << ".stats.csv\n";
  return true;
}

int main(int argc, char **argv) {
  const auto args = absl::ParseCommandLine(argc, argv);
  if (args.size() != 2) {
    std::cerr << "Usage: rv32i_sim [--max_instructions=N] [--stop_pc=ADDRESS] "
                 "[--output_dir=DIR] [-i] program.elf\n";
    return 1;
  }
  const uint64_t limit = absl::GetFlag(FLAGS_max_instructions);
  const int64_t target = absl::GetFlag(FLAGS_stop_pc);
  if (limit == 0) {
    std::cerr << "--max_instructions must be a positive integer\n";
    return 1;
  }
  if (target != -1 && (target < 0 || target > UINT32_MAX || (target & 3))) {
    std::cerr << "--stop_pc must be a four-byte-aligned 32-bit address\n";
    return 1;
  }
  std::optional<uint32_t> stop_pc;
  if (target != -1) stop_pc = static_cast<uint32_t>(target);
  const std::string input = args[1];
  std::string name = input.substr(input.find_last_of('/') + 1);
  const auto dot = name.rfind('.');
  if (dot != std::string::npos && dot > 0) name.erase(dot);
  const auto dir = absl::GetFlag(FLAGS_output_dir);
  const std::string prefix = (dir.empty() ? "." : dir) + "/" + name;

  RV32ITop cpu("RV32I", limit, stop_pc);
  mpact::sim::util::ElfProgramLoader loader(cpu.memory());
  auto loaded = loader.LoadProgram(input);
  if (!loaded.ok()) {
    std::cerr << "Cannot load " << input << ": " << loaded.status().message() << '\n';
    return 1;
  }
  auto written = cpu.WriteRegister("pc", *loaded);
  if (!written.ok()) {
    std::cerr << "Cannot set PC: " << written.message() << '\n';
    return 1;
  }
  RiscV32HtifSemiHost::SemiHostAddresses magic;
  if (GetMagicAddresses(&loader, &magic) && !cpu.SetUpSemiHosting(magic).ok()) {
    std::cerr << "Failed to set up semihosting\n";
    return 1;
  }
  top = &cpu;
  struct sigaction sa = {};
  sigemptyset(&sa.sa_mask);
  sigaddset(&sa.sa_mask, SIGINT);
  sa.sa_handler = &sim_sigint_handler;
  sigaction(SIGINT, &sa, nullptr);

  const bool interactive = absl::GetFlag(FLAGS_i) || absl::GetFlag(FLAGS_interactive);
  if (interactive) {
    mpact::sim::riscv::DebugCommandShell shell;
    shell.AddCore({&cpu, [&loader]() { return &loader; }});
    shell.Run(std::cin, std::cout);
    (void)cpu.Halt();  // The user may have left an asynchronous run active.
  } else {
    std::cerr << "Starting simulation\n";
    auto run = cpu.Run();
    if (!run.ok()) {
      std::cerr << run.message() << '\n';
      return 1;
    }
  }
  const auto waited = cpu.Wait();
  top = nullptr;
  if (!waited.ok()) {
    std::cerr << waited.message() << '\n';
    return 1;
  }

  int result = 0;
  std::string reason;
  switch (cpu.halt_reason()) {
    case RV32ITop::kInstructionLimit:
      reason = "instruction_limit";
      result = 2;
      std::cerr << "\nERROR: Instruction limit reached\n";
      break;
    case HaltReason::kProgramDone: reason = "stop_pc"; break;
    case HaltReason::kSemihostHaltRequest: reason = "program_exit"; break;
    case HaltReason::kSoftwareBreakpoint: reason = "breakpoint"; break;
    case HaltReason::kUserRequest: reason = "interrupted"; result = 130; break;
    case HaltReason::kNone: reason = "debugger_exit"; break;
    default: reason = "simulator_error"; result = 1; break;
  }
  const auto pc = cpu.ReadRegister("pc");
  if (!pc.ok()) return 1;
  if (!interactive && result == 0) std::cerr << "Simulation done\n";
  std::cout << "\nStop reason: " << reason
            << "\nInstruction limit: " << limit
            << "\nInstructions executed: " << cpu.instruction_count()
            << "\nLast PC: " << (cpu.instruction_count() ? HexPC(cpu.last_pc()) : "N/A")
            << "\nNext PC: " << HexPC(*pc) << '\n';
  if (!SaveStatistics(cpu, prefix)) return 1;
  return result;
}
