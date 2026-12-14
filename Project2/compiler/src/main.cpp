#include "gim.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {

using namespace gim;

Schedule schedule_of(const std::string& s) {
    if (s == "retention") return Schedule::retention;
    if (s == "reload") return Schedule::reload;
    throw std::invalid_argument("Use retention or reload");
}

Kernel source(int argc, char** argv, int position) {
    if (argc > position) return parse(argv[position]);
    std::ostringstream text;
    text << std::cin.rdbuf();
    return parse(text.str());
}

Data load(const std::string& path, std::size_t batch) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot read " + path);
    return read_data(in, batch);
}

void save(const fs::path& path, const std::string& contents) {
    std::ofstream out(path);
    out << contents;
    out.close();
    if (!out) throw std::runtime_error("Cannot write " + path.string());
}

// Check the measured counters against independent expectations. The runner
// never receives the schedule name and only sees the emitted records.
Run checked(const Kernel& k, Schedule s, const Program& code, const Data& data,
            const Results& expected, std::ostream* trace = nullptr) {
    auto run = execute(k, code, data, trace);
    if (run.results != expected) throw std::logic_error("Integer reference mismatch");
    const auto loads = s == Schedule::reload ? k.batch : std::size_t{1};
    const auto& t = run.traffic;
    if (t.mld != loads || t.vld != k.batch || t.mmpy != k.batch ||
        t.vst != k.batch || t.count() != code.size() || t.weights != 9 * loads ||
        t.inputs != 3 * k.batch || t.outputs != 3 * k.batch) {
        throw std::logic_error("Unexpected transfer or instruction count");
    }
    return run;
}

void demo(const Kernel& k, const Data& data) {
    const auto expected = reference(data);
    std::cout << "Kernel: matvec " << k.weights << ' ' << k.inputs << ' '
              << k.outputs << ' ' << k.batch << '\n';
    for (const auto schedule : {Schedule::retention, Schedule::reload}) {
        const auto code = compile(k, schedule);
        std::cout << "\n" << name(schedule) << " | instruction trace\n";
        const auto run = checked(k, schedule, code, data, expected, &std::cout);
        const auto& t = run.traffic;
        std::cout << "PASS " << name(schedule) << ": " << t.count()
                  << " instructions, " << t.mld << " mld, " << t.weights
                  << " weight elements, " << t.bytes() << " total bytes\n";
    }
    std::cout << "\nInteger reference\n";
    for (std::size_t i = 0; i < expected.size(); ++i) {
        std::cout << k.outputs << '[' << i << "] = " << show(expected[i]) << '\n';
    }
    std::cout << "PASS: both schedules match the integer reference\n";
}

void sweep(const Data& batch8, const fs::path& directory) {
    fs::create_directories(directory);
    std::ostringstream traffic, outputs;
    traffic << "K,schedule,instructions,mld,vld,mmpy,vst,weight_elements,"
               "input_elements,output_elements,weight_bytes,input_bytes,"
               "output_bytes,total_bytes,reference_match\n";
    outputs << "K,schedule,index,y0,y1,y2,reference_match\n";
    std::cout << "K  schedule   instructions  mld  weights  inputs  outputs  bytes\n";
    for (std::size_t batch : {1u, 2u, 4u, 8u}) {
        Data data = batch8;
        data.inputs.resize(batch);
        const auto k = parse("matvec W X Y " + std::to_string(batch));
        const auto expected = reference(data);
        for (const auto schedule : {Schedule::retention, Schedule::reload}) {
            const auto code = compile(k, schedule);
            const auto run = checked(k, schedule, code, data, expected);
            const auto& t = run.traffic;
            const auto stem = "k" + std::to_string(batch) + "_" + name(schedule);
            save(directory / (stem + ".asm"), assembly(code));
            traffic << batch << ',' << name(schedule) << ',' << t.count() << ','
                    << t.mld << ',' << t.vld << ',' << t.mmpy << ',' << t.vst << ','
                    << t.weights << ',' << t.inputs << ',' << t.outputs << ','
                    << 2*t.weights << ',' << 2*t.inputs << ',' << 8*t.outputs << ','
                    << t.bytes() << ",PASS\n";
            for (std::size_t i = 0; i < batch; ++i) {
                const auto& row = run.results[i];
                outputs << batch << ',' << name(schedule) << ',' << i << ','
                        << row[0] << ',' << row[1] << ',' << row[2] << ",PASS\n";
            }
            std::cout << batch << "  " << std::left << std::setw(11) << name(schedule)
                      << std::right << std::setw(12) << t.count() << std::setw(5) << t.mld
                      << std::setw(9) << t.weights << std::setw(8) << t.inputs
                      << std::setw(9) << t.outputs << std::setw(7) << t.bytes() << '\n';
        }
    }
    save(directory / "traffic.csv", traffic.str());
    save(directory / "outputs.csv", outputs.str());
    std::cout << "PASS: 8 schedule/batch combinations, 30 output vectors\n";
}

void usage(std::ostream& out) {
    out << "Usage:\n"
           "  gimc emit retention|reload [\"matvec W X Y K\"]\n"
           "  gimc compare DATA [\"matvec W X Y K\"]\n"
           "  gimc sweep DATA8 DIRECTORY\n"
           "Omit the quoted kernel to read one line from standard input.\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::string cmd = argc > 1 ? argv[1] : "";
        if (cmd == "--help" && argc == 2) {
            usage(std::cout);
        } else if (cmd == "emit" && (argc == 3 || argc == 4)) {
            const auto schedule = schedule_of(argv[2]);
            std::cout << gim::assembly(gim::compile(source(argc, argv, 3), schedule));
        } else if (cmd == "compare" && (argc == 3 || argc == 4)) {
            const auto k = source(argc, argv, 3);
            demo(k, load(argv[2], k.batch));
        } else if (cmd == "sweep" && argc == 4) {
            sweep(load(argv[2], gim::max_batch), argv[3]);
        } else {
            usage(std::cerr);
            return 2;
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
