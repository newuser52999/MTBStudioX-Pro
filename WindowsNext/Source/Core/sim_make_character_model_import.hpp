#pragma once
#include "sim_make_asset_catalog.hpp"
#include "../../../integrations/GeometryProviderRegistry/glb.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mtb::sim_make {
// Validates the GLB 2.0 container before registering a character model.
// Geometry decoding remains the responsibility of the geometry provider.
class CharacterModelImport {
 std::size_t max_bytes_=128u*1024u*1024u;
public:
 explicit CharacterModelImport(std::size_t max_bytes=128u*1024u*1024u)
  :max_bytes_(max_bytes){}
 bool validate_glb(const std::vector<unsigned char>& bytes)const{
  return mtb::geometry::glb_container_valid(bytes,max_bytes_);
 }
 bool register_glb(const std::vector<unsigned char>& bytes,const AssetRecord& record,
                   AssetCatalog& catalog)const{
  if(record.kind!=AssetKind::Character||record.state!=AssetState::Imported||
     record.relative_source.size()<5||
     record.relative_source.substr(record.relative_source.size()-4)!=".glb"||
     !validate_glb(bytes))return false;
  return catalog.add(record);
 }
};
} // namespace mtb::sim_make
