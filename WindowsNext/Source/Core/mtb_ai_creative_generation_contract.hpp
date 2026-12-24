#pragma once
// MTBStudioX Pro — shared, studio-neutral creative generation contract.
// C++17, header-only. Describes and validates jobs/results; it does not invoke
// models, generate assets, write project files or bypass production validators.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::creative {

enum class Studio : std::uint8_t { Game, Asset3D, Animation, Movie, Simulation, Shared };
enum class OutputKind : std::uint8_t {
    Character, Animal, Stage, Environment, Mesh, Material, Texture,
    Rig, AnimationClip, Cinematic, Audio, Music, GameplaySystem
};
enum class GenerationMode : std::uint8_t { LocalNative, LocalAI, Hybrid };
enum class BackendKind : std::uint8_t { NativeAlgorithm, LocalModel, ExternalService };
enum class JobState : std::uint8_t { Draft, Ready, Running, Succeeded, Partial, Failed, Cancelled };
enum class ValidationKind : std::uint8_t {
    Schema, Geometry, Topology, Rig, Animation, Material, Audio,
    Performance, License, Provenance, ProjectCompatibility
};

struct ResourceBudget {
    std::uint64_t max_memory_bytes = 0;
    std::uint64_t max_output_bytes = 0;
    std::uint32_t max_seconds = 0;
    std::uint32_t max_variants = 1;
};

struct GenerationConstraint {
    std::string key;
    std::string value;
    bool mandatory = true;
};

struct GenerationBackend {
    BackendKind kind = BackendKind::NativeAlgorithm;
    std::string identifier;
    std::string version;
    std::string license;
    bool user_approved = false;
};

struct ValidationResult {
    ValidationKind kind = ValidationKind::Schema;
    bool passed = false;
    std::string validator;
    std::string evidence_hash;
    std::string details;
};

struct GeneratedArtifact {
    std::string artifact_id;
    OutputKind kind = OutputKind::Mesh;
    std::string relative_path;
    std::string content_hash;
    std::string source_revision;
    std::uint64_t byte_size = 0;
    std::uint32_t variant_index = 0;
};

struct GenerationJob {
    std::string job_id;
    std::string project_id;
    std::string source_revision;
    Studio studio = Studio::Shared;
    OutputKind output = OutputKind::Mesh;
    GenerationMode mode = GenerationMode::LocalNative;
    std::uint64_t deterministic_seed = 0;
    ResourceBudget budget;
    std::vector<GenerationConstraint> constraints;
    std::vector<GenerationBackend> backends;
    bool internet_permitted = false;
    bool external_data_upload_permitted = false;
};

struct GenerationResult {
    std::string job_id;
    std::string source_revision;
    JobState state = JobState::Draft;
    std::vector<GeneratedArtifact> artifacts;
    std::vector<ValidationResult> validations;
    std::string failure_summary;
};

struct GenerationReport {
    bool valid = false;
    bool production_eligible = false;
    std::size_t artifacts = 0;
    std::size_t passed_validators = 0;
    std::size_t failed_validators = 0;
    std::vector<std::string> blockers;
};

class GenerationContract {
    static constexpr std::size_t kMaxConstraints = 128;
    static constexpr std::size_t kMaxBackends = 16;
    static constexpr std::size_t kMaxArtifacts = 256;
    static constexpr std::size_t kMaxValidations = 512;

    static bool bounded(const std::string& s, std::size_t max, bool required = true) {
        return (!required || !s.empty()) && s.size() <= max;
    }
    static bool safe_path(const std::string& path) {
        if (path.empty() || path.size() > 512 || path.front() == '/' ||
            path.find('\\') != std::string::npos || path.find(':') != std::string::npos)
            return false;
        std::size_t start = 0;
        while (start < path.size()) {
            const auto end = path.find('/', start);
            const auto part = path.substr(start, end == std::string::npos
                ? std::string::npos : end - start);
            if (part.empty() || part == "." || part == "..") return false;
            start = end == std::string::npos ? path.size() : end + 1;
        }
        return true;
    }

public:
    static bool validate_job(const GenerationJob& job, std::vector<std::string>& errors) {
        errors.clear();
        if (!bounded(job.job_id, 128) || !bounded(job.project_id, 256) ||
            !bounded(job.source_revision, 128)) errors.push_back("Missing or oversized job identity.");
        if (static_cast<unsigned>(job.studio) > static_cast<unsigned>(Studio::Shared) ||
            static_cast<unsigned>(job.output) > static_cast<unsigned>(OutputKind::GameplaySystem) ||
            static_cast<unsigned>(job.mode) > static_cast<unsigned>(GenerationMode::Hybrid))
            errors.push_back("Unknown studio, output kind or generation mode.");
        if (job.budget.max_memory_bytes == 0 || job.budget.max_output_bytes == 0 ||
            job.budget.max_seconds == 0 || job.budget.max_variants == 0 ||
            job.budget.max_variants > 256) errors.push_back("Invalid or unbounded resource budget.");
        if (job.constraints.size() > kMaxConstraints || job.backends.empty() ||
            job.backends.size() > kMaxBackends) errors.push_back("Constraint/backend count outside limits.");
        for (const auto& c : job.constraints)
            if (!bounded(c.key, 128) || !bounded(c.value, 2048))
                errors.push_back("Invalid generation constraint.");
        bool native = false, local = false, external = false;
        for (const auto& b : job.backends) {
            if (!bounded(b.identifier, 256) || !bounded(b.version, 128, false) ||
                !bounded(b.license, 256, false)) errors.push_back("Invalid backend identity.");
            native |= b.kind == BackendKind::NativeAlgorithm;
            local |= b.kind == BackendKind::LocalModel;
            external |= b.kind == BackendKind::ExternalService;
            if (b.kind == BackendKind::ExternalService &&
                (!job.internet_permitted || !b.user_approved))
                errors.push_back("External backend requires internet permission and explicit backend approval.");
            if (b.kind == BackendKind::ExternalService && !job.external_data_upload_permitted)
                errors.push_back("External data upload is not permitted for this job.");
        }
        if (job.mode == GenerationMode::LocalNative && (!native || local || external))
            errors.push_back("LocalNative mode must use native algorithms only.");
        if (job.mode == GenerationMode::LocalAI && (!local || external))
            errors.push_back("LocalAI mode requires a local model and forbids external services.");
        if (job.mode == GenerationMode::Hybrid && (!native || !local))
            errors.push_back("Hybrid mode requires both native algorithms and a local AI model.");
        return errors.empty();
    }

    static GenerationReport validate_result(const GenerationJob& job,
                                             const GenerationResult& result) {
        GenerationReport report;
        report.artifacts = result.artifacts.size();
        if (result.job_id != job.job_id || result.source_revision != job.source_revision)
            report.blockers.push_back("Result job or source revision does not match the request.");
        if (result.artifacts.empty() || result.artifacts.size() > kMaxArtifacts)
            report.blockers.push_back("Artifact count is empty or exceeds the limit.");
        if (result.validations.size() > kMaxValidations)
            report.blockers.push_back("Validation record count exceeds the limit.");
        std::uint64_t total_bytes = 0;
        std::vector<std::string> paths, ids;
        for (const auto& a : result.artifacts) {
            if (!bounded(a.artifact_id, 128) || !safe_path(a.relative_path) ||
                !bounded(a.content_hash, 256) || a.source_revision != job.source_revision ||
                a.kind != job.output || a.variant_index >= job.budget.max_variants) {
                report.blockers.push_back("Artifact metadata, path, type, revision or variant is invalid.");
                continue;
            }
            if (std::find(paths.begin(), paths.end(), a.relative_path) != paths.end() ||
                std::find(ids.begin(), ids.end(), a.artifact_id) != ids.end())
                report.blockers.push_back("Duplicate artifact path or identity.");
            paths.push_back(a.relative_path);
            ids.push_back(a.artifact_id);
            if (a.byte_size > job.budget.max_output_bytes -
                std::min(total_bytes, job.budget.max_output_bytes))
                report.blockers.push_back("Aggregate artifact output exceeds the job budget.");
            else total_bytes += a.byte_size;
        }
        for (const auto& v : result.validations) {
            if (!bounded(v.validator, 256) || !bounded(v.evidence_hash, 256) ||
                !bounded(v.details, 2048, false)) {
                report.blockers.push_back("Malformed validation evidence.");
                continue;
            }
            if (v.passed) ++report.passed_validators;
            else ++report.failed_validators;
        }
        if (result.state != JobState::Succeeded)
            report.blockers.push_back("Generation did not finish in Succeeded state.");
        if (report.failed_validators != 0)
            report.blockers.push_back("One or more validators failed.");
        if (result.validations.empty())
            report.blockers.push_back("No validation evidence was supplied.");
        report.valid = report.blockers.empty();
        report.production_eligible = report.valid &&
            report.passed_validators == result.validations.size();
        return report;
    }
};

} // namespace mtb::ai::creative
