#pragma once
#include "asset_decode_queue.hpp"
#include "hybrid_project_session.hpp"
#include <optional>
#include <string>
#include <utility>

namespace mtb::hybrid {

template<class Image> struct DecodedAsset {
 Image image;
 std::string content_hash;
};

template<class Image> struct AssetImportCompletion {
 std::uint64_t id=0;
 sim_make::AssetState state=sim_make::AssetState::Failed;
 std::string content_hash;
 std::optional<Image> image;
};

// Shared asynchronous import path. It records the asset in the active
// specialist engine's project catalog before decoding, then commits the
// result back to that same project-wide catalog when polled.
template<class Image> class AssetImportPipeline {
 assets::DecodeQueue<DecodedAsset<Image>> queue_;
 sim_make::HybridProjectSession* project_=nullptr;
 std::uint64_t project_generation_=0;
public:
 bool busy()const{return queue_.busy();}

 template<class Decode> bool start(sim_make::HybridProjectSession& project,
                                    const sim_make::AssetRecord& record,
                                    Decode decode) {
  if(!project.open()||busy()||record.engine!=project.setup().engine)return false;
  if(!project.add_asset(record))return false;
  if(!queue_.start(record.id,std::move(decode))){
   project.assets().remove(record.id);
   return false;
  }
  project_=&project;project_generation_=project.generation();
  return true;
 }

 bool poll(AssetImportCompletion<Image>& completion) {
  std::uint64_t id=0;
  std::optional<DecodedAsset<Image>> decoded;
  if(!queue_.poll(id,decoded))return false;
  // A project opened meanwhile can reuse this asset id; the result is not its.
  if(!project_||!project_->open()||project_->generation()!=project_generation_||
     !project_->assets().find(id)){
   project_=nullptr;
   return false;
  }
  AssetImportCompletion<Image> next;
  next.id=id;
  if(decoded){
   next.state=sim_make::AssetState::Imported;
   next.content_hash=decoded->content_hash;
   next.image=std::move(decoded->image);
  }else{
   next.state=sim_make::AssetState::Failed;
  }
  if(!project_->assets().set_import_result(id,next.state,next.content_hash)){
   project_=nullptr;
   return false;
  }
  completion=std::move(next);
  project_=nullptr;
  return true;
 }
};

} // namespace mtb::hybrid
