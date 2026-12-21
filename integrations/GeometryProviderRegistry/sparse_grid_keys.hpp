#pragma once
// Copyright (c) 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Shared contract for the existing packed xyz grid, not a voxel builder.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

namespace mtb::geometry {
inline constexpr std::size_t kSparseGridMaxVoxels = 1u << 20;
namespace sparse_grid_detail {
inline constexpr bool valid_resolution(unsigned r) noexcept {
    return r != 0 && r <= 1024;
}
inline constexpr bool valid_key(std::uint32_t k, unsigned r) noexcept {
    return (k >> 30u) == 0u && ((k >> 20u) & 1023u) < r &&
        ((k >> 10u) & 1023u) < r && (k & 1023u) < r;
}
inline bool valid_keys(std::span<const std::uint32_t> keys, unsigned r) noexcept {
    for (std::size_t i=0; i<keys.size(); ++i)
        if (!valid_key(keys[i],r) || (i && keys[i-1] >= keys[i])) return false;
    return true;
}
template<class A,class B>
inline bool overlaps(std::span<A> a, std::span<B> b) noexcept {
    if (a.empty() || b.empty()) return false;
    const std::less<const void*> less{};
    return less(a.data(),b.data()+b.size()) && less(b.data(),a.data()+a.size());
}
} // namespace sparse_grid_detail
} // namespace mtb::geometry
