#pragma once
// MTBStudioX Pro — Concrete studio validation adapters.
// C++20. Reuses existing character and stage validators; never mutates project data.
#include "character_skeleton.hpp"
#include "stage_config.hpp"
#include "intelligence/creative_repair_contract.hpp"
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::repair::studio {

struct AdapterDescriptor {
  CreativeDomain domain = CreativeDomain::AssetPipeline;
  std::string adapter_id;
  std::uint32_t version = 1;
  bool read_only = true;
};

[[nodiscard]] inline AdapterDescriptor character_adapter_descriptor() {
  return {CreativeDomain::CharacterCreature, "mtb.character-skeleton-validator", 1, true};
}

[[nodiscard]] inline AdapterDescriptor stage_adapter_descriptor() {
  return {CreativeDomain::StageEnvironment, "mtb.stage-config-validator", 1, true};
}

[[nodiscard]] inline std::vector<DiagnosticFinding> inspect_character_skeleton(
    const characters::Skeleton& skeleton,
    const std::string& artifact_id,
    const std::string& revision) {
  std::vector<DiagnosticFinding> findings;
  if (artifact_id.empty() || revision.empty()) return findings;
  if (!skeleton.valid()) {
    DiagnosticFinding finding;
    finding.finding_id = "character-skeleton:" + artifact_id + ":" + revision;
    finding.domain = CreativeDomain::CharacterCreature;
    finding.subsystem = "character-skeleton";
    finding.defect_code = "CHARACTER_SKELETON_INVALID";
    finding.summary = "Character skeleton failed the existing skeleton integrity validator.";
    finding.severity = Severity::Error;
    finding.evidence.push_back({EvidenceKind::StaticValidation,
        "adapter:mtb.character-skeleton-validator:v1",
        "Skeleton::valid() returned false; inspect bone names, hierarchy, transforms and scales."});
    findings.push_back(std::move(finding));
  }
  return findings;
}

[[nodiscard]] inline std::vector<DiagnosticFinding> inspect_stage_config(
    const stage::StageConfig& config,
    const std::string& artifact_id,
    const std::string& revision) {
  std::vector<DiagnosticFinding> findings;
  if (artifact_id.empty() || revision.empty()) return findings;
  if (!stage::valid_config(config)) {
    DiagnosticFinding finding;
    finding.finding_id = "stage-config:" + artifact_id + ":" + revision;
    finding.domain = CreativeDomain::StageEnvironment;
    finding.subsystem = "stage-configuration";
    finding.defect_code = "STAGE_CONFIG_INVALID";
    finding.summary = "Stage configuration failed the existing configuration validator.";
    finding.severity = Severity::Error;
    finding.evidence.push_back({EvidenceKind::StaticValidation,
        "adapter:mtb.stage-config-validator:v1",
        "valid_config() returned false; inspect camera values, layer paths, depth and transforms."});
    findings.push_back(std::move(finding));
  }
  return findings;
}

[[nodiscard]] inline bool adapter_descriptor_valid(const AdapterDescriptor& d) noexcept {
  return !d.adapter_id.empty() && d.version > 0 && d.read_only &&
      (d.domain == CreativeDomain::CharacterCreature ||
       d.domain == CreativeDomain::StageEnvironment);
}

} // namespace mtb::ai::repair::studio
