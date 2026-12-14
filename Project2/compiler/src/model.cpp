#include "gim.hpp"

#include <ostream>
#include <sstream>
#include <stdexcept>
#include <type_traits>

namespace gim {
namespace {

std::size_t weight_index(unsigned slot) {
    if (slot < 1 || slot > 2) throw std::invalid_argument("Expected w1 or w2");
    return slot - 1;
}

void check_tv(unsigned slot) {
    if (slot != 1) throw std::invalid_argument("Expected tv1");
}

void check_rv(unsigned slot) {
    if (slot != 1) throw std::invalid_argument("Expected rv1");
}

template<class Map>
auto& buffer(Map& buffers, const std::string& id) {
    auto i = buffers.find(id);
    if (i == buffers.end()) throw std::invalid_argument("Unknown buffer: " + id);
    return i->second;
}

template<class Row>
std::string format_row(const Row& row) {
    std::ostringstream out;
    out << '[' << row[0] << ", " << row[1] << ", " << row[2] << ']';
    return out.str();
}

}  // namespace

std::string show(const Result& row) { return format_row(row); }

void Array::issue(const Instruction& op, Memory& mem, std::ostream* trace) {
    // Each branch validates its operands before modifying any PE or counter.
    std::visit([&](const auto& insn) {
        using T = std::decay_t<decltype(insn)>;
        if constexpr (std::is_same_v<T, Mld>) {
            const auto slot = weight_index(insn.w);
            const auto& matrix = buffer(mem.matrices, insn.src);
            for (std::size_t r = 0; r < width; ++r) {
                for (std::size_t c = 0; c < width; ++c) {
                    pe_[r][c].slots[slot] = matrix[r][c];
                    ++traffic_.weights;
                }
            }
            ++traffic_.mld;
            if (trace) *trace << assembly(op) << "  | 9 weights\n";
        } else if constexpr (std::is_same_v<T, Vld>) {
            check_tv(insn.tv);
            const auto& rows = buffer(mem.inputs, insn.src);
            if (insn.index >= rows.size()) throw std::out_of_range("Input vector index");
            top_ = rows[insn.index];
            traffic_.inputs += top_->size();
            ++traffic_.vld;
            if (trace) *trace << assembly(op) << "  | " << format_row(*top_) << '\n';
        } else if constexpr (std::is_same_v<T, Mmpy>) {
            check_rv(insn.rv);
            check_tv(insn.tv);
            const auto slot = weight_index(insn.w);
            if (!top_) throw std::logic_error("Uninitialized tv1");

            // Reset every row for this instruction. Column c consumes top[c]
            // and forwards its updated row sums to column c + 1.
            Result sums{};
            std::array<Result, width> stages{};
            for (std::size_t c = 0; c < width; ++c) {
                const auto x = static_cast<std::int64_t>((*top_)[c]);
                for (std::size_t r = 0; r < width; ++r) {
                    const auto& weight = pe_[r][c].slots[slot];
                    if (!weight) throw std::logic_error("Uninitialized weight slot");
                    sums[r] += static_cast<std::int64_t>(*weight) * x;
                }
                stages[c] = sums;
            }
            right_ = sums;
            ++traffic_.mmpy;
            if (trace) {
                *trace << assembly(op) << "  | partial sums by column";
                for (const auto& stage : stages) *trace << ' ' << show(stage);
                *trace << '\n';
            }
        } else {
            check_rv(insn.rv);
            if (!right_) throw std::logic_error("Uninitialized rv1");
            auto& rows = buffer(mem.outputs, insn.dst);
            if (insn.index >= rows.size()) throw std::out_of_range("Output vector index");
            rows[insn.index] = *right_;
            traffic_.outputs += right_->size();
            ++traffic_.vst;
            if (trace) *trace << assembly(op) << "  | " << show(*right_) << '\n';
        }
    }, op);
}

Run execute(const Kernel& k, const Program& program, const Data& data,
            std::ostream* trace) {
    validate(k);
    if (data.inputs.size() != k.batch) {
        throw std::invalid_argument("Input buffer must contain exactly K vectors");
    }
    Memory mem;
    mem.matrices.emplace(k.weights, data.weights);
    mem.inputs.emplace(k.inputs, data.inputs);
    auto& y = mem.outputs[k.outputs];
    y.resize(k.batch);

    Array array;
    for (const auto& insn : program) array.issue(insn, mem, trace);
    Results results;
    for (const auto& row : y) {
        if (!row) throw std::logic_error("Missing output store");
        results.push_back(*row);
    }
    return Run{results, array.traffic()};
}

}  // namespace gim
