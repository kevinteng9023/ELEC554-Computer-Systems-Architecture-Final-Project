#pragma once
#include <array>
#include <cstdint>

namespace gim_mpact {

// Each simulated hart owns a private 3 x 3 array. Index zero stays zero.
enum Bank : unsigned { TV = 0, RV = 1, LV = 2, BV = 3 };
enum Op : unsigned { MLD, MST, VLD, VST, MMPY, MMPYT, OUTPROD };
using Matrix = std::array<std::int32_t, 9>;
using Vector = std::array<std::int64_t, 3>;

template <class T>
struct Slots {
  std::array<T, 3> value{};
  std::array<bool, 3> valid{true, false, false};
  bool ready(unsigned i) const { return i < 3 && valid[i]; }
  void write(unsigned i, const T& src) {
    if (i != 0) {
      value.at(i) = src;
      valid.at(i) = true;
    }
  }
};

struct Core {
  Slots<Matrix> weights;
  std::array<Slots<Vector>, 4> edge;
  std::array<std::uint64_t, 7> count{};
  std::uint64_t bytes_read = 0;
  std::uint64_t bytes_written = 0;
};
}  // namespace gim_mpact
