#pragma once
#include "provider.hpp"
#include <functional>
#include <string>
namespace mtb::geometry {
enum class Studio { Character, Stage, CloneFusion };
struct Job { Request request; Studio studio; std::string input_asset_id; };
enum class JobStatus { Rejected, WorkerUnavailable, Failed, AwaitingPreview };
struct Output { JobStatus status; std::string staged_asset_id; };
using Worker = std::function<std::string(const Job&)>;
inline Output dispatch(const std::vector<Adapter>& adapters,const Job& job,const Worker& worker) {
 if(job.input_asset_id.empty() || choose(adapters,job.request)!=Status::Ready)
  return {JobStatus::Rejected,{}};
 if(!worker)return {JobStatus::WorkerUnavailable,{}};
 try {
  auto id=worker(job);
  if(id.empty())return {JobStatus::Failed,{}};
  return {JobStatus::AwaitingPreview,id};
 } catch(...) {return {JobStatus::Failed,{}};}
}
}
