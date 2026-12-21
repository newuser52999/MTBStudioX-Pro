#pragma once
// Copyright (c) Microsoft Corporation. MIT: TRELLIS2_MIT_LICENSE.txt.
// Adapted edge-neighbor offset ordering from TRELLIS.2
// o-voxel/o_voxel/convert/flexible_dual_grid.py (see handoff for pinned blob).
// Copyright (c) 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved for modifications.
// Only topological quad assembly: no vertex fitting, triangle splitting, or inferred outward winding.
#include "sparse_grid_keys.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mtb::geometry {
enum class DualGridStatus { Ok, InvalidShape, InvalidKeys, InvalidFlags, Capacity, Overlap };
enum class DualGridAxis : std::uint8_t { X, Y, Z };
struct DualGridQuad {
    std::array<std::uint32_t,4> rows{};
    DualGridAxis axis{};
    bool operator==(const DualGridQuad&) const = default;
};
struct DualGridCounts {
    std::size_t requested{}, emitted{}, missing{};
    bool operator==(const DualGridCounts&) const = default;
};

namespace dual_grid_detail {
// Upstream axis-specific cyclic corner order; does not encode outward sign.
inline constexpr unsigned offsets[3][4][3] = {
    {{0,0,0},{0,0,1},{0,1,1},{0,1,0}},
    {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
    {{0,0,0},{0,1,0},{1,1,0},{1,0,0}}
};
inline DualGridStatus validate(std::span<const std::uint32_t> keys,
    std::span<const std::uint8_t> flags,unsigned r) noexcept {
    if (!sparse_grid_detail::valid_resolution(r)) return DualGridStatus::InvalidShape;
    if (keys.size() > kSparseGridMaxVoxels) return DualGridStatus::Capacity;
    if (flags.size()!=keys.size()) return DualGridStatus::InvalidShape;
    if (!sparse_grid_detail::valid_keys(keys,r)) return DualGridStatus::InvalidKeys;
    for (auto flag:flags) if (flag>7u) return DualGridStatus::InvalidFlags;
    return DualGridStatus::Ok;
}
inline bool quad_at(std::span<const std::uint32_t> keys,std::size_t row,
    unsigned r,unsigned axis,DualGridQuad& quad) noexcept {
    const auto k=keys[row];
    const unsigned x=(k>>20u)&1023u, y=(k>>10u)&1023u, z=k&1023u;
    quad.rows[0]=static_cast<std::uint32_t>(row);
    quad.axis=static_cast<DualGridAxis>(axis);
    for(unsigned j=1;j<4;++j) {
        const auto& o=offsets[axis][j];
        const unsigned nx=x+o[0],ny=y+o[1],nz=z+o[2];
        if(nx>=r || ny>=r || nz>=r) return false;
        const auto target=(nx<<20u)|(ny<<10u)|nz;
        // All other quad corners have strictly larger keys.
        const auto later=keys.subspan(row+1);
        const auto it=std::lower_bound(later.begin(),later.end(),target);
        if(it==later.end() || *it!=target) return false;
        quad.rows[j]=static_cast<std::uint32_t>(row+1+
            static_cast<std::size_t>(it-later.begin()));
    }
    return true;
}
template<class Sink>
inline DualGridCounts walk(std::span<const std::uint32_t> keys,
    std::span<const std::uint8_t> flags,unsigned r,Sink sink) noexcept {
    DualGridCounts counts{};
    for(std::size_t i=0;i<keys.size();++i) for(unsigned axis=0;axis<3;++axis) {
        if((flags[i] & (1u<<axis))==0) continue;
        ++counts.requested;
        DualGridQuad q{};
        if(quad_at(keys,i,r,axis,q)) {
            sink(counts.emitted,q);
            ++counts.emitted;
        } else ++counts.missing;
    }
    return counts;
}
} // namespace dual_grid_detail

// One input row = occupied voxel and packed intersected-axis bits x/y/z.
// Report incomplete neighborhoods (including domain edges); never fabricate
// a vertex or silently wrap packed coordinate carries.
inline DualGridStatus count_sparse_dual_quads(std::span<const std::uint32_t> keys,
    std::span<const std::uint8_t> flags,unsigned r,DualGridCounts& result) noexcept {
    const auto status=dual_grid_detail::validate(keys,flags,r);
    if(status!=DualGridStatus::Ok) return status;
    const auto count_span=std::span{&result,std::size_t{1}};
    if(sparse_grid_detail::overlaps(count_span,keys) ||
       sparse_grid_detail::overlaps(count_span,flags)) return DualGridStatus::Overlap;
    result=dual_grid_detail::walk(keys,flags,r,[](std::size_t,const DualGridQuad&) noexcept {});
    return DualGridStatus::Ok;
}

// For caller planning only; shared UMA owner must admit real input/output
// buffers and overhead before any allocation. Max three quads per occupied row.
inline bool sparse_dual_quad_bytes(std::size_t count,std::size_t& bytes) noexcept {
    if(count>3u*kSparseGridMaxVoxels) return false;
    bytes=count*sizeof(DualGridQuad);
    return true;
}

// Two passes: exact preflight then emission; no output/result writes on refusal.
// Mutable buffers and result must not overlap inputs or each other.
// A missing count > 0 denotes incomplete topology, NOT a watertight mesh.
inline DualGridStatus build_sparse_dual_quads(std::span<const std::uint32_t> keys,
    std::span<const std::uint8_t> flags,unsigned r,std::span<DualGridQuad> output,
    DualGridCounts& result) noexcept {
    const auto status=dual_grid_detail::validate(keys,flags,r);
    if(status!=DualGridStatus::Ok) return status;
    const auto counts=dual_grid_detail::walk(keys,flags,r,[](std::size_t,const DualGridQuad&) noexcept {});
    if(output.size()<counts.emitted) return DualGridStatus::Capacity;
    const auto used=output.first(counts.emitted);
    const auto count_span=std::span{&result,std::size_t{1}};
    if(sparse_grid_detail::overlaps(used,keys) || sparse_grid_detail::overlaps(used,flags) ||
       sparse_grid_detail::overlaps(count_span,keys) || sparse_grid_detail::overlaps(count_span,flags) ||
       sparse_grid_detail::overlaps(count_span,used)) return DualGridStatus::Overlap;
    dual_grid_detail::walk(keys,flags,r,[used](std::size_t i,const DualGridQuad& q) noexcept {
        used[i]=q;
    });
    result=counts;
    return DualGridStatus::Ok;
}
} // namespace mtb::geometry
