#pragma once
// MTBStudioX Pro — output-specific creative artifact validation policy.
// C++17, header-only. Requires concrete studio validators to supply evidence;
// this policy only checks that required validation categories are represented.
#include "mtb_ai_creative_generation_contract.hpp"
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace mtb::ai::creative {

struct ValidationPolicyReport {
    bool complete = false;
    std::vector<ValidationKind> missing;
    std::vector<ValidationKind> duplicate;
    std::vector<std::string> errors;
};

class CreativeValidationPolicy {
    static bool contains(const std::vector<ValidationKind>& kinds, ValidationKind kind) {
        return std::find(kinds.begin(), kinds.end(), kind) != kinds.end();
    }

public:
    static std::vector<ValidationKind> required_for(OutputKind output) {
        std::vector<ValidationKind> required{
            ValidationKind::Schema,
            ValidationKind::Provenance,
            ValidationKind::License,
            ValidationKind::ProjectCompatibility
        };
        switch (output) {
        case OutputKind::Character:
        case OutputKind::Animal:
            required.insert(required.end(), {ValidationKind::Geometry,
                ValidationKind::Topology, ValidationKind::Rig, ValidationKind::Performance});
            break;
        case OutputKind::Stage:
        case OutputKind::Environment:
            required.insert(required.end(), {ValidationKind::Geometry,
                ValidationKind::Topology, ValidationKind::Performance});
            break;
        case OutputKind::Mesh:
            required.insert(required.end(), {ValidationKind::Geometry,
                ValidationKind::Topology, ValidationKind::Performance});
            break;
        case OutputKind::Material:
        case OutputKind::Texture:
            required.insert(required.end(), {ValidationKind::Material, ValidationKind::Performance});
            break;
        case OutputKind::Rig:
            required.insert(required.end(), {ValidationKind::Rig, ValidationKind::Performance});
            break;
        case OutputKind::AnimationClip:
            required.insert(required.end(), {ValidationKind::Rig, ValidationKind::Animation,
                ValidationKind::Performance});
            break;
        case OutputKind::Cinematic:
            required.insert(required.end(), {ValidationKind::Animation, ValidationKind::Performance});
            break;
        case OutputKind::Audio:
        case OutputKind::Music:
            required.insert(required.end(), {ValidationKind::Audio, ValidationKind::Performance});
            break;
        case OutputKind::GameplaySystem:
            required.insert(required.end(), {ValidationKind::Performance});
            break;
        }
        return required;
    }

    static ValidationPolicyReport evaluate(OutputKind output,
                                           const std::vector<ValidationResult>& results) {
        ValidationPolicyReport report;
        const auto required = required_for(output);
        std::vector<ValidationKind> seen;
        for (const auto& result : results) {
            if (contains(seen, result.kind)) {
                if (!contains(report.duplicate, result.kind))
                    report.duplicate.push_back(result.kind);
            } else {
                seen.push_back(result.kind);
            }
            if (result.evidence_hash.empty() || result.validator.empty())
                report.errors.push_back("Validation evidence must identify a validator and evidence hash.");
            if (!result.passed)
                report.errors.push_back("A supplied validation category failed.");
        }
        for (const auto kind : required)
            if (!contains(seen, kind)) report.missing.push_back(kind);
        if (!report.missing.empty())
            report.errors.push_back("Required output-specific validation categories are missing.");
        if (!report.duplicate.empty())
            report.errors.push_back("Duplicate validation categories are ambiguous.");
        report.complete = report.errors.empty() && report.missing.empty();
        return report;
    }
};

} // namespace mtb::ai::creative
