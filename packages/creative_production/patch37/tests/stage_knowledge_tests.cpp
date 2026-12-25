#include "mtbx/production/stage_lessons.hpp"
#include <iostream>
#include <map>
#include <array>
#include <atomic>
#include <barrier>
#include <thread>

// Standalone snapshot only. Do not modify a user's live experiment ledger.
int main(int argc,char** argv) {
 using namespace mtb::ai::v2::learning;
 using namespace mtbx::production;
 using namespace mtb::memory;
 constexpr auto file=L"learning/v9e.snapshot.jsonl";
 constexpr KnowledgeUmaBudget limits{128,1024U*1024U,8U*1024U*1024U,1024U*1024U,128};
 if(argc==2&&std::string(argv[1])=="--reject") {
  auto manager=std::make_shared<MtbUmaMemoryManager>();
  if(!manager->initialize({})) return 24;
  if(StageLessons::load(file,manager,limits,4U*1024U*1024U)) return 25;
  return manager->telemetry().active_allocations?26:0;
 }
 const auto loaded=ExperimentLedgerReader(file,limits.maximum_file_bytes,65536U,
    limits.maximum_records,limits.maximum_payload_bytes).load();
 if(!loaded.success||loaded.ignored_incomplete_tail_bytes||loaded.records.empty()) return 1;
 std::map<std::string,unsigned> outcomes;
 for(const auto& row:loaded.records) {
  if(row.studio!=Studio::Shared||row.task_class!="build"||
     row.algorithm_id.rfind("v9e-",0)!=0||row.repository_commit.size()!=40U||
     row.source_uri.find(row.repository_commit)==std::string::npos||
     row.evidence_based_lesson.empty()||row.limitations.empty()) return 2;
  if(row.outcome==ExperimentOutcome::Passed) outcomes[row.algorithm_id]|=1U;
  else if(row.outcome==ExperimentOutcome::Failed&&!row.failure_reason.empty()&&
          !row.correctness_parity_verified) outcomes[row.algorithm_id]|=2U;
  else return 3;
 }
 if(!outcomes.contains("v9e-stage-recovery")||!outcomes.contains("v9e-stage-interrupted-save")||
    loaded.records.size()!=2U*outcomes.size()) return 4;
 auto pool=std::make_shared<MtbUmaMemoryManager>();
 StageBuildSettings s;
 s.stage_id="v9e-evidence";
 const auto plan=plan_stage(s);
 if(!plan.status) return 5;
 UmaManagerConfig cfg;
 cfg.platform.os_reserved_floor_bytes=cfg.platform.physical_ram_bytes-limits.reservation_bytes-
                                      plan.payload_bytes+1U;
 if(!pool->initialize(cfg)) return 6;
 UmaAdmittedExperimentKnowledgeIndex index(*pool,limits);
 {
  const auto live=prepare_resident_stage(s,pool);
  if(!live.status||index.rebuild_from_ledger(file).success||index.has_reservation()) return 7;
 }
 const auto build=index.rebuild_from_ledger(file);
 if(!build.success||build.rejected_invalid||build.duplicate_ids||index.size()!=loaded.records.size())
  return 8;
 if(prepare_resident_stage(s,pool).status.error!=Error::SharedMemoryDenied) return 9;
 // Query the actual ranked index. The paired failure must be findable but
 // must never outrank its verified repair or enter a successes-only query.
 for(const auto studio:{Studio::Game,Studio::Asset3D,Studio::Animation,Studio::Movie,Studio::Simulation}) {
  for(const auto& [key,flags]:outcomes) {
   if(flags!=3U) return 10;
   KnowledgeQuery q;
   q.requesting_studio=studio;
   q.task_class="build";
   q.algorithm_id=key;
   q.max_results=2U;
   const auto result=index.retrieve(q);
   const auto& hits=result.retrieval.findings;
   if(!result.index_ready||hits.size()!=2U) return 11;
   const auto& pass=loaded.records.at(hits[0].source_index);
   const auto& fail=loaded.records.at(hits[1].source_index);
   if(pass.algorithm_id!=key||fail.algorithm_id!=key||pass.outcome!=ExperimentOutcome::Passed||
      fail.outcome!=ExperimentOutcome::Failed||hits[1].high_confidence||
      hits[0].relevance_score<=hits[1].relevance_score) return 12;
   q.include_failed_lessons=false;
   q.max_results=limits.maximum_query_results;
   const auto successes=index.retrieve(q);
   if(successes.retrieval.findings.size()!=outcomes.size()) return 13;
   for(const auto& hit:successes.retrieval.findings)
    if(loaded.records.at(hit.source_index).outcome!=ExperimentOutcome::Passed) return 14;
  }
 }
 if(!index.clear()||pool->telemetry().active_allocations!=0U) return 15;
 // Force denial after the source was admitted. No retained source or index
 // may leak out of a failed two-reservation load.
 constexpr std::uint64_t source=4U*1024U*1024U;
 if(StageLessons::load(file,pool,limits,source)||pool->telemetry().active_allocations) return 16;
 cfg.platform.os_reserved_floor_bytes=cfg.platform.physical_ram_bytes-source-limits.reservation_bytes;
 if(!pool->update_platform_snapshot(cfg.platform)) return 17;
 auto book=StageLessons::load(file,pool,limits,source);
 if(!book||book->find(Studio::Game,"v9e-unknown")||
    book->find(static_cast<Studio>(255),"v9e-stage-recovery")) return 18;
 for(const auto studio:{Studio::Game,Studio::Asset3D,Studio::Animation,Studio::Movie,Studio::Simulation}) {
  for(const auto& item:outcomes) {
   const auto pair=book->find(studio,item.first);
   if(!pair||pair.repair->algorithm_id!=item.first||pair.failure->algorithm_id!=item.first||
      pair.repair->outcome!=ExperimentOutcome::Passed||pair.failure->outcome!=ExperimentOutcome::Failed)
    return 19;
  }
 }
 std::atomic<unsigned> misses{};
 std::barrier start(5);
 {
  std::array<std::jthread,5> requests;
  for(std::size_t i=0;i<requests.size();++i) {
   requests[i]=std::jthread([&,i]{
    const auto studio=static_cast<Studio>(i);
    start.arrive_and_wait();
    for(unsigned k=0;k<40U;++k) {
     const auto pair=book->find(studio,k%2U?"v9e-stage-recovery":"v9e-stage-interrupted-save");
     if(!pair||pair.repair->algorithm_id!=pair.failure->algorithm_id||
        book->find(studio,"v9e-unknown")) ++misses;
    }
   });
  }
 }
 if(misses.load()) return 27;
 auto retained=book->find(Studio::Shared,"v9e-stage-recovery");
 book.reset();
 if(!retained||retained.failure->failure_reason.empty()||
    pool->telemetry().total_allocated_bytes!=source) return 20;
 retained={};
 if(pool->telemetry().active_allocations) return 21;
 auto invalid=limits;
 invalid.maximum_query_results=1U;
 if(StageLessons::load(file,pool,invalid,source)) return 22;
 invalid=limits;
 invalid.maximum_file_bytes=4U;
 if(StageLessons::load(file,pool,invalid,source)||pool->telemetry().active_allocations) return 23;
 std::cout<<outcomes.size()<<" failure/repair pairs retrieved in 5 studios, UMA released\n";
}
