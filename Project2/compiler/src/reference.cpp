#include "gim.hpp"

namespace gim {

// A direct row-dot-vector oracle. This path has no instruction stream,
// register slots, partial-sum routing or scheduling decisions.
Results reference(const Data& data) {
    Results y;
    for (const Input& x : data.inputs) {
        Result row{};
        for (std::size_t r = 0; r < width; ++r) {
            const auto& w = data.weights[r];
            row[r] = std::int64_t{w[0]} * x[0]
                   + std::int64_t{w[1]} * x[1]
                   + std::int64_t{w[2]} * x[2];
        }
        y.push_back(row);
    }
    return y;
}

}  // namespace gim
