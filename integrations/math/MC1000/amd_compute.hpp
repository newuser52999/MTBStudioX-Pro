#pragma once
#include "mc1000_core.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mtb::math::mc1000 {

using Pixels = std::vector<std::uint8_t>;

// Normalize a surface normal and evaluate its signed projection onto an axis.
// The fifth double encodes Status exactly, matching OpenCL packed storage.
struct Projection {
    Vec3 normal;
    double value = 0;
    double status = static_cast<double>(Status::InvalidInput);
};
inline Projection reference_projection(Vec3 input, Vec3 axis) noexcept {
    const auto n = normalize(input);
    if (n.status != Status::Ok) return {{}, 0, static_cast<double>(n.status)};
    const auto d = dot(n.value, axis);
    return {n.value, d.value, static_cast<double>(d.status)};
}

enum class Route { Cpu, Amd, SoftwareTest, Failed };
class Compute {
public:
    Compute();
#ifdef MTB_OPENCL_TESTING
    explicit Compute(bool software_test);
#endif
    ~Compute();
    Compute(const Compute&) = delete;
    Compute& operator=(const Compute&) = delete;
    bool images_ready() const noexcept;
    bool vectors_ready() const noexcept;
    std::string description() const;
    // No CPU fallback here. The engine owns automatic vs forced device policy.
    bool resize(const Pixels&, unsigned, unsigned, unsigned, unsigned, Pixels&);
    // A small batch or unavailable device uses the same CPU reference.
    Route project(const std::vector<Vec3>&, Vec3 axis, std::vector<Projection>&);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace mtb::math::mc1000
