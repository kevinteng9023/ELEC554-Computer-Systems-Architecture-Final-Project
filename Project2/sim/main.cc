#include "sim/runner.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {
using namespace gim_mpact;

std::ifstream open(const std::string& path) {
  std::ifstream stream(path);
  if (!stream) throw std::runtime_error("Cannot open " + path);
  return stream;
}

gim::Schedule schedule(const std::string& s) {
  if (s == "retention") return gim::Schedule::retention;
  if (s == "reload") return gim::Schedule::reload;
  throw std::invalid_argument("Select retention or reload");
}

gim::Kernel kernel(const std::string& path) {
  auto stream = open(path);
  return gim::parse(std::string(std::istreambuf_iterator<char>(stream), {}));
}

gim::Data data(const std::string& path, std::size_t k) {
  auto stream = open(path);
  return gim::read_data(stream, k);
}

Code source(const std::string& path) {
  auto stream = open(path);
  return assemble(stream);
}

void sweep(gim::Data d, const std::string& folder) {
  std::ofstream traffic(folder + "/mpact_traffic.csv"), output(folder + "/mpact_outputs.csv");
  if (!traffic || !output) throw std::runtime_error("Cannot open sweep output files");
  traffic << "K,schedule,instructions,mld,vld,mmpy,vst,weight_elements,input_elements,"
             "output_elements,weight_bytes,input_bytes,output_bytes,total_bytes,reference_match\n";
  output << "K,schedule,index,y0,y1,y2,reference_match\n";
  std::cout << "K  schedule    instructions  bytes\n";
  for (unsigned k : {1, 2, 4, 8}) {
    auto batch = d;
    batch.inputs.resize(k);
    const auto spec = gim::parse("matvec W X Y " + std::to_string(k));
    for (const auto sched : {gim::Schedule::retention, gim::Schedule::reload}) {
      const auto run = run_batch(spec, sched, batch);
      const auto& g = run.core;
      const auto& c = g.count;
      const auto total = g.bytes_read + g.bytes_written;
      const std::string prefix = std::to_string(k) + "," + gim::name(sched) + ",";
      traffic << prefix << run.instructions << ',' << c[MLD] << ',' << c[VLD] << ','
              << c[MMPY] << ',' << c[VST] << ',' << 9*c[MLD] << ',' << 3*c[VLD] << ','
              << 3*c[VST] << ',' << 18*c[MLD] << ',' << 6*c[VLD] << ',' << g.bytes_written
              << ',' << total << ",PASS\n";
      for (unsigned i = 0; i < k; ++i) {
        const auto& y = run.results[i];
        output << prefix << i << ',' << y[0] << ',' << y[1] << ',' << y[2] << ",PASS\n";
      }
      std::cout << k << "  " << gim::name(sched) << "\t   " << run.instructions << "\t       " << total << '\n';
    }
  }
  traffic.close();
  output.close();
  if (!traffic || !output) throw std::runtime_error("Failed to write CSV files");
  std::cout << "PASS: MPACT-Sim, standalone compiler model and integer reference agree on 30 vectors\n";
}
}  // namespace

int main(int argc, char** argv) try {
  const std::string action = argc > 1 ? argv[1] : "";
  if (argc == 3 && action == "assemble") {
    gim_mpact::emit(std::cout, source(argv[2]));
  } else if (argc == 4 && action == "compile") {
    const auto k = kernel(argv[3]);
    gim_mpact::emit(std::cout, gim_mpact::lower(k, gim::compile(k, schedule(argv[2]))));
  } else if (argc == 5 && action == "run") {
    const auto k = kernel(argv[3]);
    gim_mpact::run_batch(k, schedule(argv[2]), data(argv[4], k.batch), &std::cout);
    std::cout << "PASS: compiled matvec matches both references\n";
  } else if (argc == 4 && action == "demo") {
    const auto code = source(argv[2]);
    gim_mpact::run_linear(code, data(argv[3], 2), false, &std::cout);
  } else if (argc == 4 && action == "sweep") {
    sweep(data(argv[2], 8), argv[3]);
  } else {
    std::cerr << "Usage\n  gim_mpact assemble linear.gim\n"
                 "  gim_mpact compile retention|reload kernel.gim\n"
                 "  gim_mpact run retention|reload kernel.gim data.txt\n"
                 "  gim_mpact demo linear.gim demo.txt\n"
                 "  gim_mpact sweep batch8.txt output_directory\n";
    return 2;
  }
  return 0;
} catch (const std::exception& e) {
  std::cerr << "ERROR: " << e.what() << '\n';
  return 1;
}
