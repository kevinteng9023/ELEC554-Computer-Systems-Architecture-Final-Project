#pragma once
#include "mpact/sim/generic/instruction.h"

namespace mpact::sim::codelab {
void GimMld(generic::Instruction*);
void GimMst(generic::Instruction*);
void GimVld(generic::Instruction*);
void GimVst(generic::Instruction*);
void GimMmpy(generic::Instruction*);
void GimMmpyt(generic::Instruction*);
void GimOutprod(generic::Instruction*);
}  // namespace mpact::sim::codelab
