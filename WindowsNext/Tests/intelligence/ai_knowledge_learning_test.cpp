#include "../../Source/Core/intelligence/ai_knowledge_learning.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>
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

  check(!kb.upsert({"doc:invalid-domain", "animaton", "Misspelled Animation Domain",
    "This entry must not silently become unreachable to strict animation retrieval.",
    {"animation"}, "test", true, 100, 101}),
    "Reject unknown studio domains rather than storing unreachable knowledge");
  check(!kb.upsert({"doc:invalid-confidence", "animation", "Out-of-range Confidence",
    "Confidence is represented on a zero to one hundred scale.",
    {"confidence"}, "test", true, 101, 102}),
    "Reject knowledge confidence values outside the documented zero to one hundred range");
  check(kb.upsert({"doc:animation-valid", "animation", "Animation Domain Reference",
    "Animation rigging and motion validation reference.",
    {"animation", "rigging"}, "test", true, 100, 103}),
    "Accept a valid animation-domain knowledge record");
  const auto strict_animation = kb.search_bm25(
      "animation rigging", StudioDomain::Animation, true, 4, true);
  check(strict_animation.size() == 1 &&
        strict_animation.front().entry.id == "doc:animation-valid",
    "Strict studio retrieval returns only correctly classified domain records");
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

  EnhancedKnowledgeBase evidence_kb;
  const KnowledgeEntry verified_reference{
    "doc:stable-evidence", "shared", "Verified algorithm reference",
    "Verified formula and benchmark evidence must not be silently downgraded.",
    {"verified", "algorithm"}, "test:verified", true, 95, 100};
  check(evidence_kb.upsert(verified_reference),
    "Insert verified knowledge reference");
  auto downgraded_reference = verified_reference;
  downgraded_reference.content = "Unverified replacement with weaker evidence.";
  downgraded_reference.source = "test:unverified";
  downgraded_reference.verified = false;
  downgraded_reference.confidence = 100;
  downgraded_reference.timestamp = 1000;
  const auto retained_verified = evidence_kb.search_bm25(
      "verified formula benchmark", StudioDomain::Shared, false, 1, true);
  check(!evidence_kb.upsert(downgraded_reference) &&
        !retained_verified.empty() &&
        retained_verified.front().entry.content == verified_reference.content,
    "Unverified update cannot overwrite an existing verified knowledge record");

  auto weaker_confidence = verified_reference;
  weaker_confidence.content = "Lower confidence verified replacement.";
  weaker_confidence.confidence = 94;
  weaker_confidence.timestamp = 200;
  check(!evidence_kb.upsert(weaker_confidence),
    "Lower-confidence verified update is rejected");

  auto improved_reference = verified_reference;
  improved_reference.content = "Improved verified formula and benchmark evidence.";
  improved_reference.confidence = 98;
  improved_reference.timestamp = 101;
  const bool improved_upsert = evidence_kb.upsert(improved_reference);
  const auto improved_hits = evidence_kb.search_bm25(
      "improved verified formula", StudioDomain::Shared, false, 1, true);
  check(improved_upsert && !improved_hits.empty() &&
        improved_hits.front().entry.content == improved_reference.content,
    "Higher-confidence verified update replaces older knowledge");

  auto stale_reference = improved_reference;
  stale_reference.content = "Stale timestamp replacement.";
  stale_reference.timestamp = 100;
  check(!evidence_kb.upsert(stale_reference),
    "Older same-confidence update cannot replace newer knowledge");

  const auto concurrent_file = dir / "concurrent.mtblearn";
  std::atomic_bool write_failed{false};
  std::vector<std::thread> file_writers;
  for (int worker = 0; worker < 8; ++worker) {
    file_writers.emplace_back([&, worker] {
      for (int iteration = 0; iteration < 20; ++iteration) {
        const auto payload = learning_detail::wrap(
            "MTBTEST", "writer=" + std::to_string(worker) +
            ";iteration=" + std::to_string(iteration));
        if (!learning_detail::atomic_write(concurrent_file, payload))
          write_failed.store(true);
      }
    });
  }
  for (auto& writer : file_writers) writer.join();
  std::string concurrent_payload;
  check(!write_failed.load() &&
        learning_detail::read_checked(concurrent_file, "MTBTEST", concurrent_payload),
    "Concurrent independent writers leave a complete checksummed primary file");
  auto concurrent_backup = concurrent_file;
  concurrent_backup += ".bak";
  std::string backup_payload;
  check(learning_detail::read_checked(concurrent_backup, "MTBTEST", backup_payload),
    "Concurrent atomic replacement preserves a valid previous-file backup");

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
  failure.benchmark_evidence = BenchmarkEvidenceKind::Measured;
  failure.hardware_backend = "cpu";
  failure.hardware_vendor = "AMD";
  failure.hardware_architecture = "Ryzen 7 7800X3D";
  failure.hardware_driver_version = "cpu-runtime-1";
  failure.hardware_runtime_version = "native-c++20";
  failure.hardware_memory_bytes = 32ull * 1024ull * 1024ull * 1024ull;
  failure.quality_score = 0.1;
  failure.tick = 1;
  failure.verified = true;
  failure.tags = {"racing", "pid", "oscillation"};
  check(store.record(failure), "Record verified failure with root cause and explanation");

  AlgorithmLearningRecord unclassified_metric = failure;
  unclassified_metric.id = "lr:unclassified-metric";
  unclassified_metric.metric_name = "frame_time_ms";
  unclassified_metric.metric_value = 16.7;
  unclassified_metric.benchmark_evidence = BenchmarkEvidenceKind::NotRecorded;
  check(!store.record(unclassified_metric),
    "Reject numeric benchmark metrics without an explicit evidence classification");

  EnhancedEpisodicMemoryStore evidence_store(2);
  AlgorithmLearningRecord estimated_metric = failure;
  estimated_metric.id = "lr:estimated-metric";
  estimated_metric.metric_name = "estimated_frame_time_ms";
  estimated_metric.metric_value = 12.0;
  estimated_metric.benchmark_evidence = BenchmarkEvidenceKind::Estimated;
  check(evidence_store.record(estimated_metric),
    "Accept explicitly classified estimated benchmark evidence");
  AlgorithmLearningRecord invalid_evidence = failure;
  invalid_evidence.id = "lr:invalid-evidence";
  invalid_evidence.benchmark_evidence = static_cast<BenchmarkEvidenceKind>(255);
  check(!evidence_store.record(invalid_evidence),
    "Reject invalid benchmark evidence classifications");

  AlgorithmLearningRecord unidentified_measured = failure;
  unidentified_measured.id = "lr:unidentified-measured";
  unidentified_measured.hardware_architecture.clear();
  check(!evidence_store.record(unidentified_measured),
    "Reject measured benchmark evidence without device identity");

  EnhancedEpisodicMemoryStore hardware_store(8);
  auto amd_measured = failure;
  amd_measured.id = "lr:amd-gfx1150-measured";
  amd_measured.algorithm_id = "algo:amd-render";
  amd_measured.hardware_backend = "amd-igpu";
  amd_measured.hardware_vendor = "AMD";
  amd_measured.hardware_architecture = "gfx1150";
  amd_measured.hardware_driver_version = "32.0.21045.1000";
  amd_measured.hardware_runtime_version = "HIP-7";
  amd_measured.hardware_memory_bytes = 32ull * 1024ull * 1024ull * 1024ull;
  amd_measured.outcome = LearningOutcome::Succeeded;
  amd_measured.why_explanation = "Measured AMD gfx1150 rendering benchmark.";
  check(hardware_store.record(amd_measured),
    "Record measured benchmark with AMD device identity");

  auto nvidia_measured = amd_measured;
  nvidia_measured.id = "lr:nvidia-cuda-measured";
  nvidia_measured.algorithm_id = "algo:nvidia-render";
  nvidia_measured.hardware_vendor = "NVIDIA";
  nvidia_measured.hardware_architecture = "sm_90";
  nvidia_measured.hardware_backend = "cuda";
  nvidia_measured.why_explanation = "Measured NVIDIA CUDA rendering benchmark.";
  check(hardware_store.record(nvidia_measured),
    "Record separate NVIDIA benchmark identity");

  auto amd_estimate = amd_measured;
  amd_estimate.id = "lr:amd-estimated";
  amd_estimate.algorithm_id = "algo:amd-estimate";
  amd_estimate.benchmark_evidence = BenchmarkEvidenceKind::Estimated;
  amd_estimate.hardware_vendor.clear();
  amd_estimate.hardware_architecture.clear();
  amd_estimate.hardware_driver_version.clear();
  amd_estimate.hardware_runtime_version.clear();
  amd_estimate.hardware_memory_bytes = 0;
  amd_estimate.why_explanation = "Estimated AMD rendering performance.";
  check(hardware_store.record(amd_estimate),
    "Allow estimates but keep them separate from measured device results");

  HardwareBenchmarkTarget amd_target;
  amd_target.vendor = "AMD";
  amd_target.architecture = "gfx1150";
  amd_target.driver_version = "32.0.21045.1000";
  amd_target.runtime_version = "HIP-7";
  amd_target.minimum_memory_bytes = 16ull * 1024ull * 1024ull * 1024ull;
  const auto amd_candidates = hardware_store.recall_for_hardware(
      "rendering benchmark", StudioDomain::Game, 8, false,
      RecallPurpose::AllEvidence, amd_target);
  check(amd_candidates.size() == 1 &&
        amd_candidates.front().id == "lr:amd-gfx1150-measured",
    "Hardware recall excludes NVIDIA results and unmeasured estimates");
  amd_target.architecture = "gfx1100";
  check(hardware_store.recall_for_hardware(
      "rendering benchmark", StudioDomain::Game, 8, false,
      RecallPurpose::AllEvidence, amd_target).empty(),
    "Hardware recall rejects mismatched AMD GPU architecture");
  auto independently_reproduced = estimated_metric;
  independently_reproduced.id = "lr:independently-reproduced-metric";
  independently_reproduced.benchmark_evidence =
      BenchmarkEvidenceKind::IndependentlyReproduced;
  bool evidence_deduped = false;
  check(evidence_store.record(independently_reproduced, &evidence_deduped) &&
        evidence_deduped && evidence_store.size() == 1,
    "Duplicate benchmark record is promoted when evidence is independently reproduced");
  const auto promoted_benchmark = evidence_store.recall(
      "estimated frame time", StudioDomain::Game, 1, false,
      RecallPurpose::AllEvidence);
  check(!promoted_benchmark.empty() &&
        promoted_benchmark.front().benchmark_evidence ==
          BenchmarkEvidenceKind::IndependentlyReproduced,
    "Higher benchmark evidence classification survives duplicate promotion");

  AlgorithmLearningRecord device_variant = amd_measured;
  device_variant.id = "lr:amd-gfx1100-measured";
  device_variant.algorithm_id = "algo:amd-render";
  device_variant.hardware_architecture = "gfx1100";
  device_variant.hardware_driver_version = "32.0.21045.1000";
  device_variant.hardware_runtime_version = "HIP-7";
  device_variant.why_explanation = "Measured same algorithm on a different AMD GPU.";
  check(hardware_store.record(device_variant),
    "Store same algorithm benchmark separately for a different device architecture");
  check(hardware_store.size() == 4,
    "Hardware identity prevents cross-device benchmark deduplication");
  auto estimate_only = estimated_metric;
  estimate_only.id = "lr:estimate-only";
  estimate_only.metric_name = "forecast_latency";
  check(evidence_store.record(estimate_only), "Store a separate unpromoted estimate");
  const auto evidence_file = dir / "benchmark-evidence.mtblearn";
  check(evidence_store.save_to_file(evidence_file),
    "Persist explicit benchmark evidence classification");
  EnhancedEpisodicMemoryStore evidence_reloaded(2);
  check(evidence_reloaded.load_from_file(evidence_file),
    "Reload benchmark evidence classification");
  const auto reproduced_reloaded = evidence_reloaded.recall(
      "estimated frame time", StudioDomain::Game, 2, false,
      RecallPurpose::AllEvidence);
  check(reproduced_reloaded.size() == 1 &&
        reproduced_reloaded.front().benchmark_evidence == BenchmarkEvidenceKind::IndependentlyReproduced,
    "Upgraded evidence survives persistence round-trip");
  const auto estimated_reloaded = evidence_reloaded.recall(
      "forecast latency", StudioDomain::Game, 2, false, RecallPurpose::AllEvidence);
  check(estimated_reloaded.size() == 1 &&
        estimated_reloaded.front().benchmark_evidence == BenchmarkEvidenceKind::Estimated,
    "Estimated benchmark provenance survives persistence round-trip");

  auto duplicate = failure;
  duplicate.id = "lr:fail-pid-duplicate";
  bool deduped = false;
  check(!store.record(duplicate, &deduped) && deduped,
    "Canonical content hash deduplicates records independently of record ID");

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

  EnhancedEpisodicMemoryStore protected_store(2);
  AlgorithmLearningRecord verified_success;
  verified_success.id = "lr:verified-success";
  verified_success.algorithm_id = "algo:verified-pathfinder";
  verified_success.outcome = LearningOutcome::Succeeded;
  verified_success.verified = true;
  verified_success.quality_score = 0.95;
  verified_success.tick = 100;
  verified_success.why_explanation = "Verified pathfinder benchmark passed.";
  check(protected_store.record(verified_success),
    "Insert verified success into retention test");

  AlgorithmLearningRecord verified_failure;
  verified_failure.id = "lr:verified-failure";
  verified_failure.algorithm_id = "algo:verified-failure-case";
  verified_failure.outcome = LearningOutcome::Failed;
  verified_failure.verified = true;
  verified_failure.quality_score = 0.9;
  verified_failure.tick = 90;
  verified_failure.root_cause = "known-regression";
  verified_failure.why_explanation = "Verified regression must remain searchable.";
  check(protected_store.record(verified_failure),
    "Insert verified failure into retention test");

  AlgorithmLearningRecord weak_new_success;
  weak_new_success.id = "lr:unverified-new-success";
  weak_new_success.algorithm_id = "algo:unverified-new";
  weak_new_success.outcome = LearningOutcome::Succeeded;
  weak_new_success.verified = false;
  weak_new_success.quality_score = 1.0;
  weak_new_success.tick = 10000;
  weak_new_success.why_explanation = "New but not independently verified.";
  check(!protected_store.record(weak_new_success) &&
        protected_store.size() == 2 && protected_store.retired_count() == 0,
    "Unverified success cannot evict verified success or verified failure");

  EnhancedEpisodicMemoryStore tier_store(1);
  AlgorithmLearningRecord lower_quality;
  lower_quality.id = "lr:lower-quality";
  lower_quality.algorithm_id = "algo:tested";
  lower_quality.outcome = LearningOutcome::Succeeded;
  lower_quality.verified = true;
  lower_quality.quality_score = 0.6;
  lower_quality.tick = 10;
  lower_quality.why_explanation = "Lower-quality verified result.";
  check(tier_store.record(lower_quality), "Insert initial verified result");

  auto better_quality = lower_quality;
  better_quality.id = "lr:better-quality";
  better_quality.algorithm_id = "algo:tested-better";
  better_quality.quality_score = 0.8;
  better_quality.tick = 11;
  better_quality.why_explanation = "Higher-quality verified result.";
  check(tier_store.record(better_quality) && tier_store.size() == 1 &&
        tier_store.retired_count() == 1 &&
        tier_store.recall("higher quality verified result",
          StudioDomain::Shared, 1, true).front().id == "lr:better-quality",
    "Same-tier replacement requires and accepts strictly better quality evidence");
  const auto candidates = store.recall(
      "racing pid", StudioDomain::Game, 4, true,
      RecallPurpose::CandidateAlgorithms);
  check(candidates.empty(),
    "Failed algorithm is not returned as a candidate implementation");
  const auto recalled = store.recall(
      "racing pid", StudioDomain::Game, 4, true,
      RecallPurpose::FailureLessons);
  check(recalled.size() == 1 && recalled.front().root_cause == "integral-windup",
    "Verified failure explanation remains available in failure-lesson retrieval");

  EnhancedEpisodicMemoryStore promotion_store(4);
  AlgorithmLearningRecord experimental;
  experimental.id = "lr:promotion-experiment";
  experimental.studio = StudioDomain::Game;
  experimental.algorithm_id = "algo:adaptive-pathfinder";
  experimental.outcome = LearningOutcome::Succeeded;
  experimental.verified = false;
  experimental.quality_score = 0.55;
  experimental.tick = 10;
  experimental.why_explanation = "Adaptive pathfinder benchmark candidate.";
  check(promotion_store.record(experimental),
    "Record initial unverified algorithm experiment");

  auto verified_promotion = experimental;
  verified_promotion.id = "lr:promotion-verified";
  verified_promotion.verified = true;
  verified_promotion.quality_score = 0.92;
  verified_promotion.tick = 20;
  bool promotion_deduped = false;
  check(promotion_store.record(verified_promotion, &promotion_deduped) &&
        promotion_deduped && promotion_store.size() == 1,
    "Same implementation is promoted in place when stronger evidence arrives");
  const auto promoted = promotion_store.recall(
      "adaptive pathfinder", StudioDomain::Game, 4, true,
      RecallPurpose::CandidateAlgorithms);
  check(promoted.size() == 1 && promoted.front().verified &&
        promoted.front().quality_score == 0.92 && promoted.front().tick == 20,
    "Verified promotion is visible to candidate retrieval without duplicate records");

  auto weaker_replay = experimental;
  weaker_replay.id = "lr:promotion-stale-replay";
  weaker_replay.tick = 5;
  weaker_replay.quality_score = 0.4;
  bool stale_deduped = false;
  check(!promotion_store.record(weaker_replay, &stale_deduped) &&
        stale_deduped && promotion_store.size() == 1 &&
        promotion_store.recall("adaptive pathfinder", StudioDomain::Game, 1, true,
          RecallPurpose::CandidateAlgorithms).front().quality_score == 0.92,
    "Stale duplicate cannot downgrade promoted verification or quality evidence");

  EnhancedEpisodicMemoryStore retrieval_store(8);
  AlgorithmLearningRecord implementation_record;
  implementation_record.id = "lr:implementation-reference";
  implementation_record.studio = StudioDomain::Animation;
  implementation_record.algorithm_id = "algo:motion-retargeting";
  implementation_record.outcome = LearningOutcome::Succeeded;
  implementation_record.verified = true;
  implementation_record.quality_score = 0.9;
  implementation_record.tick = 20;
  implementation_record.implementation_reference = "docs/dstar_lite_implementation.md";
  implementation_record.provenance = "Recast Detour navigation integration study";
  implementation_record.licence = "BSD-3-Clause";
  implementation_record.hardware_backend = "AMD gfx1150 CPU fallback";
  implementation_record.why_explanation = "Verified motion retargeting reference.";
  check(retrieval_store.record(implementation_record),
    "Insert algorithm record with implementation and provenance metadata");
  AlgorithmLearningRecord repeated_term_record = implementation_record;
  repeated_term_record.id = "lr:term-frequency";
  repeated_term_record.algorithm_id = "algo:alternative";
  repeated_term_record.implementation_reference.clear();
  repeated_term_record.provenance.clear();
  repeated_term_record.licence.clear();
  repeated_term_record.hardware_backend.clear();
  repeated_term_record.why_explanation =
      "quartz quartz quartz quartz repeated term frequency retrieval benchmark.";
  repeated_term_record.tick = 21;
  check(retrieval_store.record(repeated_term_record),
    "Insert term-frequency comparison record");

  const auto reference_hits = retrieval_store.recall(
      "dstar lite implementation reference", StudioDomain::Animation, 4, true);
  check(!reference_hits.empty() &&
        reference_hits.front().id == "lr:implementation-reference",
    "Recall searches implementation references and provenance metadata");

  const auto single_term_hits = retrieval_store.recall(
      "quartz", StudioDomain::Animation, 4, false);
  const auto repeated_query_hits = retrieval_store.recall(
      "quartz quartz quartz quartz", StudioDomain::Animation, 4, false);
  check(single_term_hits.size() == repeated_query_hits.size() &&
        !single_term_hits.empty() &&
        single_term_hits.front().id == repeated_query_hits.front().id,
    "Repeated query terms do not artificially multiply retrieval relevance");

  const auto invalid_studio_hits = retrieval_store.recall(
      "quartz", static_cast<StudioDomain>(255), 4, false);
  check(invalid_studio_hits.empty(),
    "Invalid studio enum is rejected by algorithm recall");
  const auto invalid_purpose_hits = retrieval_store.recall(
      "quartz", StudioDomain::Animation, 4, false,
      static_cast<RecallPurpose>(255));
  check(invalid_purpose_hits.empty(),
    "Invalid recall purpose is rejected safely");
  AlgorithmLearningRecord successful_alternative = implementation_record;
  successful_alternative.id = "lr:successful-alternative";
  successful_alternative.algorithm_id = "algo:successful-alternative";
  successful_alternative.implementation_reference = "src/alternative.cpp";
  successful_alternative.provenance = "Original MTB benchmark";
  successful_alternative.licence = "MIT";
  successful_alternative.why_explanation = "Alternative successful quartz implementation.";
  successful_alternative.tick = 22;
  check(retrieval_store.record(successful_alternative),
    "Insert successful alternative for candidate/lesson separation");
  const auto candidate_only = retrieval_store.recall(
      "quartz", StudioDomain::Animation, 8, false,
      RecallPurpose::CandidateAlgorithms);
  const auto lesson_only = retrieval_store.recall(
      "quartz", StudioDomain::Animation, 8, false,
      RecallPurpose::FailureLessons);
  check(!candidate_only.empty() &&
        std::all_of(candidate_only.begin(), candidate_only.end(),
          [](const auto& r) { return r.outcome != LearningOutcome::Failed; }),
    "Candidate recall contains no failed implementations");
  check(std::all_of(lesson_only.begin(), lesson_only.end(),
          [](const auto& r) { return r.outcome == LearningOutcome::Failed; }),
    "Failure-lesson recall contains only failed implementations");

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

  // A repair save must not rotate a damaged primary into the recovery slot.
  check(restored.save_to_file(file), "Repair primary after backup recovery");
  EnhancedEpisodicMemoryStore recovery_probe(4);
  auto backup_file = file;
  backup_file += ".bak";
  check(recovery_probe.load_from_file(backup_file) && recovery_probe.size() == 4,
      "Valid backup survives resaving after primary damage");
  {
    std::ofstream broken(file, std::ios::binary | std::ios::trunc);
    broken << learning_detail::wrap("MTBLEARN", "V3 1 0\ninvalid record\n");
  }
  check(!recovery_probe.load_from_file(file) && restored.save_to_file(file) &&
      recovery_probe.load_from_file(backup_file) && recovery_probe.size() == 4,
      "Malformed records with a matching checksum cannot replace a healthy backup");
  {
    std::ofstream broken(knowledge_file, std::ios::binary | std::ios::trunc);
    broken << "MTBKNOWLEDGE 1 0000000000000000 extra\n0\n";
  }
  auto knowledge_backup = knowledge_file;
  knowledge_backup += ".bak";
  check(kb_reloaded.load_from_file_with_backup(knowledge_file) &&
      kb_reloaded.save_to_file(knowledge_file) && kb_reloaded.load_from_file(knowledge_backup),
      "Knowledge backup also survives recovery followed by a save");

  // V2 payload fixture: measured metric has no hardware identity. Loading
  // must migrate it to LegacyUnclassified before V3 hardware validation.
  {
    std::ostringstream legacy_canonical;
    legacy_canonical << 1 << '|' << "algo:legacy" << '|'
      << "AAA Racing" << '|' << "legacy parameters" << '|'
      << 0 << '|' << "" << '|' << "Legacy measured benchmark" << '|'
      << "frame_time_ms" << '|' << std::setprecision(17) << 16.0 << '|'
      << "amd-igpu" << '|' << "" << '|' << "" << '|' << "legacy source" << '|' << "MIT";
    const auto legacy_hash = learning_detail::hex64(
        learning_detail::fnv1a64(legacy_canonical.str()));
    std::ostringstream legacy_payload;
    legacy_payload << "V2 1 0\n"
      << std::quoted(std::string("lr:legacy-v2")) << ' '
      << std::quoted(legacy_hash) << ' ' << 1 << ' '
      << std::quoted(std::string("algo:legacy")) << ' '
      << std::quoted(std::string("AAA Racing")) << ' '
      << std::quoted(std::string("legacy parameters")) << ' '
      << 0 << ' ' << std::quoted(std::string()) << ' '
      << std::quoted(std::string("Legacy measured benchmark")) << ' '
      << std::quoted(std::string("frame_time_ms")) << ' '
      << 16.0 << ' ' << static_cast<unsigned>(BenchmarkEvidenceKind::Measured) << ' '
      << std::quoted(std::string("amd-igpu")) << ' '
      << 0.8 << ' ' << 5 << ' ' << 1 << ' '
      << std::quoted(std::string()) << ' '
      << std::quoted(std::string()) << ' '
      << std::quoted(std::string("legacy source")) << ' '
      << std::quoted(std::string("MIT")) << ' ' << 0 << '\n';
    const auto legacy_file = dir / "legacy-v2.mtblearn";
    {
      std::ofstream out(legacy_file, std::ios::binary | std::ios::trunc);
      out << learning_detail::wrap("MTBLEARN", legacy_payload.str());
    }
    EnhancedEpisodicMemoryStore migrated(4);
    check(migrated.load_from_file(legacy_file),
      "V2 measured benchmark without device identity migrates instead of failing load");
    const auto legacy_records = migrated.recall(
        "legacy measured benchmark", StudioDomain::Game, 2, false,
        RecallPurpose::AllEvidence);
    check(legacy_records.size() == 1 &&
          legacy_records.front().benchmark_evidence ==
            BenchmarkEvidenceKind::LegacyUnclassified,
      "Migrated V2 benchmark is not falsely treated as measured hardware evidence");
  }

  const auto measured_recall = restored.recall(
      "lateral error", StudioDomain::Game, 4, false,
      RecallPurpose::FailureLessons);
  check(!measured_recall.empty() &&
        measured_recall.front().benchmark_evidence == BenchmarkEvidenceKind::Measured,
    "Benchmark evidence classification survives save and reload");

  // Rebuild lexical data when records move, and read current trust metadata.
  {
    EnhancedEpisodicMemoryStore cache(1);
    AlgorithmLearningRecord entry;
    entry.id = "first";
    entry.algorithm_id = "aquamarine";
    entry.tick = 1;
    const auto matching = [&](const char* term, bool verified = false) {
      return cache.recall(term, StudioDomain::Game, 1, verified).size();
    };
    const auto fixture = dir / "term-cache.mtblearn";
    check(cache.record(entry) && matching("aquamarine") == 1 &&
        cache.save_to_file(fixture), "Populate search cache before replacement");
    entry.id = "second";
    entry.algorithm_id = "peridot";
    entry.tick = 2;
    check(cache.record(entry) && matching("peridot") == 1 && !matching("aquamarine"),
        "Eviction replaces cached terms at the same index");
    entry.verified = true;
    check(!matching("peridot", true) && cache.record(entry) && matching("peridot", true) == 1,
        "Metadata promotion is reflected in warm search");
    check(cache.load_from_file(fixture) && matching("aquamarine") == 1 && !matching("peridot"),
        "Load invalidates cached terms even with identical record counts");
    std::size_t changed = 0;
    check(cache.record_and_save({entry}, fixture, changed) && changed == 1 &&
        matching("peridot") == 1 && !matching("aquamarine"),
        "Successful batch commit refreshes search terms");
    entry.id = "third";
    entry.algorithm_id = "quartz";
    entry.tick = 3;
    check(!cache.record_and_save({entry}, fixture / "nested", changed) && !changed &&
        matching("peridot") == 1 && !matching("quartz"),
        "Failed batch leaves warmed search results intact");
  }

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
