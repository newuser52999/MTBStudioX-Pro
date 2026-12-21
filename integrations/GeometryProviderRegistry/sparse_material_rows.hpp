#pragma once
// Copyright (c) 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Independent safety check for separate geometry/material voxel streams.
#include "sparse_grid_keys.hpp"
#include <cstddef>
#include <cstdint>
#include <span>

namespace mtb::geometry {
enum class MaterialRowsStatus { Ok, InvalidShape, InvalidKeys, Missing, Extra, Capacity, Overlap };
enum class MaterialRowsPolicy { Exact, AllowExtraMaterialRows };

// Build an index gather plan, not a texture/material converter. Source rows
// must already be sorted together with their keys. Geometry keys are mandatory.
// Extra material rows require explicit opt-in; missing geometry is never filled.
// Linear merge, no heap allocation, no output mutation on failure.
inline MaterialRowsStatus match_sparse_material_rows(
    std::span<const std::uint32_t> geometry,std::span<const std::uint32_t> material,
    unsigned resolution,MaterialRowsPolicy policy,std::span<std::uint32_t> rows) noexcept {
    if(!sparse_grid_detail::valid_resolution(resolution) ||
       (policy!=MaterialRowsPolicy::Exact && policy!=MaterialRowsPolicy::AllowExtraMaterialRows))
        return MaterialRowsStatus::InvalidShape;
    if(geometry.size()>kSparseGridMaxVoxels || material.size()>kSparseGridMaxVoxels ||
       rows.size()<geometry.size()) return MaterialRowsStatus::Capacity;
    if(!sparse_grid_detail::valid_keys(geometry,resolution) ||
       !sparse_grid_detail::valid_keys(material,resolution)) return MaterialRowsStatus::InvalidKeys;
    const auto used=rows.first(geometry.size());
    if(sparse_grid_detail::overlaps(used,geometry) ||
       sparse_grid_detail::overlaps(used,material)) return MaterialRowsStatus::Overlap;
    std::size_t j=0;
    for(auto key:geometry) {
        while(j<material.size() && material[j]<key) ++j;
        if(j==material.size() || material[j]!=key) return MaterialRowsStatus::Missing;
        ++j;
    }
    if(policy==MaterialRowsPolicy::Exact && geometry.size()!=material.size())
        return MaterialRowsStatus::Extra;
    j=0;
    for(std::size_t i=0;i<geometry.size();++i) {
        while(material[j]<geometry[i]) ++j; // lookup existence proven above
        used[i]=static_cast<std::uint32_t>(j++);
    }
    return MaterialRowsStatus::Ok;
}
} // namespace mtb::geometry
