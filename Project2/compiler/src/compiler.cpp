#include "gim.hpp"

#include <algorithm>
#include <charconv>
#include <sstream>
#include <stdexcept>
#include <type_traits>

namespace gim {
namespace {

bool letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool identifier(const std::string& text) {
    return !text.empty() && letter(text.front()) &&
           std::all_of(text.begin() + 1, text.end(), [](char c) {
               return letter(c) || (c >= '0' && c <= '9');
           });
}

}  // namespace

const char* name(Schedule schedule) {
    switch (schedule) {
        case Schedule::retention: return "retention";
        case Schedule::reload: return "reload";
    }
    throw std::invalid_argument("Unknown schedule");
}

void validate(const Kernel& k) {
    for (const auto* id : {&k.weights, &k.inputs, &k.outputs}) {
        if (!identifier(*id)) {
            throw std::invalid_argument("Invalid buffer identifier: " + *id);
        }
    }
    if (k.weights == k.inputs || k.weights == k.outputs || k.inputs == k.outputs) {
        throw std::invalid_argument("W, X and Y must name distinct buffers");
    }
    if (k.batch < 1 || k.batch > max_batch) {
        throw std::invalid_argument("K must be between 1 and 8");
    }
}

Kernel parse(std::string text) {
    // Accept a single terminal LF or CRLF in a kernel file.
    if (!text.empty() && text.back() == '\n') {
        text.pop_back();
        if (!text.empty() && text.back() == '\r') text.pop_back();
    }
    if (text.find_first_of("\n\r") != std::string::npos) {
        throw std::invalid_argument("Expected one line of kernel source");
    }
    Kernel k{};
    std::string opcode, count, extra;
    std::istringstream line(text);
    if (!(line >> opcode >> k.weights >> k.inputs >> k.outputs >> count) ||
        opcode != "matvec" || (line >> extra)) {
        throw std::invalid_argument("Expected: matvec W X Y K");
    }
    const auto end = count.data() + count.size();
    const auto parsed = std::from_chars(count.data(), end, k.batch);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::invalid_argument("K must be a decimal integer from 1 to 8");
    }
    validate(k);
    return k;
}

Program compile(const Kernel& k, Schedule schedule) {
    validate(k);
    if (schedule != Schedule::retention && schedule != Schedule::reload) {
        throw std::invalid_argument("Unknown schedule");
    }
    Program code;
    code.reserve(4 * k.batch);
    for (std::size_t i = 0; i < k.batch; ++i) {
        // The matrix is invariant. Retention needs only the first load.
        if (i == 0 || schedule == Schedule::reload) {
            code.emplace_back(Mld{1, k.weights});
        }
        code.emplace_back(Vld{1, k.inputs, i});
        code.emplace_back(Mmpy{1, 1, 1});
        code.emplace_back(Vst{1, k.outputs, i});
    }
    return code;
}

std::string assembly(const Instruction& insn) {
    std::ostringstream out;
    std::visit([&](const auto& op) {
        using T = std::decay_t<decltype(op)>;
        if constexpr (std::is_same_v<T, Mld>) {
            out << "mld w" << op.w << ", " << op.src;
        } else if constexpr (std::is_same_v<T, Vld>) {
            out << "vld tv" << op.tv << ", " << op.src << '[' << op.index << ']';
        } else if constexpr (std::is_same_v<T, Mmpy>) {
            out << "mmpy rv" << op.rv << ", w" << op.w << ", tv" << op.tv;
        } else {
            out << "vst rv" << op.rv << ", " << op.dst << '[' << op.index << ']';
        }
    }, insn);
    return out.str();
}

std::string assembly(const Program& program) {
    std::ostringstream out;
    for (const auto& insn : program) out << assembly(insn) << '\n';
    return out.str();
}

}  // namespace gim
