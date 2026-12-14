#pragma once
#include <iosfwd>
#include "sim/frontend.h"

namespace gim_mpact {
constexpr Word kText = 0x80000000, kData = 0x80001000;
// Matrix, top, right, left, bottom and outer product, respectively.
constexpr Word kBase[] = {kData, kData + 32, kData + 128, kData + 96, kData + 384, kData + 448};

struct BatchResult {
  gim::Results results;
  Core core;
  std::uint64_t instructions;
};

BatchResult run_batch(const gim::Kernel& k, gim::Schedule schedule,
                      const gim::Data& data, std::ostream* trace = nullptr);
void run_linear(const Code& code, const gim::Data& data, bool wide,
                std::ostream* trace = nullptr);
}  // namespace gim_mpact
