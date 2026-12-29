// The mod's one random number source.
#pragma once
#include <cstdint>
#include <random>

namespace rnd {

inline std::mt19937& engine() {
    static std::mt19937 e;
    return e;
}
inline void seed(std::uint64_t value) { engine().seed(static_cast<std::mt19937::result_type>(value)); }
// low..high, both included.
inline int between(int low, int high) {
    return high <= low ? low : std::uniform_int_distribution<int>(low, high)(engine());
}

}  // namespace rnd
