#pragma once
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

#include "gim.hpp"
#include "sim/core.h"

namespace gim_mpact {
using Word = std::uint32_t;
using Code = std::vector<Word>;
inline constexpr const char* kName[] = {"mld", "mst", "vld", "vst", "mmpy", "mmpyt", "outprod"};

Word memory(Op op, unsigned selector, unsigned base, int offset = 0);
Word arithmetic(Op op, unsigned dst, unsigned a, unsigned b);
Code assemble(std::istream& input);
Code lower(const gim::Kernel& kernel, const gim::Program& program);
void emit(std::ostream& out, const Code& code);
}  // namespace gim_mpact
