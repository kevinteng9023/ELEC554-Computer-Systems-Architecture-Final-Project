#include "sim/frontend.h"

#include <algorithm>
#include <charconv>
#include <iomanip>
#include <istream>
#include <ostream>
#include <stdexcept>
#include <type_traits>

namespace gim_mpact {
namespace {
void require(bool ok, const std::string& msg) {
  if (!ok) throw std::invalid_argument(msg);
}

std::string trim(const std::string& s) {
  const auto at = s.find_first_not_of(" \t\r\n");
  if (at == std::string::npos) return "";
  return s.substr(at, s.find_last_not_of(" \t\r\n") - at + 1);
}

int integer(const std::string& s) {
  int x = 0;
  const auto end = s.data() + s.size();
  const auto r = std::from_chars(s.data(), end, x);
  require(r.ec == std::errc{} && r.ptr == end, "Invalid decimal integer " + s);
  return x;
}

unsigned slot(const std::string& s, const std::string& prefix) {
  require(s.size() == prefix.size() + 1 && s.compare(0, prefix.size(), prefix) == 0 &&
          s.back() >= '0' && s.back() <= '2', "Expected " + prefix + "0, 1 or 2 in " + s);
  return s.back() - '0';
}

Word parse_line(const std::string& text) {
  const auto end = text.find_first_of(" \t");
  require(end != std::string::npos, "Missing operands");
  const auto mnemonic = text.substr(0, end);
  const auto it = std::find(kName, kName + 7, mnemonic);
  require(it != kName + 7, "Unknown instruction " + mnemonic);
  const Op op = static_cast<Op>(it - kName);
  std::vector<std::string> args;
  for (auto start = end; ; ) {
    const auto comma = text.find(',', start);
    args.push_back(trim(text.substr(start, comma - start)));
    if (comma == std::string::npos) break;
    start = comma + 1;
  }
  require(args.size() == (op <= VST ? 2u : 3u), "Wrong number of operands");
  if (op == MMPY) return arithmetic(op, slot(args[0], "rv"), slot(args[1], "w"), slot(args[2], "tv"));
  if (op == MMPYT) return arithmetic(op, slot(args[0], "bv"), slot(args[1], "w"), slot(args[2], "lv"));
  if (op == OUTPROD) return arithmetic(op, slot(args[0], "w"), slot(args[1], "tv"), slot(args[2], "lv"));

  auto reg = args[0];
  unsigned selector = 0;
  if (op == MLD || op == MST) {
    const bool wide = reg.size() > 2 && reg.substr(reg.size() - 2) == ".w";
    if (wide) reg.resize(reg.size() - 2);
    selector = (wide ? 16 : 0) + slot(reg, "w");
  } else {
    const std::string banks[] = {"tv", "rv", "lv", "bv"};
    const auto bank = std::find(banks, banks + 4, reg.substr(0, 2));
    require(bank != banks + 4, "Expected tv, rv, lv or bv");
    selector = 8 * (bank - banks) + slot(reg, *bank);
  }

  auto base = args[1];
  const auto lp = base.find('(');
  int offset = 0;
  if (lp != std::string::npos) {
    require(base.back() == ')', "Expected offset(xN)");
    if (lp) offset = integer(trim(base.substr(0, lp)));
    base = trim(base.substr(lp + 1, base.size() - lp - 2));
  }
  require(base.size() >= 2 && base.front() == 'x' && base[1] >= '0' && base[1] <= '9',
          "Expected x0 through x31");
  return memory(op, selector, integer(base.substr(1)), offset);
}
}  // namespace

Word memory(Op op, unsigned selector, unsigned base, int offset) {
  require(op <= VST && selector < 32 && base < 32 &&
          (selector & (op <= MST ? 15 : 7)) <= 2, "Invalid memory fields");
  require(offset >= -2048 && offset <= 2047, "Offset does not fit a signed 12-bit field");
  return ((Word(offset) & 0xfff) << 20) | (base << 15) | (Word(op) << 12) |
         (selector << 7) | 0x0b;
}

Word arithmetic(Op op, unsigned dst, unsigned a, unsigned b) {
  require(op >= MMPY && op <= OUTPROD && dst < 3 && a < 3 && b < 3,
          "Invalid arithmetic fields");
  return (b << 20) | (a << 15) | (Word(op) << 12) | (dst << 7) | 0x0b;
}

Code assemble(std::istream& input) {
  Code result;
  std::string line;
  unsigned n = 0;
  while (std::getline(input, line)) {
    ++n;
    const auto text = trim(line.substr(0, line.find('#')));
    if (text.empty()) continue;
    try {
      result.push_back(parse_line(text));
    } catch (const std::invalid_argument& e) {
      throw std::invalid_argument("Line " + std::to_string(n) + ": " + e.what());
    }
  }
  require(!input.bad() && !result.empty(), "Missing assembly program");
  return result;
}

// Translate the original compiler's typed records. The batch index is
// an element index in the compiler, but a byte displacement in the ISA.
Code lower(const gim::Kernel& k, const gim::Program& program) {
  gim::validate(k);
  Code result;
  for (const auto& record : program) {
    result.push_back(std::visit([&](const auto& ins) -> Word {
      using T = std::decay_t<decltype(ins)>;
      if constexpr (std::is_same_v<T, gim::Mld>) {
        require(ins.w >= 1 && ins.w <= 2 && ins.src == k.weights, "Invalid weight load");
        return memory(MLD, ins.w, 10);
      } else if constexpr (std::is_same_v<T, gim::Vld>) {
        require(ins.tv == 1 && ins.src == k.inputs && ins.index < k.batch, "Invalid input load");
        return memory(VLD, ins.tv, 11, 6 * ins.index);
      } else if constexpr (std::is_same_v<T, gim::Mmpy>) {
        require(ins.rv == 1 && ins.tv == 1 && ins.w >= 1 && ins.w <= 2, "Invalid matvec");
        return arithmetic(MMPY, ins.rv, ins.w, ins.tv);
      } else {
        require(ins.rv == 1 && ins.dst == k.outputs && ins.index < k.batch, "Invalid result store");
        return memory(VST, 8 + ins.rv, 12, 24 * ins.index);
      }
    }, record));
  }
  return result;
}

void emit(std::ostream& out, const Code& code) {
  for (const auto word : code) {
    out << "  .word 0x" << std::hex << std::setfill('0') << std::setw(8) << word << '\n';
  }
  out << std::dec << std::setfill(' ');
  if (!out) throw std::runtime_error("Failed to write machine code");
}
}  // namespace gim_mpact
