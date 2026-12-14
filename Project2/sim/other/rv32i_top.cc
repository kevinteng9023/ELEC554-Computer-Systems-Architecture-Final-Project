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

#include "sim/other/rv32i_top.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

#include "absl/functional/bind_front.h"
#include "absl/log/check.h"
#include "absl/log/log.h"
#include "absl/status/status.h"
#include "absl/strings/str_cat.h"
#include "mpact/sim/generic/data_buffer.h"
#include "mpact/sim/generic/type_helpers.h"
#include "riscv/riscv32_htif_semihost.h"
#include "riscv/riscv_action_point.h"
#include "riscv/riscv_breakpoint.h"

namespace mpact {
namespace sim {
namespace codelab {


using generic::DataBuffer;
using riscv::RiscVXlen;

constexpr char kRiscV32Name[] = "RiscV";
constexpr char kRegisterAliases[32][6] = {
    "zero", "ra", "sp", "gp", "tp",  "t0",  "t1", "t2", "s0", "s1", "a0",
    "a1",   "a2", "a3", "a4", "a5",  "a6",  "a7", "s2", "s3", "s4", "s5",
    "s6",   "s7", "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"};

RV32ITop::RV32ITop(std::string name, uint64_t max_instructions,
                   std::optional<uint32_t> stop_pc)
    : Component(name),
      max_instructions_(max_instructions),
      stop_pc_(stop_pc),
      counter_num_instructions_("num_instructions", 0) {
  // Using a single flat memory for this core.
  memory_ = new util::FlatDemandMemory(0);
  // Create the simulation state.
  state_ = new RiscVState(kRiscV32Name, RiscVXlen::RV32, memory_);
  pc_ = state_->GetRegister<RV32Register>(RiscVState::kPcName).first;
  // Set up the decoder and decode cache.
  rv32_decoder_ = new RiscV32Decoder(state_, memory_);
  rv32_decode_cache_ =
      generic::DecodeCache::Create({16 * 1024, 2}, rv32_decoder_);
  // Register instruction opcode counters.
  for (int i = 0; i < static_cast<int>(OpcodeEnum::kPastMaxValue); i++) {
    counter_opcode_[i].Initialize(absl::StrCat("num_", kOpcodeNames[i]), 0);
    CHECK_OK(AddCounter(&counter_opcode_[i]));
  }
  // Register instruction counter.
  CHECK_OK(AddCounter(&counter_num_instructions_))
      << "Failed to register counter";

  rv_ap_manager_ = new RiscVActionPointManager(
      memory_,
      absl::bind_front(&generic::DecodeCache::Invalidate, rv32_decode_cache_));
  rv_bp_manager_ = new RiscVBreakpointManager(
      rv_ap_manager_,
      [this](HaltReason halt_reason) { RequestHalt(halt_reason, nullptr); });
  // Set the software breakpoint callback.
  state_->AddEbreakHandler([this](const Instruction *inst) -> bool {
    // If there is a breakpoint, handle it and return true to signal that
    // the ebreak has been handled. Otherwise return false.
    if ((inst != nullptr) && (HasBreakpoint(inst->address()))) {
      RequestHalt(HaltReason::kSoftwareBreakpoint, inst);
      return true;
    }
    return false;
  });
  // Stop at an unhandled synchronous exception. A new PC buffer tells
  // both Step and Run to retain the faulting instruction's address.
  state_->set_on_trap([this](bool, uint64_t value, uint64_t cause,
                            uint64_t epc, const Instruction *inst) {
    LOG(ERROR) << "RV32I exception " << cause << " at PC 0x" << absl::Hex(epc)
               << ", value 0x" << absl::Hex(value);
    auto *target = state_->db_factory()->Allocate<uint32_t>(1);
    target->Set<uint32_t>(0, static_cast<uint32_t>(epc));
    pc_->SetDataBuffer(target);
    target->DecRef();
    RequestHalt(HaltReason::kSimulatorError, inst);
    return true;
  });
  // Make sure the architectural and abi register aliases are added.
  for (int i = 0; i < 32; i++) {
    std::string reg_name = absl::StrCat(RiscVState::kXregPrefix, i);
    (void)state_->AddRegister<RV32Register>(reg_name);
    (void)state_->AddRegisterAlias<RV32Register>(reg_name, kRegisterAliases[i]);
  }
}

RV32ITop::~RV32ITop() {
  (void)Halt();
  (void)Wait();

  delete rv32_semihost_;
  delete rv_bp_manager_;
  delete rv_ap_manager_;
  delete rv32_decode_cache_;
  delete rv32_decoder_;
  delete state_;
  delete watcher_;
  delete memory_;
}

absl::Status RV32ITop::Halt() {
  if (run_status_ != RunStatus::kHalted) {
    auto reason = HaltReason::kNone;
    halt_reason_.compare_exchange_strong(reason, HaltReason::kUserRequest);
  }
  return absl::OkStatus();
}

bool RV32ITop::BeginExecution(RunStatus mode) {
  // A fast run may finish before the debugger calls Wait.
  if (worker_.joinable()) worker_.join();
  const auto old = halt_reason_.exchange(HaltReason::kNone);
  run_status_ = mode;
  return old == HaltReason::kSoftwareBreakpoint;
}

uint64_t RV32ITop::Execute(uint64_t steps, bool resume_breakpoint) {
  uint64_t count = 0;
  auto *pc_db = pc_->data_buffer();
  uint32_t pc = pc_db->Get<uint32_t>(0);
  while (halt_reason_ == HaltReason::kNone) {
    // Reaching the requested PC or finishing a Step exactly at N succeeds.
    // A failed budget check never fetches or executes instruction N + 1.
    if (stop_pc_ && pc == *stop_pc_) {
      halt_reason_ = HaltReason::kProgramDone;
      break;
    }
    if (steps != 0 && count == steps) break;
    if (counter_num_instructions_.GetValue() >= max_instructions_) {
      halt_reason_ = kInstructionLimit;
      break;
    }

    const bool restore = resume_breakpoint && HasBreakpoint(pc);
    resume_breakpoint = false;
    if (restore && !rv_bp_manager_->DisableBreakpoint(pc).ok()) {
      halt_reason_ = HaltReason::kSimulatorError;
      break;
    }
    auto *inst = rv32_decode_cache_->GetDecodedInstruction(pc);
    inst->Execute(nullptr);
    // A debugger-inserted breakpoint is not a guest instruction.
    if (halt_reason_ == HaltReason::kSoftwareBreakpoint && !restore) break;

    previous_pc_ = pc;
    counter_opcode_[inst->opcode()].Increment(1);
    counter_num_instructions_.Increment(1);
    ++count;
    auto *next_db = pc_->data_buffer();
    pc = (next_db == pc_db) ? pc + inst->size() : next_db->Get<uint32_t>(0);
    pc_db = next_db;
    if (restore && !rv_bp_manager_->EnableBreakpoint(previous_pc_).ok()) {
      halt_reason_ = HaltReason::kSimulatorError;
      break;
    }
  }
  pc_db->Set<uint32_t>(0, pc);
  run_status_ = RunStatus::kHalted;
  return count;
}

absl::StatusOr<int> RV32ITop::Step(int num) {
  if (num <= 0) return absl::InvalidArgumentError("Step count must be > 0");
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError("Step requires a halted core");
  }
  const bool resume = BeginExecution(RunStatus::kSingleStep);
  return static_cast<int>(Execute(num, resume));
}

absl::Status RV32ITop::Run() {
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError("Run requires a halted core");
  }
  const bool resume = BeginExecution(RunStatus::kRunning);
  worker_ = std::thread([this, resume]() { Execute(0, resume); });
  return absl::OkStatus();
}

absl::Status RV32ITop::Wait() {
  if (worker_.joinable()) worker_.join();
  return absl::OkStatus();
}

absl::StatusOr<RV32ITop::RunStatus> RV32ITop::GetRunStatus() {
  return run_status_.load();
}

absl::StatusOr<RV32ITop::HaltReasonValueType> RV32ITop::GetLastHaltReason() {
  return static_cast<HaltReasonValueType>(halt_reason_.load());
}

absl::StatusOr<uint64_t> RV32ITop::ReadRegister(const std::string &name) {
  // The registers aren't protected by a mutex, so let's not read them while
  // the simulator is running.
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError("ReadRegister: Core must be halted");
  }
  auto iter = state_->registers()->find(name);
  // Was the register found?
  if (iter == state_->registers()->end())
    return absl::NotFoundError(absl::StrCat("Register '", name, "' not found"));

  auto *db = (iter->second)->data_buffer();
  uint64_t value;
  switch (db->size<uint8_t>()) {
    case 1:
      value = static_cast<uint64_t>(db->Get<uint8_t>(0));
      return value;
    case 2:
      value = static_cast<uint64_t>(db->Get<uint16_t>(0));
      return value;
    case 4:
      value = static_cast<uint64_t>(db->Get<uint32_t>(0));
      return value;
    case 8:
      value = static_cast<uint64_t>(db->Get<uint64_t>(0));
      return value;
    default:
      return absl::InternalError("Register size is not 1, 2, 4, or 8 bytes");
  }
}

absl::Status RV32ITop::WriteRegister(const std::string &name, uint64_t value) {
  // The registers aren't protected by a mutex, so let's not read them while
  // the simulator is running.
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError("WriteRegister: Core must be halted");
  }
  auto iter = state_->registers()->find(name);
  // Was the register found?
  if (iter == state_->registers()->end())
    return absl::NotFoundError(absl::StrCat("Register '", name, "' not found"));

  // The debugger must respect the architectural zero register as well.
  if (name == "x0" || name == "zero") return absl::OkStatus();

  // If stopped at a software breakpoint and the pc is changed, change the
  // halt reason, since the next instruction won't be were we stopped.
  if ((name == "pc") && (halt_reason_ == HaltReason::kSoftwareBreakpoint)) {
    halt_reason_ = HaltReason::kNone;
  }

  auto *db = (iter->second)->data_buffer();
  switch (db->size<uint8_t>()) {
    case 1:
      db->Set<uint8_t>(0, static_cast<uint8_t>(value));
      break;
    case 2:
      db->Set<uint16_t>(0, static_cast<uint16_t>(value));
      break;
    case 4:
      db->Set<uint32_t>(0, static_cast<uint32_t>(value));
      break;
    case 8:
      db->Set<uint64_t>(0, static_cast<uint64_t>(value));
      break;
    default:
      return absl::InternalError("Register size is not 1, 2, 4, or 8 bytes");
  }
  return absl::OkStatus();
}

absl::StatusOr<DataBuffer *> RV32ITop::GetRegisterDataBuffer(
    const std::string &name) {
  // The registers aren't protected by a mutex, so let's not access them while
  // the simulator is running.
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError(
        "GetRegisterDataBuffer: Core must be halted");
  }
  auto iter = state_->registers()->find(name);
  if (iter == state_->registers()->end()) {
    return absl::NotFoundError(absl::StrCat("Register '", name, "' not found"));
  }
  return iter->second->data_buffer();
}

absl::StatusOr<size_t> RV32ITop::ReadMemory(uint64_t address, void *buffer,
                                            size_t length) {
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError("ReadMemory: Core must be halted");
  }
  auto *db = db_factory_.Allocate(length);
  // Load bypassing any watch points/semihosting.
  state_->memory()->Load(address, db, nullptr, nullptr);
  std::memcpy(buffer, db->raw_ptr(), length);
  db->DecRef();
  return length;
}

absl::StatusOr<size_t> RV32ITop::WriteMemory(uint64_t address,
                                             const void *buffer,
                                             size_t length) {
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError("WriteMemory: Core must be halted");
  }
  auto *db = db_factory_.Allocate(length);
  std::memcpy(db->raw_ptr(), buffer, length);
  // Store bypassing any watch points/semihosting.
  state_->memory()->Store(address, db);
  db->DecRef();
  return length;
}

bool RV32ITop::HasBreakpoint(uint64_t address) {
  return rv_bp_manager_->HasBreakpoint(address);
}

absl::Status RV32ITop::SetSwBreakpoint(uint64_t address) {
  // Don't try if the simulator is running.
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError(
        "SetSwBreakpoint: Core must be halted");
  }
  // If there is no breakpoint manager, return an error.
  if (rv_bp_manager_ == nullptr) {
    return absl::InternalError("Breakpoints are not enabled");
  }
  // Try setting the breakpoint.
  return rv_bp_manager_->SetBreakpoint(address);
}

absl::Status RV32ITop::ClearSwBreakpoint(uint64_t address) {
  // Don't try if the simulator is running.
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError(
        "ClearSwBreakpoing: Core must be halted");
  }
  if (rv_bp_manager_ == nullptr) {
    return absl::InternalError("Breakpoints are not enabled");
  }
  return rv_bp_manager_->ClearBreakpoint(address);
}

absl::Status RV32ITop::ClearAllSwBreakpoints() {
  // Don't try if the simulator is running.
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError(
        "ClearAllSwBreakpoints: Core must be halted");
  }
  if (rv_bp_manager_ == nullptr) {
    return absl::InternalError("Breakpoints are not enabled");
  }
  rv_bp_manager_->ClearAllBreakpoints();
  return absl::OkStatus();
}

absl::StatusOr<Instruction *> RV32ITop::GetInstruction(uint64_t address) {
  auto inst = rv32_decode_cache_->GetDecodedInstruction(address);
  return inst;
}

absl::StatusOr<std::string> RV32ITop::GetDisassembly(uint64_t address) {
  // Don't try if the simulator is running.
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError("GetDissasembly: Core must be halted");
  }

  Instruction *inst;
  // If requesting the disassembly for an instruction at a breakpoint, return
  // that of the original instruction instead.
  if (rv_bp_manager_->IsBreakpoint(address)) {
    auto bp_pc = address;
    // Disable the breakpoint.
    auto status = rv_bp_manager_->DisableBreakpoint(bp_pc);
    if (!status.ok()) return status;
    // Get the real instruction.
    inst = rv32_decode_cache_->GetDecodedInstruction(bp_pc);
    // Re-enable the breakpoint.
    status = rv_bp_manager_->EnableBreakpoint(bp_pc);
    if (!status.ok()) return status;
  } else {
    // If not at the breakpoint, or requesting a different instruction,
    inst = rv32_decode_cache_->GetDecodedInstruction(address);
  }
  return inst != nullptr ? inst->AsString() : "Invalid instruction";
}

absl::Status RV32ITop::SetUpSemiHosting(const SemiHostAddresses &magic) {
  // Don't try if the simulator is running.
  if (run_status_ != RunStatus::kHalted) {
    return absl::FailedPreconditionError(
        "SetupSemihosting: Core must be halted");
  }
  watcher_ = new util::MemoryWatcher(memory_);
  rv32_semihost_ = new RiscV32HtifSemiHost(
      watcher_, memory_, magic,
      [this]() { RequestHalt(HaltReason::kSemihostHaltRequest, nullptr); },
      [this](std::string error) {
        LOG(ERROR) << error;
        RequestHalt(HaltReason::kSimulatorError, nullptr);
      });
  state_->set_memory(watcher_);
  return absl::OkStatus();
}

void RV32ITop::RequestHalt(HaltReason halt_reason, const Instruction *inst) {
  halt_reason_ = halt_reason;
}

}  // namespace codelab
}  // namespace sim
}  // namespace mpact
