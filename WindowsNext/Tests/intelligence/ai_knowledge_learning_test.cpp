#include "../../Source/Core/intelligence/ai_knowledge_learning.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
  if (!ok) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
}

int main() {
  using namespace mtb::ai::v2;

  EnhancedKnowledgeBase kb;
  kb.seed_defaults();
  check(kb.upsert({"doc:racing-pid", "game", "AAA Racing PID Steering",
    "PID steering PID damping PID gains keep racing vehicles locked on track apex.",
    {"racing", "pid", "steering"}, "local:manual", true, 3, 100}),
    "Insert knowledge document");
  check(kb.upsert({"doc:generic-long", "shared", "Long General Notes",
    "A general note covering camera, audio, lighting, export, menus, icons, folders, shaders, UI, and briefly mentioning steering once among many unrelated words.",
    {"misc"}, "local:notes", false, 0, 100}),
    "Insert noisy comparison document");
  const auto hits = kb.search_bm25("PID racing steering", StudioDomain::Game, false, 3, true);
  check(!hits.empty() && hits.front().entry.id == "doc:racing-pid" &&
        !hits.front().match_explanation.empty(),
    "BM25 prefers relevant term frequency and returns match explanation");

  check(learning_detail::terms("quartz quartz quartz").size() == 3,
    "Tokenizer preserves repeated occurrences for BM25 term frequency");
  check(learning_detail::unique_terms("quartz quartz quartz").size() == 1,
    "Query terms are deduplicated so repeated query words do not multiply weight");

  EnhancedKnowledgeBase tf_kb;
  check(tf_kb.upsert({"doc:tf-high", "game", "Reservoir Candidate A",
    "quartz quartz quartz quartz filler alpha beta gamma delta epsilon",
    {}, "test", true, 100, 1}), "Insert high-term-frequency document");
  check(tf_kb.upsert({"doc:tf-low", "game", "Reservoir Candidate B",
    "quartz filler alpha beta gamma delta epsilon theta iota kappa",
    {}, "test", true, 100, 1}), "Insert low-term-frequency document");
  const auto tf_hits = tf_kb.search_bm25("quartz quartz", StudioDomain::Game,
                                         false, 2, true);
  check(tf_hits.size() == 2 && tf_hits.front().entry.id == "doc:tf-high" &&
        tf_hits.front().score > tf_hits.back().score,
    "BM25 ranks higher repeated term frequency above an equal-length document");
 
  const auto dir = std::filesystem::temp_directory_path() / "mtb_ai_knowledge_learning_test";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  const auto knowledge_file = dir / "knowledge.mtblearn";
  check(kb.save_to_file(knowledge_file) && kb.save_to_file(knowledge_file),
    "Knowledge references save atomically and create backup");
  EnhancedKnowledgeBase kb_reloaded;
  check(kb_reloaded.load_from_file(knowledge_file) && kb_reloaded.size() == kb.size(),
    "Knowledge references persist and reload with verified content");
  check(!kb_reloaded.search_bm25("BM25 retrieval", StudioDomain::Shared, false, 2, true).empty(),
    "Reloaded knowledge remains searchable after serialization round-trip");

  // Atomic writer must replace the primary and retain the prior generation as backup.
  const auto atomic_file = dir / "atomic-replace.mtblearn";
  check(learning_detail::atomic_write(atomic_file, "generation-one"),
    "Atomic writer creates initial knowledge generation");
  check(learning_detail::atomic_write(atomic_file, "generation-two"),
    "Atomic writer replaces existing knowledge generation");
  {
    std::ifstream primary(atomic_file, std::ios::binary);
    std::ifstream backup(atomic_file.string() + ".bak", std::ios::binary);
    const std::string primary_text((std::istreambuf_iterator<char>(primary)), {});
    const std::string backup_text((std::istreambuf_iterator<char>(backup)), {});
    check(primary_text == "generation-two" && backup_text == "generation-one",
      "Atomic replacement publishes new primary and preserves previous backup");
  }

  EnhancedEpisodicMemoryStore store(4);
  AlgorithmLearningRecord failure;
  failure.id = "lr:fail-pid";
  failure.studio = StudioDomain::Game;
  failure.algorithm_id = "algo:racing-pid-unclamped";
  failure.profile_name = "AAA Racing";
  failure.parameters_summary = "kp=8.0,kd=0.0,ki=1.5";
  failure.outcome = LearningOutcome::Failed;
  failure.root_cause = "integral-windup";
  failure.why_explanation = "Integral windup oscillated violently off-track after hairpin apex.";
  failure.metric_name = "lateral_error_m";
  failure.metric_value = 4.7;
  failure.hardware_backend = "cpu";
  failure.quality_score = 0.1;
  failure.tick = 1;
  failure.verified = true;
  failure.tags = {"racing", "pid", "oscillation"};
  check(store.record(failure), "Record verified failure with root cause and explanation");

  auto duplicate = failure;
  duplicate.id = "lr:fail-pid-duplicate";
  bool deduped = false;
  check(!store.record(duplicate, &deduped) && deduped,
    "Canonical content hash deduplicates records independently of record ID");
  // Delimiter characters in values must not make distinct field boundaries hash alike.
  AlgorithmLearningRecord delimiter_a = failure;
  delimiter_a.id = "lr:delimiter-a";
  delimiter_a.algorithm_id = "algo|controller";
  delimiter_a.profile_name = "racing";
  AlgorithmLearningRecord delimiter_b = failure;
  delimiter_b.id = "lr:delimiter-b";
  delimiter_b.algorithm_id = "algo";
  delimiter_b.profile_name = "controller|racing";
  EnhancedEpisodicMemoryStore delimiter_store(4);
  check(delimiter_store.record(delimiter_a),
    "Store first record with delimiter in algorithm identifier");
  bool delimiter_deduped = false;
  check(delimiter_store.record(delimiter_b, &delimiter_deduped) && !delimiter_deduped,
    "Length-prefixed canonical encoding prevents delimiter-boundary fingerprint collision");


  for (int i=0; i<6; ++i) {
    AlgorithmLearningRecord r;
    r.id = "lr:ok-" + std::to_string(i);
    r.studio = StudioDomain::Game;
    r.algorithm_id = "algo:racing-pid-clamped";
    r.outcome = LearningOutcome::Succeeded;
    r.why_explanation = "Clamped integral kept apex drift minimal run " + std::to_string(i);
    r.tick = static_cast<std::uint64_t>(10+i);
    r.verified = false;
    check(store.record(r), "Insert success and exercise bounded retention");
  }
  check(store.size() == 4 && store.retired_count() == 3,
    "Bounded retention retires older low-evidence records");
  const auto recalled = store.recall("racing pid", StudioDomain::Game, 4, true);
  check(recalled.size() == 1 && recalled.front().root_cause == "integral-windup",
    "Verified failure explanation survives retention pressure");

  const auto file = dir / "learning.mtblearn";
  check(store.save_to_file(file) && store.save_to_file(file),
    "Atomic persistence writes primary and backup");
  {
    std::ofstream bad(file, std::ios::binary | std::ios::trunc);
    bad << "MTBLEARN 1 0000000000000000\n0 0\n";
  }
  EnhancedEpisodicMemoryStore restored(4);
  check(!restored.load_from_file(file), "Corrupt checksum is rejected");
  check(restored.load_from_file_with_backup(file) && restored.size() == 4,
    "Backup recovery restores prior verified learning records");
  check(restored.retired_count() == 3, "Retired-record count persists");

  // A low-evidence arrival must never evict stronger verified knowledge.
  EnhancedEpisodicMemoryStore protected_store(2);
  AlgorithmLearningRecord verified_success;
  verified_success.id = "protected:verified-success";
  verified_success.studio = StudioDomain::Game;
  verified_success.algorithm_id = "algo:stable-controller";
  verified_success.outcome = LearningOutcome::Succeeded;
  verified_success.why_explanation = "Verified stable controller benchmark.";
  verified_success.quality_score = 0.95;
  verified_success.tick = 10;
  verified_success.verified = true;
  check(protected_store.record(verified_success),
    "Insert high-quality verified success");

  AlgorithmLearningRecord verified_failure;
  verified_failure.id = "protected:verified-failure";
  verified_failure.studio = StudioDomain::Game;
  verified_failure.algorithm_id = "algo:unstable-controller";
  verified_failure.outcome = LearningOutcome::Failed;
  verified_failure.root_cause = "unstable-gain";
  verified_failure.why_explanation = "Verified failure caused by excessive proportional gain.";
  verified_failure.quality_score = 0.9;
  verified_failure.tick = 11;
  verified_failure.verified = true;
  check(protected_store.record(verified_failure),
    "Insert verified failure lesson");

  AlgorithmLearningRecord weak_arrival;
  weak_arrival.id = "protected:unverified-success";
  weak_arrival.studio = StudioDomain::Game;
  weak_arrival.algorithm_id = "algo:untested-controller";
  weak_arrival.outcome = LearningOutcome::Succeeded;
  weak_arrival.why_explanation = "Unverified model-generated success claim.";
  weak_arrival.quality_score = 1.0;
  weak_arrival.tick = 999;
  weak_arrival.verified = false;
  check(!protected_store.record(weak_arrival) && protected_store.size() == 2,
    "Unverified success cannot evict verified records even with newer tick and higher claimed score");
  const auto protected_recall = protected_store.recall("controller", StudioDomain::Game, 4, true);
  check(protected_recall.size() == 2 &&
        protected_recall[0].id != "protected:unverified-success" &&
        protected_recall[1].id != "protected:unverified-success",
    "Verified success and failure lessons remain available under retention pressure");

  // Promotion must default-deny unless the application supplies its trusted verifier.
  EnhancedEpisodicMemoryStore untrusted_upgrade_store(8);
  AlgorithmLearningRecord candidate;
  candidate.id = "upgrade:qwen-pid";
  candidate.studio = StudioDomain::Game;
  candidate.algorithm_id = "algo:qwen-pid-candidate";
  candidate.profile_name = "AAA Racing";
  candidate.outcome = LearningOutcome::Partial;
  candidate.why_explanation = "Qwen-proposed PID gain adjustment; not yet benchmark verified.";
  candidate.provenance = "provider=Qwen; model=qwen-model-id";
  candidate.tick = 20;
  check(untrusted_upgrade_store.record(candidate),
    "Store unverified candidate without a configured approval authority");
  check(!untrusted_upgrade_store.promote_verified(candidate.id, "self-declared-reviewer",
    "Self-asserted benchmark passed.", 30),
    "Promotion is denied when no trusted approval verifier is configured");

  EnhancedEpisodicMemoryStore upgrade_store(8,
    [](const AlgorithmLearningRecord& proposed, std::string_view reviewer,
       std::string_view evidence, std::uint64_t tick) {
      return proposed.id == "upgrade:qwen-pid" &&
             reviewer == "human-reviewer" &&
             evidence.find("Benchmark suite B-104 passed") != std::string_view::npos &&
             tick == 31;
    });
  check(upgrade_store.record(candidate), "Store unverified model research candidate");
  check(!upgrade_store.promote_verified(candidate.id, "", "benchmark report", 30),
    "Reject promotion without a named reviewer");
  check(!upgrade_store.promote_verified(candidate.id, "reviewer", "", 30),
    "Reject promotion without evidence");
  check(!upgrade_store.promote_verified(candidate.id, "self-declared-reviewer",
    "Benchmark suite B-104 passed; source and licence checked.", 31),
    "Trusted verifier rejects a self-declared reviewer identity");
  check(!upgrade_store.recall("qwen pid", StudioDomain::Game, 4, true).size(),
    "Unverified model candidate excluded from verified-only recall");
  check(upgrade_store.promote_verified(candidate.id, "human-reviewer",
    "Benchmark suite B-104 passed; source and licence checked.", 31),
    "Reviewer can promote existing candidate with recorded evidence");
  const auto upgraded = upgrade_store.recall("qwen pid", StudioDomain::Game, 4, true);
  check(upgraded.size() == 1 && upgraded.front().verified &&
        upgraded.front().provenance.find("human-reviewer") != std::string::npos &&
        upgraded.front().provenance.find("Benchmark suite B-104") != std::string::npos,
    "Promoted record becomes verified and retains reviewer evidence");
  check(!upgrade_store.promote_verified(candidate.id, "second-reviewer",
    "duplicate approval", 32),
    "Already verified record cannot be promoted a second time");

  // Simulate replacement of the candidate while the trusted verifier is running.
  // quality_score/tick are deliberately outside the canonical content hash.
  const auto race_file = dir / "approval-race.mtblearn";
  AlgorithmLearningRecord replacement_candidate = candidate;
  replacement_candidate.quality_score = 0.75;
  replacement_candidate.tick = 29;
  EnhancedEpisodicMemoryStore replacement_store(8);
  check(replacement_store.record(replacement_candidate) &&
        replacement_store.save_to_file(race_file),
    "Prepare concurrent replacement with identical content hash but changed metadata");
  EnhancedEpisodicMemoryStore* race_store_ptr = nullptr;
  EnhancedEpisodicMemoryStore race_store(8,
    [&](const AlgorithmLearningRecord&, std::string_view, std::string_view, std::uint64_t) {
      return race_store_ptr && race_store_ptr->load_from_file(race_file);
    });
  race_store_ptr = &race_store;
  check(race_store.record(candidate), "Insert candidate for approval race test");
  check(!race_store.promote_verified(candidate.id, "human-reviewer",
    "Benchmark suite B-105 passed.", 31),
    "Reject approval if candidate metadata changes while verifier is running");
  const auto race_after = race_store.recall("qwen pid", StudioDomain::Game, 4, false);
  check(race_after.size() == 1 && !race_after.front().verified &&
        race_after.front().quality_score == 0.75 && race_after.front().tick == 29,
    "Concurrent replacement remains unverified and is not overwritten by stale approval");

  const auto upgrade_file = dir / "upgrade-learning.mtblearn";
  check(upgrade_store.save_to_file(upgrade_file),
    "Persist promoted record and its audit evidence");
  EnhancedEpisodicMemoryStore upgrade_reloaded(8);
  check(upgrade_reloaded.load_from_file(upgrade_file),
    "Reload promoted learning record");
  const auto persisted_upgrade = upgrade_reloaded.recall("qwen pid",
    StudioDomain::Game, 4, true);
  check(persisted_upgrade.size() == 1 &&
        persisted_upgrade.front().provenance.find("Benchmark suite B-104") != std::string::npos,
    "Verification promotion and evidence survive restart");

  // Repeating a query word must not distort episodic-memory ranking.
  EnhancedEpisodicMemoryStore query_store(8);
  AlgorithmLearningRecord controller_lesson;
  controller_lesson.id = "query:controller";
  controller_lesson.studio = StudioDomain::Game;
  controller_lesson.algorithm_id = "algo:controller";
  controller_lesson.why_explanation = "Controller response tuning lesson.";
  controller_lesson.tick = 50;
  controller_lesson.verified = true;
  check(query_store.record(controller_lesson), "Insert controller retrieval lesson");
  AlgorithmLearningRecord gain_lesson;
  gain_lesson.id = "query:gain";
  gain_lesson.studio = StudioDomain::Game;
  gain_lesson.algorithm_id = "algo:gain";
  gain_lesson.why_explanation = "Gain stability tuning lesson.";
  gain_lesson.tick = 50;
  gain_lesson.verified = true;
  check(query_store.record(gain_lesson), "Insert gain retrieval lesson");
  const auto normal_query = query_store.recall("controller gain", StudioDomain::Game, 8, true);
  const auto repeated_query = query_store.recall("controller controller gain", StudioDomain::Game, 8, true);
  check(normal_query.size() == repeated_query.size() &&
        normal_query.size() == 2 &&
        normal_query[0].id == repeated_query[0].id &&
        normal_query[1].id == repeated_query[1].id,
    "Repeated query terms do not change episodic recall ranking");

  std::atomic_bool thread_failed{false};
  EnhancedEpisodicMemoryStore concurrent(256);
  std::thread writer([&] {
    for (int i=0; i<100; ++i) {
      AlgorithmLearningRecord r;
      r.id = "thread:" + std::to_string(i);
      r.algorithm_id = "algo:sim-transit";
      r.studio = StudioDomain::Simulation;
      r.outcome = LearningOutcome::Succeeded;
      r.why_explanation = "Concurrent learning record " + std::to_string(i);
      r.tick = static_cast<std::uint64_t>(i);
      if (!concurrent.record(std::move(r))) thread_failed.store(true);
    }
  });
  std::thread reader([&] {
    for (int i=0; i<100; ++i)
      (void)concurrent.recall("simulation transit", StudioDomain::Simulation, 8, false);
  });
  writer.join();
  reader.join();
  check(!thread_failed.load() && concurrent.size() == 100,
    "Concurrent learning writes and retrieval are mutex protected");

  std::filesystem::remove_all(dir, ec);
  std::cout << "ai_knowledge_learning_test: " << (failures == 0 ? "PASS" : "FAIL")
            << " (" << failures << " failures)\n";
  return failures == 0 ? 0 : 1;
}
