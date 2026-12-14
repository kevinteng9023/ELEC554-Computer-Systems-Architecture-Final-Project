#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace gim {

constexpr std::size_t width = 3;
constexpr std::size_t max_batch = 8;
using Input = std::array<std::int16_t, width>;
using Matrix = std::array<Input, width>;
using Result = std::array<std::int64_t, width>;
using Results = std::vector<Result>;

struct Kernel {
    std::string weights, inputs, outputs;
    std::size_t batch;
};

enum class Schedule { retention, reload };
const char* name(Schedule schedule);
Kernel parse(std::string text);
void validate(const Kernel& kernel);

// Slots are one-based. Buffer indices are zero-based.
struct Mld  { unsigned w; std::string src; };
struct Vld  { unsigned tv; std::string src; std::size_t index; };
struct Mmpy { unsigned rv, w, tv; };
struct Vst  { unsigned rv; std::string dst; std::size_t index; };
using Instruction = std::variant<Mld, Vld, Mmpy, Vst>;
using Program = std::vector<Instruction>;

Program compile(const Kernel& kernel, Schedule schedule);
std::string assembly(const Instruction& insn);
std::string assembly(const Program& program);

struct Data {
    Matrix weights;
    std::vector<Input> inputs;
};
Data read_data(std::istream& in, std::size_t batch);
Results reference(const Data& data);

struct Traffic {
    std::size_t mld = 0, vld = 0, mmpy = 0, vst = 0;
    std::size_t weights = 0, inputs = 0, outputs = 0;
    std::size_t count() const { return mld + vld + mmpy + vst; }
    std::size_t bytes() const { return 2 * (weights + inputs) + 8 * outputs; }
};

// Distinct buffer types enforce the 3 x 3 and length-3 shapes in memory.
// Empty output entries detect missing stores, even for an all-zero result.
struct Memory {
    std::map<std::string, Matrix> matrices;
    std::map<std::string, std::vector<Input>> inputs;
    std::map<std::string, std::vector<std::optional<Result>>> outputs;
};

class Array {
public:
    void issue(const Instruction& op, Memory& memory, std::ostream* trace = nullptr);
    const Traffic& traffic() const { return traffic_; }

private:
    struct WeightPE {
        std::array<std::optional<std::int16_t>, 2> slots{};
    };
    std::array<std::array<WeightPE, width>, width> pe_{};
    std::optional<Input> top_;
    std::optional<Result> right_;
    Traffic traffic_;
};

struct Run {
    Results results;
    Traffic traffic;
};
Run execute(const Kernel& kernel, const Program& program, const Data& data,
            std::ostream* trace = nullptr);
std::string show(const Result& row);

}  // namespace gim
