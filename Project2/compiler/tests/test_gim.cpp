#include "gim.hpp"

#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>

namespace {

using namespace gim;
constexpr Schedule retain = Schedule::retention;
constexpr Schedule reload = Schedule::reload;
const Matrix identity{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
const Matrix w{{{1, 2, 3}, {4, 5, 6}, {7, 8, 10}}};
const Data sample{w, {{1, 2, -1}, {2, -1, 1}}};

void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

template<class Exception, class Fn>
void rejects(Fn operation, const std::string& reason) {
    try {
        operation();
    } catch (const Exception&) {
        return;
    }
    throw std::runtime_error("Unexpected acceptance: " + reason);
}

void syntax() {
    const auto k = parse("  matvec\tweights_0  _x out3 8\r\n");
    require(k.weights == "weights_0" && k.inputs == "_x" &&
            k.outputs == "out3" && k.batch == 8, "Identifier parsing failed");
    for (const auto& bad : {"", "matvec", "matvec W X Y", "mul W X Y 1",
                            "matvec W X Y 1 extra", "matvec W X Y 0",
                            "matvec W X Y 9", "matvec W X Y -1", "matvec W X Y 2.0",
                            "matvec W X Y 2foo", "matvec W X Y +3",
                            "matvec W X Y 9999999999999999999999",
                            "matvec W W Y 2", "matvec W X W 2", "matvec W X X 2",
                            "matvec 2W X Y 2", "matvec W X[0] Y 2", "matvec W X O-1 2",
                            "matvec W X\nY 2", "matvec W X Y 2\nmatvec A B C 1\n"}) {
        rejects<std::invalid_argument>([&] { parse(bad); }, bad);
    }
    rejects<std::invalid_argument>([] { compile({"A","B","C",0}, retain); },
                                   "invalid kernel object");
}

void lowering() {
    for (std::size_t n = 1; n <= 8; ++n) {
        const auto k = parse("matvec A vec_1 dst " + std::to_string(n));
        for (const auto schedule : {retain, reload}) {
            const auto code = compile(k, schedule);
            std::size_t pc = 0;
            for (std::size_t i = 0; i < n; ++i) {
                if (i == 0 || schedule == reload) {
                    const auto& m = std::get<Mld>(code.at(pc++));
                    require(m.w == 1 && m.src == "A", "Incorrect mld");
                }
                const auto& v = std::get<Vld>(code.at(pc++));
                require(v.tv == 1 && v.src == "vec_1" && v.index == i, "Incorrect vld");
                const auto& p = std::get<Mmpy>(code.at(pc++));
                require(p.rv == 1 && p.w == 1 && p.tv == 1, "Incorrect mmpy");
                const auto& s = std::get<Vst>(code.at(pc++));
                require(s.rv == 1 && s.dst == "dst" && s.index == i, "Incorrect vst");
            }
            require(pc == code.size(), "Unexpected trailing instruction");
        }
    }
}

void compare(const Data& data, const Results& expected) {
    const auto n = data.inputs.size();
    Kernel k{"M", "batch", "out", n};
    require(reference(data) == expected, "Reference mismatch");
    for (const auto schedule : {retain, reload}) {
        auto code = compile(k, schedule);
        auto run = execute(k, code, data);
        require(run.results == expected, "Incorrect " + std::string(name(schedule)) + " output");
        const auto& t = run.traffic;
        const std::size_t loads = schedule == retain ? 1 : n;
        require(t.count() == code.size() && t.count() == 3*n + loads, "Instruction count");
        require(t.mld == loads && t.vld == n && t.mmpy == n && t.vst == n, "Op counts");
        require(t.weights == 9*loads && t.inputs == 3*n && t.outputs == 3*n, "Elements");
        require(t.bytes() == 18*loads + 30*n, "Total bytes");
    }
}

void directed() {
    compare(sample, {{2, 8, 13}, {3, 9, 16}});
    compare(Data{Matrix{}, sample.inputs}, {{0, 0, 0}, {0, 0, 0}});
    compare(Data{identity, {{0, -8, 5}, {0, 0, 0}, {0, -8, 5}}},
            {{0, -8, 5}, {0, 0, 0}, {0, -8, 5}});
    compare(Data{w, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}},
            {{1, 4, 7}, {2, 5, 8}, {3, 6, 10}});
    compare(Data{w, {{1, -2, -3}}}, {{-12, -24, -39}});
}

void limits() {
    const Matrix stress{{{-32768, -32768, -32768},
                         {32767, 32767, 32767}, {0, -1, 1}}};
    compare(Data{stress, {{-32768, -32768, -32768}, {32767, 32767, 32767}}},
            {{3221225472LL, -3221127168LL, 0}, {-3221127168LL, 3221028867LL, 0}});
}

void slot_lifetime() {
    Memory m;
    m.matrices = {{"A", w}, {"B", identity}, {"Z", Matrix{}}};
    m.inputs["X"] = {{1, 2, -1}};
    auto& y = m.outputs["Y"];
    y.resize(5);
    Array array;
    array.issue(Mld{1, "A"}, m);
    array.issue(Mld{2, "B"}, m);
    array.issue(Vld{1, "X", 0}, m);
    // The local slots must hold copies even if the shared buffers change.
    m.matrices["A"] = Matrix{};
    m.inputs["X"][0] = Input{};
    const unsigned slots[] = {1, 2, 1, 1, 2};
    for (std::size_t i = 0; i < y.size(); ++i) {
        if (i == 3) array.issue(Mld{1, "Z"}, m);
        array.issue(Mmpy{1, slots[i], 1}, m);
        array.issue(Vst{1, "Y", i}, m);
    }
    const Results expected{{2, 8, 13}, {1, 2, -1}, {2, 8, 13}, {0, 0, 0}, {1, 2, -1}};
    for (std::size_t i = 0; i < y.size(); ++i) {
        require(y[i] && *y[i] == expected[i], "Slot alias, stale sum or lost weight");
    }
    const auto& t = array.traffic();
    require(t.mld == 3 && t.weights == 27 && t.inputs == 3 && t.outputs == 15 &&
            t.mmpy == 5 && t.count() == 14, "Custom program counters");
}

void bad_operations() {
    Memory m;
    m.matrices["A"] = w;
    m.inputs["X"] = sample.inputs;
    m.outputs["Y"].resize(2);
    Array a;
    auto fail = [&](Instruction op) {
        const auto before = a.traffic();
        rejects<std::logic_error>([&] { a.issue(op, m); }, assembly(op));
        const auto& after = a.traffic();
        require(before.count() == after.count() && before.bytes() == after.bytes(),
                "Faulting instruction changed traffic");
    };
    fail(Vst{1, "Y", 0});
    fail(Mld{0, "A"});
    fail(Mld{3, "A"});
    fail(Mld{1, "missing"});
    fail(Vld{1, "X", 2});
    fail(Vld{1, "unknown", 0});
    fail(Vld{2, "X", 0});
    a.issue(Mld{1, "A"}, m);
    fail(Mmpy{1, 1, 1});  // tv1 has no value.
    a.issue(Vld{1, "X", 0}, m);
    fail(Mmpy{1, 2, 1});  // w2 has no value.
    fail(Mmpy{1, 0, 1});
    fail(Mmpy{1, 1, 0});
    fail(Mmpy{2, 1, 1});
    a.issue(Mmpy{1, 1, 1}, m);
    fail(Vst{1, "Y", 2});
    fail(Vst{1, "missing", 0});
    fail(Vst{2, "Y", 0});
    a.issue(Vst{1, "Y", 0}, m);
    require(m.outputs.at("Y")[0] == Result{2, 8, 13}, "Fault corrupted a valid result");

    const auto k = parse("matvec A X Y 2");
    auto program = compile(k, retain);
    program.pop_back();
    rejects<std::logic_error>([&] { execute(k, program, sample); }, "missing store");
    rejects<std::invalid_argument>([&] { execute({"A","X","Y",3}, program, sample); },
                                   "incorrect batch dimension");
}

void shapes() {
    const std::string head = "1 0 0\n0 1 0\n0 0 1\n";
    for (const auto& bad : {"", "1 2\n", "1 2 3 4\n", "1 2 3\n0 0 0\n",
                            "1 -32769 0\n", "0 32768 0\n", "3.1 2 3", "1 2 3a"}) {
        std::istringstream in(head + bad);
        rejects<std::invalid_argument>([&] { read_data(in, 1); }, "bad input row");
    }
    for (const auto& bad : {"0 0\n", "1 2 3 4\n", "65535 0 0\n", ""}) {
        std::istringstream in(std::string(bad) + "1 2 3\n1 2 3\n1 2 3\n");
        rejects<std::invalid_argument>([&] { read_data(in, 1); }, "bad weight shape");
    }
    std::istringstream in(head + "-32768 0 32767\r\n");
    compare(read_data(in, 1), {{-32768, 0, 32767}});
}

void random_inputs() {
    std::mt19937 rng(554);
    auto sample16 = [&]() {
        // Mapping the raw engine output keeps the sequence stable across libraries.
        return static_cast<std::int16_t>(static_cast<int>(rng() & 0xffffu) - 32768);
    };
    for (std::size_t k = 1; k <= 8; ++k) {
        for (int trial = 0; trial < 100; ++trial) {
            Data data{};
            for (auto& row : data.weights) for (auto& v : row) v = sample16();
            data.inputs.resize(k);
            for (auto& x : data.inputs) for (auto& v : x) v = sample16();
            compare(data, reference(data));
        }
    }
}

}  // namespace

int main() {
    try {
        syntax();         std::cout << "PASS: kernel syntax, names, aliases and K\n";
        lowering();       std::cout << "PASS: exact operand slots and indices for K=1..8\n";
        directed();       std::cout << "PASS: zero, identity, nonsymmetric, signed and reset cases\n";
        limits();         std::cout << "PASS: int16 limits and int64 sums beyond int32\n";
        slot_lifetime();  std::cout << "PASS: w1 -> w2 -> w1 and selective overwrite\n";
        bad_operations(); std::cout << "PASS: uninitialized slots, invalid operands and missing stores\n";
        shapes();         std::cout << "PASS: buffer dimensions and numeric input checks\n";
        random_inputs();  std::cout << "PASS: 800 random batches, both schedules, seed 554\n";
        std::cout << "PASS: 8/8 C++ test groups\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
