#pragma once
// Copyright (c) Microsoft Corporation. MIT license: TRELLIS2_MIT_LICENSE.txt.
// Adapted from TRELLIS.2 o-voxel/src/io/filter_neighbor.cpp (pinned in handoff).
// Changes: sparse lookups, validated MTB packed keys, caller-owned buffers, no Torch/CUDA.
// Copyright (c) 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved for modifications.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

namespace mtb::geometry {
enum class SparseDeltaStatus { Ok, InvalidShape, InvalidKeys, Capacity, Overlap };
enum class SparseDeltaMode { Encode, Decode };
inline constexpr std::size_t kSparseAttributeMaxVoxels = 1u << 20;
inline constexpr std::size_t kSparseAttributeMaxChannels = 16;

// Byte count for one attribute stream, not a shared UMA reservation. Existing
// central owner must admit all live buffers, overhead and other job allocations.
inline bool sparse_attribute_bytes(std::size_t voxels, std::size_t channels,
                                   std::size_t& bytes) noexcept {
    if (voxels > kSparseAttributeMaxVoxels || channels == 0 ||
        channels > kSparseAttributeMaxChannels) return false;
    bytes = voxels * channels; // bounded by 16 MiB
    return true;
}

namespace sparse_delta_detail {
inline bool overlap(const void* a, const void* a_end,
                    const void* b, const void* b_end) noexcept {
    const std::less<const void*> less{};
    return less(a,b_end) && less(b,a_end);
}

// Search the seven preceding neighbors. Match upstream last-present priority:
// xyz > yz > xz > xy > z > y > x (not numeric bit order).
inline std::size_t predictor(std::span<const std::uint32_t> keys, std::size_t i) noexcept {
    constexpr unsigned mask_order[] = {7,6,5,3,4,2,1};
    const auto key = keys[i];
    const unsigned x = (key >> 20u) & 1023u;
    const unsigned y = (key >> 10u) & 1023u;
    const unsigned z = key & 1023u;
    const auto earlier = keys.first(i);
    for (const auto mask : mask_order) {
        const unsigned dx = mask & 1u;
        const unsigned dy = (mask >> 1u) & 1u;
        const unsigned dz = (mask >> 2u) & 1u;
        if (x < dx || y < dy || z < dz) continue;
        const std::uint32_t target = ((x-dx)<<20u) | ((y-dy)<<10u) | (z-dz);
        const auto found = std::lower_bound(earlier.begin(), earlier.end(), target);
        if (found != earlier.end() && *found == target)
            return static_cast<std::size_t>(found - earlier.begin());
    }
    return i;
}
} // namespace sparse_delta_detail

// Sorted, unique keys use the existing Tripo V17 xyz packing, not Morton or
// .vxz serialization: (x<<20)|(y<<10)|z, maximum resolution 1024.
// Stream rows correspond exactly to keys. Byte channels are opaque; no color
// conversion, quantization or compression is performed. Encode and decode
// use modulo-256 arithmetic. Exact input/output aliasing is supported; partial
// aliasing or writes into keys are rejected before any modification.
// Caller keeps spans valid and exclusively owns mutable storage.
inline SparseDeltaStatus sparse_attribute_delta(
    std::span<const std::uint32_t> keys, unsigned resolution, std::size_t channels,
    std::span<const std::uint8_t> input, std::span<std::uint8_t> output,
    SparseDeltaMode mode) noexcept {
    if (resolution == 0 || resolution > 1024 ||
        (mode != SparseDeltaMode::Encode && mode != SparseDeltaMode::Decode))
        return SparseDeltaStatus::InvalidShape;
    if (channels == 0 || channels > kSparseAttributeMaxChannels)
        return SparseDeltaStatus::InvalidShape;
    std::size_t bytes = 0;
    if (!sparse_attribute_bytes(keys.size(), channels, bytes))
        return SparseDeltaStatus::Capacity;
    if (input.size() != bytes || output.size() < bytes)
        return SparseDeltaStatus::Capacity;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const auto k = keys[i];
        if ((k >> 30u) != 0u || ((k >> 20u) & 1023u) >= resolution ||
            ((k >> 10u) & 1023u) >= resolution || (k & 1023u) >= resolution ||
            (i != 0 && keys[i-1] >= k))
            return SparseDeltaStatus::InvalidKeys;
    }
    if (bytes == 0) return SparseDeltaStatus::Ok;
    if (sparse_delta_detail::overlap(output.data(), output.data()+bytes,
            keys.data(), keys.data()+keys.size()) ||
        (output.data() != input.data() &&
         sparse_delta_detail::overlap(output.data(), output.data()+bytes,
             input.data(), input.data()+bytes)))
        return SparseDeltaStatus::Overlap;

    // Reverse traversal preserves original predecessors for in-place encoding.
    // Forward traversal reconstructs predecessors before in-place decoding.
    for (std::size_t step = 0; step < keys.size(); ++step) {
        const auto i = mode == SparseDeltaMode::Encode ? keys.size()-1-step : step;
        const auto p = sparse_delta_detail::predictor(keys, i);
        for (std::size_t c = 0; c < channels; ++c) {
            const auto index = i*channels+c;
            const auto parent = p*channels+c;
            if (p == i) output[index] = input[index];
            else if (mode == SparseDeltaMode::Encode)
                output[index] = static_cast<std::uint8_t>(int(input[index])-int(input[parent]));
            else
                output[index] = static_cast<std::uint8_t>(int(input[index])+int(output[parent]));
        }
    }
    return SparseDeltaStatus::Ok;
}
} // namespace mtb::geometry
