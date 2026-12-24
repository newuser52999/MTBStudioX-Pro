#pragma once
// Evidence-gated AAA readiness rubric shared by all MTBStudioX Pro engines.
// WindowsNext C++17. No universal "AAA score": release readiness requires
// target-specific evidence for every required gate in the selected profile.
#include <algorithm>
#include <cctype>
#include <sstream>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::v2::quality {

enum class EngineDomain : std::uint8_t {
    SharedCore, Video, Game, MusicAudio, FilmCinema, AnimeAnimation,
    Character, StageWorld, AssetPipeline, Rendering, Physics, Simulation,
    HybridAI, Export
};

enum class RequirementId : std::uint16_t {
    CrashRecovery, ProjectSaveReopen, ProvenanceAndLicensing,
    VideoFrameIntegrity, VideoAudioSync, VideoColorExport,
    GameFramePacing, GameInputNetwork, GameGameplayPhysics,
    AudioClippingNoise, AudioTimingLatency, AudioMixSpatial,
    FilmColorPipeline, FilmTimelineCompositing, FilmRenderDelivery,
    AnimeMotionContinuity, AnimeFacialLipSync,
    CharacterTopologySkinning, CharacterDeformationRig,
    StageNavigationCollision, StageStreamingBudget, StageLightingVisual,
    AssetImportRoundTrip, AssetLodMaterialConsistency,
    RenderImageStability, RenderHdrUpscalingFallback,
    PhysicsDeterminismStability, SimulationRepeatability,
    AiKnowledgeProvenance, AiEvaluationLearningSafety, AiSandboxRollback,
    ExportPackageReopen, ExportPlatformCompatibility
};

enum class EvidencePolicy : std::uint8_t {
    AutomatedOrMeasured, AutomatedAndVisualReview, AutomatedAndAudioReview,
    AutomatedAndVisualAudioReview, ProvenanceAudit
};

enum class EvidenceKind : std::uint8_t {
    AutomatedTest, MeasuredBenchmark, Reproduction,
    VisualReview, AudioReview, ProvenanceAudit, StaticAnalysis
};

enum class GateOutcome : std::uint8_t { Pass, Fail, Inconclusive };

enum class Readiness : std::uint8_t {
    ReadyForRelease, NotReady, Incomplete, InvalidProfile, InvalidEvidence
};

struct RequirementSpec {
    RequirementId id;
    EngineDomain domain;
    const char* key;
    const char* acceptance;
    EvidencePolicy evidence_policy;
    bool critical;
};

inline constexpr RequirementSpec kRequirements[] = {
    {RequirementId::CrashRecovery, EngineDomain::SharedCore, "core.crash_recovery",
     "No known crash/data-loss defect in release smoke, recovery and soak tests.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::ProjectSaveReopen, EngineDomain::SharedCore, "core.save_reopen",
     "Projects save, close, reopen and round-trip without lost or silently altered data.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::ProvenanceAndLicensing, EngineDomain::SharedCore, "core.provenance_licensing",
     "Every shipped dependency, algorithm, asset and model has verified origin and compatible licence.", EvidencePolicy::ProvenanceAudit, true},

    {RequirementId::VideoFrameIntegrity, EngineDomain::Video, "video.frame_integrity",
     "Decode/render/export tests show no unexplained dropped, duplicated or corrupt frames.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::VideoAudioSync, EngineDomain::Video, "video.audio_sync",
     "Audio/video timestamps, frame cadence and sync error meet the selected delivery profile.", EvidencePolicy::AutomatedAndVisualAudioReview, true},
    {RequirementId::VideoColorExport, EngineDomain::Video, "video.color_export",
     "Color-managed preview and exported media match the declared transfer, gamut, bit depth and codec profile.", EvidencePolicy::AutomatedAndVisualReview, true},

    {RequirementId::GameFramePacing, EngineDomain::Game, "game.frame_pacing",
     "Target-hardware p50/p95/p99 frame time, memory and load-time budgets are met.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::GameInputNetwork, EngineDomain::Game, "game.input_network",
     "Input latency, replication, rollback/prediction and desync recovery meet the selected game/network profile.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::GameGameplayPhysics, EngineDomain::Game, "game.gameplay_physics",
     "Gameplay, collision, save/load and physics regression suites pass on supported player configurations.", EvidencePolicy::AutomatedOrMeasured, true},

    {RequirementId::AudioClippingNoise, EngineDomain::MusicAudio, "audio.clipping_noise",
     "Render and playback analysis meets peak, clipping, noise-floor and distortion limits.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::AudioTimingLatency, EngineDomain::MusicAudio, "audio.timing_latency",
     "Sample accuracy, synchronization, underrun rate and interactive latency meet the target profile.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::AudioMixSpatial, EngineDomain::MusicAudio, "audio.mix_spatial",
     "Mix translation, channel routing, spatialisation and listening review meet the delivery profile.", EvidencePolicy::AutomatedAndAudioReview, true},

    {RequirementId::FilmColorPipeline, EngineDomain::FilmCinema, "film.color_pipeline",
     "Scene-linear/compositing and display transforms are colour-managed and round-trip validated.", EvidencePolicy::AutomatedAndVisualReview, true},
    {RequirementId::FilmTimelineCompositing, EngineDomain::FilmCinema, "film.timeline_compositing",
     "Multi-track edits, transitions, masks, effects and compositing render deterministically within tolerance.", EvidencePolicy::AutomatedAndVisualReview, true},
    {RequirementId::FilmRenderDelivery, EngineDomain::FilmCinema, "film.render_delivery",
     "Final renders meet declared resolution, frame rate, audio, bit-depth and delivery-format requirements.", EvidencePolicy::AutomatedOrMeasured, true},

    {RequirementId::AnimeMotionContinuity, EngineDomain::AnimeAnimation, "anime.motion_continuity",
     "Rig, deformation, retargeting, timing and motion continuity pass sequence QA and visual review.", EvidencePolicy::AutomatedAndVisualReview, true},
    {RequirementId::AnimeFacialLipSync, EngineDomain::AnimeAnimation, "anime.facial_lip_sync",
     "Facial poses, expressions, mouth shapes and dialogue timing pass automated sync and artist review.", EvidencePolicy::AutomatedAndVisualAudioReview, true},

    {RequirementId::CharacterTopologySkinning, EngineDomain::Character, "character.topology_skinning",
     "Mesh topology, normals, UVs, material slots, skin weights and LODs validate for the target pipeline.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::CharacterDeformationRig, EngineDomain::Character, "character.deformation_rig",
     "Skeleton hierarchy, joint limits, deformation, IK, retargeting and sampled poses pass rig QA.", EvidencePolicy::AutomatedAndVisualReview, true},

    {RequirementId::StageNavigationCollision, EngineDomain::StageWorld, "stage.navigation_collision",
     "Stage geometry, collision, navigation, spawn/accessibility and world bounds validate.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::StageStreamingBudget, EngineDomain::StageWorld, "stage.streaming_budget",
     "World partitioning, asset streaming, memory residency and LOD transitions meet target budgets.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::StageLightingVisual, EngineDomain::StageWorld, "stage.lighting_visual",
     "Lighting, shadows, materials, atmosphere and visual composition pass image comparison and artist review.", EvidencePolicy::AutomatedAndVisualReview, true},

    {RequirementId::AssetImportRoundTrip, EngineDomain::AssetPipeline, "asset.import_roundtrip",
     "Supported source assets import, validate, save and export/reopen without silent loss.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::AssetLodMaterialConsistency, EngineDomain::AssetPipeline, "asset.lod_material_consistency",
     "LOD, texture, material, rig and dependency references remain valid across target platforms.", EvidencePolicy::AutomatedOrMeasured, true},

    {RequirementId::RenderImageStability, EngineDomain::Rendering, "render.image_stability",
     "Raster, ray/hybrid/path-traced outputs meet defined image-difference, temporal-stability and artifact limits.", EvidencePolicy::AutomatedAndVisualReview, true},
    {RequirementId::RenderHdrUpscalingFallback, EngineDomain::Rendering, "render.hdr_upscaling_fallback",
     "HDR/SDR colour, upscaling, frame pacing, quality modes and mandatory CPU/compatible GPU fallbacks are validated.", EvidencePolicy::AutomatedOrMeasured, true},

    {RequirementId::PhysicsDeterminismStability, EngineDomain::Physics, "physics.determinism_stability",
     "Collision, constraints, CCD, solver stability, fixed-step and replay determinism meet declared tolerances.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::SimulationRepeatability, EngineDomain::Simulation, "simulation.repeatability",
     "Simulation runs are reproducible within declared numeric tolerances and resource budgets.", EvidencePolicy::AutomatedOrMeasured, true},

    {RequirementId::AiKnowledgeProvenance, EngineDomain::HybridAI, "ai.knowledge_provenance",
     "Retrieved algorithms and learned findings retain source, licence, revision, evidence and limitations.", EvidencePolicy::ProvenanceAudit, true},
    {RequirementId::AiEvaluationLearningSafety, EngineDomain::HybridAI, "ai.evaluation_learning_safety",
     "New algorithms are benchmarked against baselines; failures remain lessons and unverified claims never become proven knowledge.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::AiSandboxRollback, EngineDomain::HybridAI, "ai.sandbox_rollback",
     "Tool/model experiments are permission-gated, isolated, resource-bounded, auditable and rollback-capable.", EvidencePolicy::AutomatedOrMeasured, true},

    {RequirementId::ExportPackageReopen, EngineDomain::Export, "export.package_reopen",
     "Packaged projects and games install, launch, save and reopen from a clean environment.", EvidencePolicy::AutomatedOrMeasured, true},
    {RequirementId::ExportPlatformCompatibility, EngineDomain::Export, "export.platform_compatibility",
     "Platform-specific build, API, controller, entitlement, dependency and performance checks pass for each declared target.", EvidencePolicy::AutomatedOrMeasured, true}
};

struct AaaProfile {
    std::string profile_id;
    std::string target_id;       // e.g. AMD 890M/32 GB UMA/Windows DX12
    std::string build_revision;  // exact source/build revision under evaluation
    std::vector<EngineDomain> required_domains;
};

struct EvidenceRecord {
    EvidenceKind kind = EvidenceKind::AutomatedTest;
    std::string reference;
    std::string target_id;
    std::string build_revision;
};

struct GateAssessment {
    RequirementId requirement = RequirementId::CrashRecovery;
    GateOutcome outcome = GateOutcome::Inconclusive;
    std::vector<EvidenceRecord> evidence;
    std::string notes;
};

struct RequirementResult {
    RequirementId requirement = RequirementId::CrashRecovery;
    EngineDomain domain = EngineDomain::SharedCore;
    GateOutcome outcome = GateOutcome::Inconclusive;
    bool evidence_sufficient = false;
    std::string detail;
};

struct AaaReadinessReport {
    Readiness readiness = Readiness::InvalidProfile;
    std::size_t required_gates = 0;
    std::size_t passed_gates = 0;
    std::size_t failed_gates = 0;
    std::size_t incomplete_gates = 0;
    std::size_t invalid_evidence_gates = 0;
    std::vector<RequirementResult> results;
};

inline const RequirementSpec* find_requirement(RequirementId id) noexcept {
    for (const auto& spec : kRequirements)
        if (spec.id == id) return &spec;
    return nullptr;
}

inline std::string lower_ascii(std::string value) {
    for (auto& ch : value)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return value;
}

inline bool is_aaa_review_request(const std::string& prompt) {
    const auto text = lower_ascii(prompt);
    return text.find("aaa") != std::string::npos ||
           text.find("production readiness") != std::string::npos ||
           text.find("quality audit") != std::string::npos ||
           text.find("engine audit") != std::string::npos ||
           text.find("release readiness") != std::string::npos;
}

inline bool requests_all_engines(const std::string& prompt) {
    const auto text = lower_ascii(prompt);
    return text.find("all engines") != std::string::npos ||
           text.find("all studios") != std::string::npos ||
           text.find("whole product") != std::string::npos ||
           text.find("entire product") != std::string::npos;
}

inline EngineDomain domain_from_task_string(const std::string& task) {
    const auto text = lower_ascii(task);
    if (text.find("anime") != std::string::npos) return EngineDomain::AnimeAnimation;
    if (text.find("character") != std::string::npos || text.find("rig") != std::string::npos)
        return EngineDomain::Character;
    if (text.find("stage") != std::string::npos || text.find("world") != std::string::npos ||
        text.find("terrain") != std::string::npos) return EngineDomain::StageWorld;
    if (text.find("audio") != std::string::npos || text.find("music") != std::string::npos)
        return EngineDomain::MusicAudio;
    if (text.find("film") != std::string::npos || text.find("cinema") != std::string::npos ||
        text.find("movie") != std::string::npos) return EngineDomain::FilmCinema;
    if (text.find("video") != std::string::npos) return EngineDomain::Video;
    if (text.find("render") != std::string::npos || text.find("graphics") != std::string::npos)
        return EngineDomain::Rendering;
    if (text.find("physics") != std::string::npos) return EngineDomain::Physics;
    if (text.find("simulation") != std::string::npos) return EngineDomain::Simulation;
    if (text.find("asset") != std::string::npos || text.find("3d") != std::string::npos)
        return EngineDomain::AssetPipeline;
    if (text.find("ai") != std::string::npos || text.find("hybrid") != std::string::npos)
        return EngineDomain::HybridAI;
    if (text.find("export") != std::string::npos || text.find("package") != std::string::npos)
        return EngineDomain::Export;
    if (text.find("game") != std::string::npos || text.find("fps") != std::string::npos ||
        text.find("racing") != std::string::npos || text.find("horror") != std::string::npos)
        return EngineDomain::Game;
    if (text.find("animation") != std::string::npos) return EngineDomain::AnimeAnimation;
    return EngineDomain::SharedCore;
}

// Prompt context is generated from the same acceptance criteria used by the
// machine evaluator. The model is instructed to report evidence gaps rather
// than invent a readiness score or infer quality from implementation claims.
inline std::string build_aaa_review_context(const std::string& task_domain,
                                           const std::string& prompt) {
    if (!is_aaa_review_request(prompt)) return {};
    const bool all = requests_all_engines(prompt);
    const auto selected = domain_from_task_string(task_domain);
    std::ostringstream out;
    out << "AAA REVIEW MODE: Do not claim AAA readiness without target/build-specific evidence. "
        << "Separate implemented, compiled, test-passed, runtime-verified, human-reviewed and release-packaged states. "
        << "Missing or inconclusive mandatory gates mean NOT VERIFIED. SharedCore gates always apply. "
        << "Verify artifact references against actual records; model-generated identifiers or claims are not evidence. ";
    for (const auto& spec : kRequirements) {
        if (spec.domain != EngineDomain::SharedCore && !all && spec.domain != selected) continue;
        out << spec.key << " — " << spec.acceptance << " Evidence policy: ";
        switch (spec.evidence_policy) {
        case EvidencePolicy::AutomatedOrMeasured:
            out << "automated test or measured benchmark/reproduction.";
            break;
        case EvidencePolicy::AutomatedAndVisualReview:
            out << "automated test plus human visual review.";
            break;
        case EvidencePolicy::AutomatedAndAudioReview:
            out << "automated test plus human listening review.";
            break;
        case EvidencePolicy::AutomatedAndVisualAudioReview:
            out << "automated test plus human visual and audio review.";
            break;
        case EvidencePolicy::ProvenanceAudit:
            out << "verified source/licence provenance audit.";
            break;
        }
        out << " ";
    }
    return out.str();
}

inline bool has_kind(const std::vector<EvidenceRecord>& evidence,
                     EvidenceKind kind) noexcept {
    for (const auto& item : evidence)
        if (item.kind == kind) return true;
    return false;
}

// Reject empty and ASCII-whitespace-only identifiers. This validates shape,
// not the authenticity of the referenced artifact (which the caller must verify).
inline bool has_nonblank_identity(const std::string& value) noexcept {
    return value.find_first_not_of(" \t\r\n\f\v") != std::string::npos;
}

inline bool valid_evidence_identity(const std::vector<EvidenceRecord>& evidence,
                                    const AaaProfile& profile) noexcept {
    if (evidence.empty()) return false;
    for (const auto& item : evidence) {
        if (!has_nonblank_identity(item.reference) || item.target_id != profile.target_id ||
            item.build_revision != profile.build_revision ||
            static_cast<unsigned>(item.kind) >
                static_cast<unsigned>(EvidenceKind::StaticAnalysis))
            return false;
    }
    return true;
}

inline bool satisfies_evidence_policy(const RequirementSpec& spec,
                                      const std::vector<EvidenceRecord>& evidence) noexcept {
    switch (spec.evidence_policy) {
    case EvidencePolicy::AutomatedOrMeasured:
        return has_kind(evidence, EvidenceKind::AutomatedTest) ||
               has_kind(evidence, EvidenceKind::MeasuredBenchmark) ||
               has_kind(evidence, EvidenceKind::Reproduction);
    case EvidencePolicy::AutomatedAndVisualReview:
        return has_kind(evidence, EvidenceKind::AutomatedTest) &&
               has_kind(evidence, EvidenceKind::VisualReview);
    case EvidencePolicy::AutomatedAndAudioReview:
        return has_kind(evidence, EvidenceKind::AutomatedTest) &&
               has_kind(evidence, EvidenceKind::AudioReview);
    case EvidencePolicy::AutomatedAndVisualAudioReview:
        return has_kind(evidence, EvidenceKind::AutomatedTest) &&
               has_kind(evidence, EvidenceKind::VisualReview) &&
               has_kind(evidence, EvidenceKind::AudioReview);
    case EvidencePolicy::ProvenanceAudit:
        return has_kind(evidence, EvidenceKind::ProvenanceAudit);
    }
    return false;
}

inline AaaReadinessReport evaluate_aaa_readiness(
    const AaaProfile& profile,
    const std::vector<GateAssessment>& assessments) {
    AaaReadinessReport report;
    if (!has_nonblank_identity(profile.profile_id) || !has_nonblank_identity(profile.target_id) ||
        !has_nonblank_identity(profile.build_revision) || profile.required_domains.empty()) {
        report.readiness = Readiness::InvalidProfile;
        return report;
    }

    std::vector<EngineDomain> domains = profile.required_domains;
    if (std::find(domains.begin(), domains.end(), EngineDomain::SharedCore) == domains.end())
        domains.push_back(EngineDomain::SharedCore);
    for (const auto domain : domains) {
        if (static_cast<unsigned>(domain) > static_cast<unsigned>(EngineDomain::Export)) {
            report.readiness = Readiness::InvalidProfile;
            return report;
        }
    }
    std::sort(domains.begin(), domains.end(),
        [](EngineDomain a, EngineDomain b) { return static_cast<unsigned>(a) < static_cast<unsigned>(b); });
    domains.erase(std::unique(domains.begin(), domains.end()), domains.end());

    std::vector<RequirementId> seen;
    bool any_failure = false;
    bool any_incomplete = false;
    bool any_invalid = false;
    // Reject unknown, out-of-profile and duplicate assessments rather than
    // silently ignoring malformed evidence supplied by an AI/provider.
    for (const auto& assessment : assessments) {
        const auto* spec = find_requirement(assessment.requirement);
        if (spec == nullptr ||
            static_cast<unsigned>(assessment.outcome) >
                static_cast<unsigned>(GateOutcome::Inconclusive) ||
            std::find(domains.begin(), domains.end(), spec->domain) == domains.end() ||
            std::find(seen.begin(), seen.end(), assessment.requirement) != seen.end()) {
            any_invalid = true;
            continue;
        }
        seen.push_back(assessment.requirement);
    }
    for (const auto& spec : kRequirements) {
        if (std::find(domains.begin(), domains.end(), spec.domain) == domains.end()) continue;
        ++report.required_gates;
        const GateAssessment* found = nullptr;
        for (const auto& assessment : assessments) {
            if (assessment.requirement != spec.id) continue;
            if (found != nullptr) {
                any_invalid = true;
                break;
            }
            found = &assessment;
        }
        if (found == nullptr) {
            ++report.incomplete_gates;
            any_incomplete = true;
            report.results.push_back({spec.id, spec.domain, GateOutcome::Inconclusive,
                false, "Required AAA gate has no assessment."});
            continue;
        }
        if (!valid_evidence_identity(found->evidence, profile)) {
            ++report.invalid_evidence_gates;
            any_invalid = true;
            report.results.push_back({spec.id, spec.domain, found->outcome,
                false, "Evidence is missing or belongs to a different target/build revision."});
            continue;
        }
        if (found->outcome == GateOutcome::Fail) {
            ++report.failed_gates;
            any_failure = true;
            report.results.push_back({spec.id, spec.domain, found->outcome,
                satisfies_evidence_policy(spec, found->evidence),
                "Required AAA acceptance criterion failed: " + std::string(spec.acceptance)});
            continue;
        }
        if (found->outcome == GateOutcome::Inconclusive ||
            !satisfies_evidence_policy(spec, found->evidence)) {
            ++report.incomplete_gates;
            any_incomplete = true;
            report.results.push_back({spec.id, spec.domain, GateOutcome::Inconclusive,
                false, "Insufficient evidence for required AAA acceptance criterion."});
            continue;
        }
        ++report.passed_gates;
        report.results.push_back({spec.id, spec.domain, GateOutcome::Pass, true,
            "Required AAA acceptance criterion has matching evidence."});
    }

    if (any_invalid) report.readiness = Readiness::InvalidEvidence;
    else if (any_failure) report.readiness = Readiness::NotReady;
    else if (any_incomplete || report.passed_gates != report.required_gates)
        report.readiness = Readiness::Incomplete;
    else report.readiness = Readiness::ReadyForRelease;
    return report;
}

} // namespace mtb::ai::v2::quality
