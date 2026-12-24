#include "mtbx/studio/shared_asset_pipeline.hpp"
#include <iostream>
using namespace mtbx::studio;
static SharedAsset make_asset() {
 SharedAsset a{}; a.provenance.artifact_id="hero-v1";
 a.provenance.generator_version="generator-1"; a.provenance.license_id="project-original";
 a.provenance.license_approved=true; a.provenance.validation_passed=true;
 a.provenance.production_approved=true; a.provenance.evidence_ref="test://validation";
 a.kind=AssetKind::Character; a.content_hash="sha256:test-hash"; a.storage_uri="project://assets/hero";
 a.permitted_studios={Studio::Game,Studio::Asset3D,Studio::Animation,Studio::Movie};
 a.permitted_profiles={GameProfile::SurvivalHorror,GameProfile::PlatformerMetroidvania};
 a.estimated_memory_bytes=1024u; return a;
}
int main() {
 SharedAssetRegistry registry; auto a=make_asset();
 if(!registry.publish(a)) return 1;
 if(registry.size()!=1u||registry.find("hero-v1")==nullptr) return 2;
 if(registry.publish(a).error!=Error::DuplicateAsset) return 3;
 Assignment assign{"hero-v1",Studio::Game,GameProfile::SurvivalHorror};
 if(!registry.assign(assign,2048u)) return 4;
 assign.target_studio=Studio::Simulation;
 if(registry.assign(assign,2048u).error!=Error::StudioNotPermitted) return 5;
 assign.target_studio=Studio::Game; assign.target_profile=GameProfile::AAARacing;
 if(registry.assign(assign,2048u).error!=Error::ProfileNotPermitted) return 6;
 assign.target_profile=GameProfile::None;
 if(!registry.assign(assign,2048u)) return 7;
 if(registry.assign(assign,512u).error!=Error::MemoryBudgetExceeded) return 8;
 assign.asset_id="missing";
 if(registry.assign(assign,2048u).error!=Error::MissingAsset) return 9;
 SharedAssetRegistry empty; if(empty.find("x")!=nullptr) return 10;
 auto bad=make_asset(); bad.provenance.license_approved=false;
 if(registry.publish(bad).error!=Error::InvalidArtifact) return 11;
 bad=make_asset(); bad.content_hash.clear();
 if(registry.publish(bad).error!=Error::MissingHash) return 12;
 bad=make_asset(); bad.storage_uri.clear();
 if(registry.publish(bad).error!=Error::MissingStorage) return 13;
 bad=make_asset(); bad.permitted_studios.clear();
 if(registry.publish(bad).error!=Error::StudioNotPermitted) return 14;
 bad=make_asset(); bad.provenance.production_approved=false;
 if(registry.publish(bad).error!=Error::InvalidArtifact) return 15;
 bad=make_asset(); bad.provenance.evidence_ref.clear();
 if(registry.publish(bad).error!=Error::InvalidArtifact) return 16;
 assign.target_profile=static_cast<GameProfile>(255);
 if(registry.assign(assign,2048u).error!=Error::InvalidTarget) return 17;
 std::cout<<"shared_asset_pipeline_tests: 17 checks passed\n"; return 0;
}
