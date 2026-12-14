#include "gim.hpp"

#include <charconv>
#include <sstream>
#include <stdexcept>

namespace gim {

Data read_data(std::istream& in, std::size_t batch) {
    if (!batch || batch > max_batch) throw std::invalid_argument("Invalid batch size");
    Data data{};
    std::string line;
    for (std::size_t r = 0; r < width + batch; ++r) {
        if (!std::getline(in, line)) {
            throw std::invalid_argument("Expected three weight rows and K input rows");
        }
        std::istringstream fields(line);
        Input row{};
        std::string field;
        for (auto& value : row) {
            if (!(fields >> field)) throw std::invalid_argument("Missing element in data row");
            const auto end = field.data() + field.size();
            const auto parsed = std::from_chars(field.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end) {
                throw std::invalid_argument("Expected a signed 16-bit integer in data row " +
                                            std::to_string(r + 1));
            }
        }
        if (fields >> field) throw std::invalid_argument("Extra element in data row");
        if (r < width) data.weights[r] = row;
        else data.inputs.push_back(row);
    }
    if (std::getline(in, line)) throw std::invalid_argument("Too many data rows");
    if (in.bad()) throw std::runtime_error("Read failure in data file");
    return data;
}

}  // namespace gim
