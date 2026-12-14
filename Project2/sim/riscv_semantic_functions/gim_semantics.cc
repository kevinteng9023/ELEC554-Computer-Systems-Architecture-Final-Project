#include "sim/riscv_semantic_functions/gim_semantics.h"

#include <cstdint>
#include <limits>

#include "sim/core.h"
#include "sim/other/riscv_simple_state.h"
#include "mpact/sim/generic/data_buffer.h"

namespace mpact::sim::codelab {
namespace {
using namespace ::gim_mpact;
using Inst = generic::Instruction;
using State = riscv::RiscVState;
using U32 = std::uint32_t;
using I64 = std::int64_t;

State* state(Inst* i) { return static_cast<State*>(i->state()); }
U32 src(Inst* i, int index) { return i->Source(index)->AsUint32(0); }

void fault(Inst* i, unsigned cause = 2, U32 value = 0) {
  state(i)->Trap(false, value, cause, i->address(), i);
}

// Decode signed little-endian values without a signed shift or overflow.
I64 read_element(generic::DataBuffer* db, unsigned at, unsigned size) {
  std::uint64_t bits = 0;
  for (unsigned j = 0; j < size; ++j) {
    bits |= std::uint64_t(db->Get<std::uint8_t>(at + j)) << (8 * j);
  }
  const auto mask = std::numeric_limits<std::uint64_t>::max() >> (64 - 8 * size);
  if (bits & (std::uint64_t{1} << (8 * size - 1))) {
    return -1 - static_cast<I64>((~bits) & mask);
  }
  return static_cast<I64>(bits);
}

void transfer(Inst* i, Op op) {
  auto* s = state(i);
  auto& g = s->gim;
  const unsigned sel = src(i, 0);
  const bool matrix = op == MLD || op == MST;
  const bool load = op == MLD || op == VLD;
  const unsigned bank = matrix ? TV : sel >> 3;
  const unsigned slot = sel & (matrix ? 15u : 7u);
  if (slot > 2 || bank > BV) return fault(i);
  const unsigned width = matrix ? ((sel & 16) ? 4 : 2)
                                : ((bank == TV || bank == LV) ? 2 : 8);
  const unsigned n = matrix ? 9 : 3;
  const unsigned length = width * n;
  const U32 addr = src(i, 1) + src(i, 2);
  if (addr % width != 0) return fault(i, load ? 4 : 6, addr);
  if (std::uint64_t(addr) + length > (std::uint64_t{1} << 32)) {
    return fault(i, load ? 5 : 7, addr);
  }

  if (!load) {
    if (matrix ? !g.weights.ready(slot) : !g.edge[bank].ready(slot)) {
      return fault(i);
    }
    // Reject a lossy store before touching any bytes.
    if (matrix && width == 2) {
      for (auto x : g.weights.value[slot]) {
        if (x < -32768 || x > 32767) return fault(i);
      }
    }
  }
  auto* db = s->db_factory()->Allocate<std::uint8_t>(length);
  db->set_latency(0);
  if (load) {
    s->LoadMemory(i, addr, db, nullptr, nullptr);
    Matrix w{};
    Vector v{};
    for (unsigned j = 0; j < n; ++j) {
      const I64 x = read_element(db, width * j, width);
      if (matrix) w[j] = static_cast<std::int32_t>(x);
      else v[j] = x;
    }
    if (matrix) g.weights.write(slot, w);
    else g.edge[bank].write(slot, v);
    g.bytes_read += length;
  } else {
    for (unsigned j = 0; j < n; ++j) {
      const auto bits = static_cast<std::uint64_t>(
          matrix ? g.weights.value[slot][j] : g.edge[bank].value[slot][j]);
      for (unsigned k = 0; k < width; ++k) {
        db->Set<std::uint8_t>(j * width + k, static_cast<std::uint8_t>(bits >> (8 * k)));
      }
    }
    s->StoreMemory(i, addr, db);
    g.bytes_written += length;
  }
  db->DecRef();
  ++g.count[op];
}

void compute(Inst* i, Op op) {
  auto& g = state(i)->gim;
  const unsigned dst = src(i, 0), a = src(i, 1), b = src(i, 2);
  if (dst > 2) return fault(i);
  if (op == OUTPROD) {
    if (!g.edge[TV].ready(a) || !g.edge[LV].ready(b)) return fault(i);
    const auto& top = g.edge[TV].value[a];
    const auto& left = g.edge[LV].value[b];
    Matrix result{};
    for (int r = 0; r < 3; ++r) {
      for (int c = 0; c < 3; ++c) {
        result[3 * r + c] = static_cast<std::int32_t>(left[r] * top[c]);
      }
    }
    g.weights.write(dst, result);
  } else {
    const bool transpose = op == MMPYT;
    const auto& in = g.edge[transpose ? LV : TV];
    if (!g.weights.ready(a) || !in.ready(b)) return fault(i);
    const auto& w = g.weights.value[a];
    const auto& x = in.value[b];
    Vector sums{};
    // Each PE consumes its local weight. Forward sums travel right,
    // transpose sums travel down. Each issue starts with clean sums.
    for (int r = 0; r < 3; ++r) {
      for (int c = 0; c < 3; ++c) {
        sums[transpose ? c : r] += I64(w[3 * r + c]) * x[transpose ? r : c];
      }
    }
    g.edge[transpose ? BV : RV].write(dst, sums);
  }
  ++g.count[op];
}
}  // namespace

void GimMld(Inst* i)     { transfer(i, MLD); }
void GimMst(Inst* i)     { transfer(i, MST); }
void GimVld(Inst* i)     { transfer(i, VLD); }
void GimVst(Inst* i)     { transfer(i, VST); }
void GimMmpy(Inst* i)    { compute(i, MMPY); }
void GimMmpyt(Inst* i)   { compute(i, MMPYT); }
void GimOutprod(Inst* i) { compute(i, OUTPROD); }
}  // namespace mpact::sim::codelab
