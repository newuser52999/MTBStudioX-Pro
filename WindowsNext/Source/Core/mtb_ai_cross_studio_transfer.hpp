#pragma once
// MTBStudioX Pro — conservative cross-studio creative knowledge transfer.
// C++17, header-only. Produces ranked suggestions only; never copies assets,
// changes algorithms, or promotes transferred knowledge into production.
#include "mtb_ai_creative_knowledge_archive.hpp"
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace mtb::ai::creative {

struct TransferQuery {
    Studio target_studio = Studio::Shared;
    OutputKind target_output = OutputKind::Mesh;
    std::string task_fingerprint;
    std::size_t limit = 16;
    double minimum_score = 0.35;
    bool include_partial = true;
    bool include_failed_lessons = true;
};

struct TransferCandidate {
    CreativeKnowledgeRecord knowledge;
    double compatibility = 0.0;
    double quality_score = 0.0;
    double transfer_score = 0.0;
    bool exact_output_match = false;
    std::vector<std::string> caveats;
};

struct TransferReport {
    bool query_valid = false;
    std::size_t examined = 0;
    std::size_t candidates = 0;
    std::vector<std::string> warnings;
};

class CrossStudioTransferAdvisor {
    static double quality_score(const QualityVector& q) {
        return q.visual_quality * 0.25 + q.structural_quality * 0.25 +
            q.functional_quality * 0.25 + q.performance_score * 0.15 +
            q.resource_efficiency * 0.10;
    }
    static bool related_output(OutputKind source, OutputKind target) {
        if (source == target) return true;
        const auto family = [](OutputKind kind) {
            switch (kind) {
            case OutputKind::Character:
            case OutputKind::Animal: return 1;
            case OutputKind::Stage:
            case OutputKind::Environment: return 2;
            case OutputKind::Mesh:
            case OutputKind::Material:
            case OutputKind::Texture: return 3;
            case OutputKind::Rig:
            case OutputKind::AnimationClip: return 4;
            case OutputKind::Cinematic: return 5;
            case OutputKind::Audio:
            case OutputKind::Music: return 6;
            case OutputKind::GameplaySystem: return 7;
            }
            return 0;
        };
        return family(source) != 0 && family(source) == family(target);
    }
    static double studio_affinity(Studio source, Studio target) {
        if (source == target) return 0.0;
        if (source == Studio::Shared || target == Studio::Shared) return 0.55;
        if ((source == Studio::Asset3D && (target == Studio::Game ||
             target == Studio::Animation || target == Studio::Movie)) ||
            (target == Studio::Asset3D && (source == Studio::Game ||
             source == Studio::Animation || source == Studio::Movie))) return 0.90;
        if ((source == Studio::Animation && (target == Studio::Game ||
             target == Studio::Movie || target == Studio::Simulation)) ||
            (target == Studio::Animation && (source == Studio::Game ||
             source == Studio::Movie || source == Studio::Simulation))) return 0.85;
        if ((source == Studio::Game && target == Studio::Simulation) ||
            (source == Studio::Simulation && target == Studio::Game)) return 0.80;
        if ((source == Studio::Movie && target == Studio::Game) ||
            (source == Studio::Game && target == Studio::Movie)) return 0.75;
        return 0.35;
    }
    static double outcome_factor(ExperimentOutcome outcome) {
        switch (outcome) {
        case ExperimentOutcome::Succeeded: return 1.0;
        case ExperimentOutcome::Partial: return 0.55;
        case ExperimentOutcome::Failed: return 0.20;
        case ExperimentOutcome::Cancelled: return 0.0;
        }
        return 0.0;
    }

public:
    static TransferReport suggest(const CreativeKnowledgeArchive& archive,
                                  const TransferQuery& query,
                                  std::vector<TransferCandidate>& output) {
        output.clear();
        TransferReport report;
        if (static_cast<unsigned>(query.target_studio) > static_cast<unsigned>(Studio::Shared) ||
            static_cast<unsigned>(query.target_output) > static_cast<unsigned>(OutputKind::GameplaySystem) ||
            query.task_fingerprint.empty() || query.task_fingerprint.size() > 256 ||
            query.limit == 0 || query.limit > 256 || query.minimum_score < 0.0 ||
            query.minimum_score > 1.0) {
            report.warnings.push_back("Invalid transfer query or score threshold.");
            return report;
        }
        report.query_valid = true;
        for (const auto& record : archive.records()) {
            ++report.examined;
            if (record.studio == query.target_studio) continue;
            if (!related_output(record.output, query.target_output)) continue;
            if (record.outcome == ExperimentOutcome::Cancelled) continue;
            if (record.outcome == ExperimentOutcome::Partial && !query.include_partial) continue;
            if (record.outcome == ExperimentOutcome::Failed && !query.include_failed_lessons) continue;
            if (record.evidence_reference.empty() || record.source_revision.empty()) continue;

            const bool exact_task = record.task_fingerprint == query.task_fingerprint;
            const double task_factor = exact_task ? 1.0 : 0.70;
            const double output_factor = record.output == query.target_output ? 1.0 : 0.75;
            const double studio_factor = studio_affinity(record.studio, query.target_studio);
            const double outcome = outcome_factor(record.outcome);
            const double quality = quality_score(record.quality);
            TransferCandidate candidate;
            candidate.knowledge = record;
            candidate.compatibility = studio_factor * output_factor * task_factor;
            candidate.quality_score = quality;
            candidate.transfer_score = candidate.compatibility * (0.65 * quality + 0.35 * outcome);
            candidate.exact_output_match = record.output == query.target_output;
            if (!exact_task) candidate.caveats.push_back("Task fingerprint differs; validate assumptions before reuse.");
            if (!candidate.exact_output_match)
                candidate.caveats.push_back("Output type differs within a related family; adaptation is required.");
            if (record.outcome == ExperimentOutcome::Partial)
                candidate.caveats.push_back("Partial result: preserve known limitations.");
            if (record.outcome == ExperimentOutcome::Failed)
                candidate.caveats.push_back("Failed experiment: transfer the lesson only, not the failed implementation.");
            candidate.caveats.push_back("Cross-studio suggestion only; run target-studio validators and benchmarks.");
            if (candidate.transfer_score >= query.minimum_score)
                output.push_back(std::move(candidate));
        }
        std::stable_sort(output.begin(), output.end(), [](const auto& a, const auto& b) {
            if (a.transfer_score != b.transfer_score) return a.transfer_score > b.transfer_score;
            return a.knowledge.experiment_id < b.knowledge.experiment_id;
        });
        if (output.size() > query.limit) output.resize(query.limit);
        report.candidates = output.size();
        if (output.empty()) report.warnings.push_back("No compatible cross-studio evidence met the threshold.");
        report.warnings.push_back("Scores rank suggestions; they do not establish production compatibility.");
        return report;
    }
};

} // namespace mtb::ai::creative
