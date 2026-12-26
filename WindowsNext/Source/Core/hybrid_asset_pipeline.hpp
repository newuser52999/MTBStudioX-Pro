#pragma once
#include "asset_decode_queue.hpp"
#include "sim_make_asset_catalog.hpp"
#include <optional>
#include <string>
#include <utility>

namespace mtb::sim_make { class HybridProjectSession; }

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
//
// A result is committed only to the record it was started for: same id,
// engine, kind, source path and state. If that record was removed, or the
// project was replaced and now holds another asset under the same id, the
// result is dropped and nothing in the catalog changes. A decoder that
// returns a hash the catalog cannot hold (over 128 characters) still
// completes, as Failed with no image, so the record never stays Pending.
// Project is the session type; it is a parameter only so the commit rules
// can be tested without the Windows-only session headers.
template<class Image,class Project=sim_make::HybridProjectSession> class AssetImportPipeline {
 assets::DecodeQueue<DecodedAsset<Image>> queue_;
 Project* project_=nullptr;
 sim_make::AssetRecord started_{};
 bool same_record(const sim_make::AssetRecord& item)const{
  return item.id==started_.id&&item.engine==started_.engine&&item.kind==started_.kind&&
   item.relative_source==started_.relative_source&&item.state==started_.state;
 }
public:
 bool busy()const{return queue_.busy();}

 template<class Decode> bool start(Project& project,
                                    const sim_make::AssetRecord& record,
                                    Decode decode) {
  if(!project.open()||busy()||record.engine!=project.setup().engine)return false;
  if(!project.add_asset(record))return false;
  if(!queue_.start(record.id,std::move(decode))){
   project.assets().remove(record.id);
   return false;
  }
  project_=&project;
  started_=record;
  return true;
 }

 bool poll(AssetImportCompletion<Image>& completion) {
  std::uint64_t id=0;
  std::optional<DecodedAsset<Image>> decoded;
  if(!queue_.poll(id,decoded))return false;
  const sim_make::AssetRecord* current=
   project_&&project_->open()&&id==started_.id?project_->assets().find(id):nullptr;
  if(!current||!same_record(*current)){
   project_=nullptr;
   return false;
  }
  AssetImportCompletion<Image> next;
  next.id=id;
  if(decoded&&decoded->content_hash.size()<=128){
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
