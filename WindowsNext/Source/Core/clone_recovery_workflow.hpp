#pragma once
#include "clone_recovery_manager.hpp"
#include "clone_frame_sequence_store.hpp"
#include <algorithm>
#include <utility>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
namespace mtb::clone {
enum class RecoveryAction { ReviewOnly, ResumeStaging, RestartImport, Dismiss };
struct RecoveryDecision {
 std::filesystem::path finding_path;
 RecoveryAction action=RecoveryAction::ReviewOnly;
 std::size_t expected_reusable_frames=0U;
};
// UI-neutral controller for a recovery screen. It exposes scan results and
// validates user decisions; it does not mutate media or claim a resume occurred.
class CloneRecoveryWorkflow final {
 CloneFolderLayout layout_;
 RecoveryScanResult scan_;
 bool scanned_=false;
 std::vector<RecoveryDecision> decisions_;
public:
 explicit CloneRecoveryWorkflow(CloneFolderLayout layout):layout_(std::move(layout)){}
 bool refresh(){
  auto candidate=CloneRecoveryManager::scan(layout_);
  if(!candidate.completed)return false;
  scan_=std::move(candidate);scanned_=true;decisions_.clear();return true;
 }
 bool scanned()const noexcept{return scanned_;}
 const RecoveryScanResult& findings()const noexcept{return scan_;}
 const std::vector<RecoveryDecision>& decisions()const noexcept{return decisions_;}
 bool choose(const std::filesystem::path& relative,RecoveryAction action){
  if(!scanned_||relative.empty()||relative.is_absolute())return false;
  const auto found=std::find_if(scan_.findings.begin(),scan_.findings.end(),
   [&](const RecoveryFinding& item){return item.relative_path==relative;});
  if(found==scan_.findings.end())return false;
  if(action==RecoveryAction::ResumeStaging&&
     (found->kind!=RecoveryFindingKind::IncompleteFrameStaging||found->reusable_frames==0U))return false;
  auto it=std::find_if(decisions_.begin(),decisions_.end(),
   [&](const RecoveryDecision& item){return item.finding_path==relative;});
  RecoveryDecision decision{relative,action,found->reusable_frames};
  if(it==decisions_.end())decisions_.push_back(std::move(decision));else *it=std::move(decision);
  return true;
 }
 FrameStoreResult resume_frames(const std::filesystem::path& relative,
   std::uint32_t frames_per_second,
   const std::vector<FfmpegVideoProvider::ExtractedVideoFrame>& frames) {
  if(!scanned_)return {FrameStoreError::InvalidInput,{},0U};
  const auto decision=std::find_if(decisions_.begin(),decisions_.end(),
   [&](const RecoveryDecision& item){return item.finding_path==relative&&item.action==RecoveryAction::ResumeStaging;});
  if(decision==decisions_.end()||decision->expected_reusable_frames==0U||
     frames.size()<decision->expected_reusable_frames)return {FrameStoreError::InvalidInput,{},0U};
  const auto sequence_id=relative.filename().string();
  const std::string suffix=".staging";
  if(sequence_id.size()<=suffix.size()||sequence_id.substr(sequence_id.size()-suffix.size())!=suffix)
   return {FrameStoreError::InvalidInput,{},0U};
  const auto id=sequence_id.substr(0,sequence_id.size()-suffix.size());
  if(frames.size()>10000U)return {FrameStoreError::InvalidInput,{},0U};
  return CloneFrameSequenceStore::resume(layout_,id,frames_per_second,frames);
 }
 bool save_review_report(const std::string& filename="recovery_review.txt")const noexcept{
  if(!scanned_||filename.empty()||
     filename.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-." )!=std::string::npos)return false;
  try{
   std::error_code ec;const auto directory=layout_.reports();
   std::filesystem::create_directories(directory,ec);if(ec)return false;
   const auto target=directory/filename;if(std::filesystem::exists(target,ec)||ec)return false;
   const auto staging=directory/(filename+".staging");if(std::filesystem::exists(staging,ec)||ec)return false;
   {std::ofstream out(staging,std::ios::out|std::ios::trunc);if(!out)return false;
    out<<"MTB_CLONE_RECOVERY_REVIEW 1\nFINDINGS "<<scan_.findings.size()<<"\nDECISIONS "<<decisions_.size()<<"\n";
    for(const auto& d:decisions_)out<<static_cast<unsigned>(d.action)<<' '<<d.finding_path.generic_string()<<' '<<d.expected_reusable_frames<<"\n";
    out.flush();if(!out){std::filesystem::remove(staging,ec);return false;}}
   std::filesystem::rename(staging,target,ec);if(ec){std::filesystem::remove(staging,ec);return false;}return true;
  }catch(...){return false;}
 }
};
} // namespace mtb::clone
