#pragma once
#include "generation.hpp"
#include "glb.hpp"
#include <functional>
#include <string>
#include <vector>
#include <utility>
namespace mtb::geometry {
enum class StageStatus { Rejected, InvalidGLB, AwaitingPreview, ImportDeclined, SinkUnavailable, ImportFailed, Imported };
struct PendingAsset {
 Job job;
 std::vector<unsigned char> glb;
 bool validated=false;
};
struct StageResult {
 StageStatus status=StageStatus::Rejected;
 PendingAsset pending;
};
// This is a boundary for an AssetDatabase callback, not a database implementation.
using ImportSink=std::function<std::string(const Job&,const std::vector<unsigned char>&)>;
inline StageResult stage_glb(const std::vector<Adapter>& adapters,const Job& job,
                            std::vector<unsigned char> bytes,std::size_t max_bytes=128u*1024u*1024u) {
 if(job.input_asset_id.empty()||choose(adapters,job.request)!=Status::Ready)
  return {StageStatus::Rejected,{}};
 if(!glb_container_valid(bytes,max_bytes))return {StageStatus::InvalidGLB,{}};
 return {StageStatus::AwaitingPreview,{job,std::move(bytes),true}};
}
struct ImportResult { StageStatus status=StageStatus::Rejected;std::string asset_id;};
inline ImportResult import_approved(const std::vector<Adapter>& adapters,const PendingAsset& pending,
                                    bool user_approved,const ImportSink& sink) {
 if(!pending.validated||!glb_container_valid(pending.glb)||
    pending.job.input_asset_id.empty()||choose(adapters,pending.job.request)!=Status::Ready)
  return {StageStatus::Rejected,{}};
 if(!user_approved)return {StageStatus::ImportDeclined,{}};
 if(!sink)return {StageStatus::SinkUnavailable,{}};
 try {
  auto id=sink(pending.job,pending.glb);
  if(id.empty())return {StageStatus::ImportFailed,{}};
  return {StageStatus::Imported,std::move(id)};
 }catch(...){return {StageStatus::ImportFailed,{}};}
}
}
