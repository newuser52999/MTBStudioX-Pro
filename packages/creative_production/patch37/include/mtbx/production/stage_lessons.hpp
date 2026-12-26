#pragma once
#include "mtbx/production/stage_uma.hpp"
#include "intelligence/experiment_knowledge_uma.hpp"
#include <map>
#include <mutex>
#include <set>

namespace mtbx::production {
namespace stage_learning=mtb::ai::v2::learning;

// Read-only development evidence. A match never approves an asset, enables
// a provider, executes a note or grants permission to train a model.
struct StageLessonPair {
 std::shared_ptr<const stage_learning::ExperimentFinding> repair;
 std::shared_ptr<const stage_learning::ExperimentFinding> failure;
 [[nodiscard]] explicit operator bool() const noexcept { return repair&&failure; }
};

class StageLessons final {
 using Records=std::vector<stage_learning::ExperimentFinding>;
 using Index=stage_learning::UmaAdmittedExperimentKnowledgeIndex;
 // The source storage also owns the manager. Retire the index first.
 std::shared_ptr<const Records> records_;
 // HAI-12 requires its owner to serialize access, including lookups.
 mutable std::mutex query_lock_;
 std::unique_ptr<Index> index_;
 StageLessons()=default;
public:
 StageLessons(const StageLessons&)=delete;
 StageLessons& operator=(const StageLessons&)=delete;

 // Use a trusted V9E snapshot. The caller estimates separate reservations
 // for reading/retaining the source and for the disposable HAI-12 index.
 // Return a new book only after validating the entire snapshot.
 [[nodiscard]] static std::unique_ptr<const StageLessons> load(
  const std::wstring& path,std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,
  const stage_learning::KnowledgeUmaBudget& limits,std::uint64_t source_reservation_bytes) {
  using namespace stage_learning;
  if(!manager||path.empty()||path.find(L'\0')!=std::wstring::npos||
     limits.maximum_records<2U||limits.maximum_query_results<2U||
     limits.maximum_query_results>limits.maximum_records||!limits.maximum_file_bytes||
     !limits.maximum_payload_bytes||limits.reservation_bytes<=limits.maximum_payload_bytes||
     source_reservation_bytes<=limits.maximum_payload_bytes) return {};
  auto source=detail::StageStorage<Records>::reserve(manager,"V9E-lessons",source_reservation_bytes);
  if(!source) return {};
  auto input=ExperimentLedgerReader(path,limits.maximum_file_bytes,65536U,
   limits.maximum_records,limits.maximum_payload_bytes).load();
  if(!input.success||input.ignored_incomplete_tail_bytes||input.records.empty()) return {};
  // These fields follow this project's #273 inbox export. Correlating
  // revisions guards against a mixed snapshot, it does not sign the file.
  const auto identifier=[](const std::string& text,std::size_t length) {
   return text.size()==length&&text.find_first_not_of("0123456789abcdef")==std::string::npos;
  };
  const auto present=[](const std::string& text) {
   return text.find_first_not_of(" \t\r\n\f\v")!=std::string::npos;
  };
  std::set<std::string> experiments;
  std::map<std::string,unsigned> pairs;
  for(const auto& record:input.records) {
   if(record.studio!=Studio::Shared||record.task_class!="build"||
      !record.algorithm_id.starts_with("v9e-")||record.algorithm_id.size()<=4U||
      record.algorithm_id.size()>128U||record.algorithm_id.find_first_not_of(
       "abcdefghijklmnopqrstuvwxyz0123456789-_")!=std::string::npos||
      !identifier(record.repository_commit,40U)||!identifier(record.record_id,64U)||
      !identifier(record.experiment_id,64U)||!experiments.insert(record.experiment_id).second||
      record.candidate_revision!=record.repository_commit||
      record.algorithm_version!=record.repository_commit||
      record.source_uri!="https://github.com/newuser52999/MTBStudioX-Pro/commit/"+record.repository_commit||
      !present(record.source_license_spdx)||!present(record.evidence_based_lesson)||
      !present(record.limitations)||record.stdout_truncated||record.stderr_truncated) return {};
   auto& flags=pairs[record.algorithm_id];
   if(record.outcome==ExperimentOutcome::Passed&&record.failure_reason.empty()) flags|=1U;
   else if(record.outcome==ExperimentOutcome::Failed&&present(record.failure_reason)&&
           !record.correctness_parity_verified) flags|=2U;
   else return {};
  }
  if(input.records.size()!=2U*pairs.size()) return {};
  for(const auto& item:pairs) if(item.second!=3U) return {};

  // Read once. Ranked source indices must address this very same version
  // even if a subsequent export atomically replaces the file.
  source->data=std::move(input.records);
  std::unique_ptr<StageLessons> book(new StageLessons);
  book->records_=std::shared_ptr<const Records>(source,&source->data);
  book->index_=std::make_unique<Index>(*manager,limits);
  const auto result=book->index_->rebuild(*book->records_);
  if(!result.success||result.rejected_invalid||result.duplicate_ids||
     result.indexed_records!=book->records_->size()) return {};
  return book;
 }

 [[nodiscard]] StageLessonPair find(stage_learning::Studio studio,const std::string& topic) const {
  using namespace stage_learning;
  if(static_cast<unsigned>(studio)>static_cast<unsigned>(Studio::Shared)||
     !topic.starts_with("v9e-")||topic.size()>128U) return {};
  KnowledgeQuery query;
  query.requesting_studio=studio;
  query.task_class="build";
  query.algorithm_id=topic;
  query.max_results=2U;
  std::lock_guard guard(query_lock_);
  const auto result=index_->retrieve(query);
  const auto& hits=result.retrieval.findings;
  if(!result.index_ready||hits.size()!=2U) return {};
  const auto& pass=records_->at(hits[0].source_index);
  const auto& fail=records_->at(hits[1].source_index);
  // The generic ranker boosts topic matches but can return other topics.
  if(pass.algorithm_id!=topic||fail.algorithm_id!=topic||
     pass.outcome!=ExperimentOutcome::Passed||fail.outcome!=ExperimentOutcome::Failed) return {};
  return {{records_,&pass},{records_,&fail}};
 }
};
} // namespace mtbx::production
