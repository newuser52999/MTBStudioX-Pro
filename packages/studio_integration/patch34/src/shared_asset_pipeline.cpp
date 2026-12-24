#include "mtbx/studio/shared_asset_pipeline.hpp"
#include <algorithm>
namespace mtbx::studio {
bool valid_studio(Studio s) noexcept {
 return static_cast<unsigned int>(s)<=static_cast<unsigned int>(Studio::Simulation);
}
bool valid_profile(GameProfile p) noexcept {
 return static_cast<unsigned int>(p)<=static_cast<unsigned int>(GameProfile::AAAFPS);
}
bool valid_asset_kind(AssetKind k) noexcept {
 return static_cast<unsigned int>(k)<=static_cast<unsigned int>(AssetKind::Prefab);
}
const SharedAsset* SharedAssetRegistry::find(const std::string& id) const noexcept {
 const auto it=std::find_if(assets_.begin(),assets_.end(),
  [&](const SharedAsset& a){return a.provenance.artifact_id==id;});
 return it==assets_.end()?nullptr:&(*it);
}
Result SharedAssetRegistry::publish(const SharedAsset& asset) {
 if(!creative::validate_artifact(asset.provenance,true))
  return {Error::InvalidArtifact,"artifact must have approved licence, validation evidence and production approval"};
 if(asset.content_hash.empty()) return {Error::MissingHash,"content hash is required"};
 if(asset.storage_uri.empty()) return {Error::MissingStorage,"storage URI is required"};
 if(!valid_asset_kind(asset.kind)) return {Error::InvalidKind,"asset kind is invalid"};
 if(asset.permitted_studios.empty()) return {Error::StudioNotPermitted,"at least one target studio is required"};
 for(const auto studio:asset.permitted_studios)
  if(!valid_studio(studio)) return {Error::InvalidTarget,"studio identifier is invalid"};
 for(const auto profile:asset.permitted_profiles)
  if(!valid_profile(profile)) return {Error::InvalidTarget,"game profile identifier is invalid"};
 if(find(asset.provenance.artifact_id)!=nullptr)
  return {Error::DuplicateAsset,"asset ID already exists; publish a new versioned ID"};
 assets_.push_back(asset);
 return {};
}
Result SharedAssetRegistry::assign(const Assignment& assignment,std::uint64_t budget) const {
 if(!valid_studio(assignment.target_studio)||!valid_profile(assignment.target_profile))
  return {Error::InvalidTarget,"studio or game profile identifier is invalid"};
 const auto* asset=find(assignment.asset_id);
 if(asset==nullptr) return {Error::MissingAsset,"asset ID was not found"};
 if(std::find(asset->permitted_studios.begin(),asset->permitted_studios.end(),
              assignment.target_studio)==asset->permitted_studios.end())
  return {Error::StudioNotPermitted,"asset is not approved for target studio"};
 if(assignment.target_profile!=GameProfile::None &&
    std::find(asset->permitted_profiles.begin(),asset->permitted_profiles.end(),
              assignment.target_profile)==asset->permitted_profiles.end())
  return {Error::ProfileNotPermitted,"asset is not approved for target game profile"};
 if(asset->estimated_memory_bytes>budget)
  return {Error::MemoryBudgetExceeded,"asset exceeds target memory budget"};
 return {};
}
} // namespace mtbx::studio
