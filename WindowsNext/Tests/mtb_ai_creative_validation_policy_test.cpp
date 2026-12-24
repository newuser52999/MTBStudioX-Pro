#include "../Source/Core/mtb_ai_creative_validation_policy.hpp"

static mtb::ai::creative::ValidationResult pass(
    mtb::ai::creative::ValidationKind kind, const char* name) {
    return {kind, true, name, "sha256:evidence", "fixture passed"};
}

int main() {
    using namespace mtb::ai::creative;
    std::vector<ValidationResult> character{
        pass(ValidationKind::Schema, "schema"),
        pass(ValidationKind::Provenance, "provenance"),
        pass(ValidationKind::License, "license"),
        pass(ValidationKind::ProjectCompatibility, "project"),
        pass(ValidationKind::Geometry, "geometry"),
        pass(ValidationKind::Topology, "topology"),
        pass(ValidationKind::Rig, "rig"),
        pass(ValidationKind::Performance, "performance")
    };
    auto report = CreativeValidationPolicy::evaluate(OutputKind::Character, character);
    if (!report.complete || !report.missing.empty() || !report.errors.empty()) return 1;

    auto missing_rig = character;
    missing_rig.erase(missing_rig.begin() + 6);
    report = CreativeValidationPolicy::evaluate(OutputKind::Character, missing_rig);
    if (report.complete || report.missing.size() != 1 ||
        report.missing.front() != ValidationKind::Rig) return 2;

    auto failed = character;
    failed.back().passed = false;
    report = CreativeValidationPolicy::evaluate(OutputKind::Character, failed);
    if (report.complete || report.errors.empty()) return 3;

    auto no_hash = character;
    no_hash.front().evidence_hash.clear();
    report = CreativeValidationPolicy::evaluate(OutputKind::Character, no_hash);
    if (report.complete || report.errors.empty()) return 4;

    auto duplicate = character;
    duplicate.push_back(character.front());
    report = CreativeValidationPolicy::evaluate(OutputKind::Character, duplicate);
    if (report.complete || report.duplicate.size() != 1) return 5;

    const auto stage_required = CreativeValidationPolicy::required_for(OutputKind::Stage);
    bool stage_geometry = false, stage_rig = false;
    for (const auto kind : stage_required) {
        stage_geometry |= kind == ValidationKind::Geometry;
        stage_rig |= kind == ValidationKind::Rig;
    }
    if (!stage_geometry || stage_rig) return 6;

    const auto audio_required = CreativeValidationPolicy::required_for(OutputKind::Audio);
    bool audio = false, geometry = false;
    for (const auto kind : audio_required) {
        audio |= kind == ValidationKind::Audio;
        geometry |= kind == ValidationKind::Geometry;
    }
    if (!audio || geometry) return 7;

    std::vector<ValidationResult> stage{
        pass(ValidationKind::Schema, "schema"),
        pass(ValidationKind::Provenance, "provenance"),
        pass(ValidationKind::License, "license"),
        pass(ValidationKind::ProjectCompatibility, "project"),
        pass(ValidationKind::Geometry, "geometry"),
        pass(ValidationKind::Topology, "topology"),
        pass(ValidationKind::Performance, "performance")
    };
    if (!CreativeValidationPolicy::evaluate(OutputKind::Stage, stage).complete) return 8;
    return 0;
}
