#pragma once
#include "sim_make_asset_catalog.hpp"
#include "../../../integrations/GeometryProviderRegistry/asset_staging.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>
#include <string>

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
 mtb::geometry::StageResult stage_generated_glb(
   const std::vector<mtb::geometry::Adapter>& adapters,const mtb::geometry::Job& job,
   std::vector<unsigned char> bytes)const{
  if(job.studio!=mtb::geometry::Studio::Character)
   return {mtb::geometry::StageStatus::Rejected,{}};
  return mtb::geometry::stage_glb(adapters,job,std::move(bytes),max_bytes_);
 }
 mtb::geometry::ImportResult import_generated_glb(
   const std::vector<mtb::geometry::Adapter>& adapters,
   const mtb::geometry::PendingAsset& pending,bool user_approved,
   const AssetRecord& record,AssetCatalog& catalog,
   const mtb::geometry::ImportSink& persist_asset)const{
  if(pending.job.studio!=mtb::geometry::Studio::Character||
     record.kind!=AssetKind::Character||record.state!=AssetState::Imported||
     record.relative_source.size()<5||
     record.relative_source.substr(record.relative_source.size()-4)!=".glb"||
     !validate_glb(pending.glb)||catalog.find(record.id))
   return {mtb::geometry::StageStatus::Rejected,{}};
  // Validate catalog constraints before calling the external persistence sink,
  // avoiding an orphaned file for a record that the catalog would reject.
  auto catalog_preflight=catalog;
  if(!catalog_preflight.add(record))
   return {mtb::geometry::StageStatus::Rejected,{}};
  auto sink=[&](const mtb::geometry::Job& job,const std::vector<unsigned char>& bytes)->std::string{
   if(!persist_asset)return {};
   const auto persisted_id=persist_asset(job,bytes);
   if(persisted_id.empty()||persisted_id!=std::to_string(record.id))return {};
   if(!catalog.add(record))return {};
   return persisted_id;
  };
  return mtb::geometry::import_approved(adapters,pending,user_approved,sink);
 }
};
} // namespace mtb::sim_make
