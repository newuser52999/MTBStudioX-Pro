#pragma once
// Evidence-gated AAA readiness rubric shared by all MTBStudioX Pro engines.
// WindowsNext C++17. No universal "AAA score": release readiness requires
// target-specific evidence for every required gate in the selected profile.
#include <algorithm>
#include <functional>
#include <sstream>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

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
    // Extra records with unknown or unselected IDs are not required gates.
    std::size_t rejected_assessments = 0;
};

inline const RequirementSpec* find_requirement(RequirementId id) noexcept {
    for (const auto& spec : kRequirements)
        if (spec.id == id) return &spec;
    return nullptr;
}

// Normalize ASCII tokens with space boundaries. In particular, "detail"
// is not AI, "right" is not rig, and an embedded identifier is not AAA.
inline std::string review_tokens(const std::string& value) {
    std::string out(" ");
    for (const auto raw : value) {
        const auto ch = static_cast<unsigned char>(raw);
        if (ch >= 'A' && ch <= 'Z') out.push_back(static_cast<char>(ch - 'A' + 'a'));
        else if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))
            out.push_back(static_cast<char>(ch));
        else if (out.back() != ' ') out.push_back(' ');
    }
    if (out.back() != ' ') out.push_back(' ');
    return out;
}

inline bool review_has(const std::string& tokens, const char* phrase) {
    return tokens.find(std::string(" ") + phrase + " ") != std::string::npos;
}

inline bool is_aaa_review_request(const std::string& prompt) {
    const auto text = review_tokens(prompt);
    return review_has(text, "aaa") || review_has(text, "production readiness") ||
           review_has(text, "quality audit") || review_has(text, "engine audit") ||
           review_has(text, "release readiness") || review_has(text, "release ready") ||
           review_has(text, "ready for release") || review_has(text, "production ready") ||
           review_has(text, "ready for production");
}

inline bool requests_all_engines(const std::string& prompt) {
    const auto text = review_tokens(prompt);
    return review_has(text, "all engines") || review_has(text, "all studios") ||
           review_has(text, "whole product") || review_has(text, "entire product") ||
           review_has(text, "full product") || review_has(text, "whole build") ||
           review_has(text, "entire build") || review_has(text, "all domains") ||
           review_has(text, "all 14 domains");
}

inline std::vector<EngineDomain> domains_from_review_text(const std::string& value) {
    const auto text = review_tokens(value);
    const auto has = [&](const char* phrase) { return review_has(text, phrase); };
    std::vector<EngineDomain> domains;
    if (has("anime") || has("animation") || has("animations") || has("animeanimation")) domains.push_back(EngineDomain::AnimeAnimation);
    if (has("character") || has("characters") || has("rig") || has("rigging"))
        domains.push_back(EngineDomain::Character);
    if (has("stage") || has("world") || has("terrain") || has("stageworld")) domains.push_back(EngineDomain::StageWorld);
    if (has("audio") || has("music") || has("musicaudio")) domains.push_back(EngineDomain::MusicAudio);
    if (has("film") || has("cinema") || has("movie") || has("filmcinema")) domains.push_back(EngineDomain::FilmCinema);
    if (has("video")) domains.push_back(EngineDomain::Video);
    if (has("render") || has("rendering") || has("graphics") || has("mtb lsr") || has("mtblsr")) domains.push_back(EngineDomain::Rendering);
    if (has("physics") || has("mtbx")) domains.push_back(EngineDomain::Physics);
    if (has("simulation") || has("sim make")) domains.push_back(EngineDomain::Simulation);
    if (has("asset") || has("assets") || has("3d") || has("assetpipeline")) domains.push_back(EngineDomain::AssetPipeline);
    if (has("ai") || has("hybrid") || has("intelligence") || has("hybridai")) domains.push_back(EngineDomain::HybridAI);
    if (has("export") || has("package") || has("packaging")) domains.push_back(EngineDomain::Export);
    if (has("game") || has("games") || has("fps") || has("racing") || has("horror") ||
        has("platformer") || has("fighting") || has("metroidvania"))
        domains.push_back(EngineDomain::Game);
    return domains;
}

// Preserve the single-domain helper for callers using a specific routing label.
inline EngineDomain domain_from_task_string(const std::string& task) {
    const auto domains = domains_from_review_text(task);
    return domains.empty() ? EngineDomain::SharedCore : domains.front();
}

// Prompt context is generated from the same acceptance criteria used by the
// machine evaluator. The model is instructed to report evidence gaps rather
// than invent a readiness score or infer quality from implementation claims.
inline std::string build_aaa_review_context(const std::string& task_domain,
                                           const std::string& prompt) {
    if (!is_aaa_review_request(prompt)) return {};
    const bool all = requests_all_engines(prompt) || requests_all_engines(task_domain) ||
                     review_tokens(task_domain) == " all ";
    auto selected = domains_from_review_text(task_domain);
    // Explicit engine routing wins; shared/default/unrecognized routing uses
    // the actual user request. Multiple requested domains are not collapsed.
    if (selected.empty()) selected = domains_from_review_text(prompt);
    std::ostringstream out;
    out << "AAA REVIEW MODE: Do not claim AAA readiness without target/build-specific evidence. "
        << "Separate implemented, compiled, test-passed, runtime-verified, human-reviewed and release-packaged states. "
        << "Missing or inconclusive mandatory gates mean NOT VERIFIED. SharedCore gates always apply. "
        << "Verify artifact references against actual records; model-generated identifiers or claims are not evidence. "
        << "Without a trusted artifact verifier, report the gate as unverified, even if IDs and evidence types match. "
        << "Require independently resolved profile ID, full domain scope, target, revision, gate, outcome and complete evidence set; never reuse another gate, scope or build as proof. A signed build attestation proves origin, not measured performance or artistic quality. Apply the registered acceptance criterion and evidence policy without substituting weaker criteria. Report missing evidence instead of truncating an oversized evidence set. ";
    if (!all && selected.empty())
        out << "Review scope is unspecified; ask which engine/profile is being evaluated "
            << "before making a domain or product readiness claim. ";
    for (const auto& spec : kRequirements) {
        if (spec.domain != EngineDomain::SharedCore && !all &&
            std::find(selected.begin(), selected.end(), spec.domain) == selected.end()) continue;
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

inline bool valid_profile_identity(const AaaProfile& profile) noexcept {
    return has_nonblank_identity(profile.profile_id) &&
           has_nonblank_identity(profile.target_id) &&
           has_nonblank_identity(profile.build_revision);
}

inline constexpr std::size_t kMaxGateEvidenceRecords = 256;

inline bool valid_evidence_identity(const std::vector<EvidenceRecord>& evidence,
                                    const AaaProfile& profile) noexcept {
    if (evidence.empty() || evidence.size() > kMaxGateEvidenceRecords) return false;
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

// The trusted application/CI boundary supplies this verifier, never a model or
// a user-provided assessment. It must independently resolve every reference,
// bind it to this profile, gate and claimed outcome, and verify the actual
// artifact/review and acceptance criteria. A digest or nonempty ID alone is
// not proof. This interface does not itself implement artifact authentication.
using EvidenceVerifier = std::function<bool(const AaaProfile&,
                                            const RequirementSpec&,
                                            const GateAssessment&)>;

// Adapter for the application-owned artifact/review authority. The resolver
// must independently authenticate artifacts and evaluate the full criterion,
// and must return the authoritative gate snapshot, not echo a model claim.
// This adapter binds that snapshot to the submitted assessment; it does not
// implement cryptographic authentication or confer trust on a learning ledger.
// Canonical semantic scope: order and repeated domains are immaterial,
// SharedCore is implicit, and invalid or empty scopes fail closed.
inline std::uint32_t aaa_domain_mask(const std::vector<EngineDomain>& domains) noexcept {
    static_assert(static_cast<unsigned>(EngineDomain::Export) < 32, "AAA domain mask width");
    if (domains.empty()) return 0;
    std::uint32_t mask = std::uint32_t{1} << static_cast<unsigned>(EngineDomain::SharedCore);
    for (const auto domain : domains) {
        const auto index = static_cast<unsigned>(domain);
        if (index > static_cast<unsigned>(EngineDomain::Export)) return 0;
        mask |= std::uint32_t{1} << index;
    }
    return mask;
}

struct ResolvedGateAssessment {
    std::string profile_id;
    std::string target_id;
    std::string build_revision;
    GateAssessment assessment;
    // Independently resolved full profile scope, never copied from the claim.
    std::vector<EngineDomain> required_domains;
};

using GateAssessmentResolver = std::function<bool(const AaaProfile&,
    const RequirementSpec&, ResolvedGateAssessment&)>;

// Direct adapter callers must use the same registered criterion as the evaluator.
inline bool matches_registered_requirement(const RequirementSpec& spec) noexcept {
    const auto* canonical = find_requirement(spec.id);
    return canonical && spec.key && spec.acceptance &&
           spec.domain == canonical->domain &&
           spec.evidence_policy == canonical->evidence_policy &&
           spec.critical == canonical->critical &&
           std::string_view(spec.key) == canonical->key &&
           std::string_view(spec.acceptance) == canonical->acceptance;
}

inline EvidenceVerifier make_bound_evidence_verifier(GateAssessmentResolver resolver) {
    if (!resolver) return {};
    return [resolve = std::move(resolver)](const AaaProfile& profile,
        const RequirementSpec& spec, const GateAssessment& claim) {
        // Bound the comparison of evidence sets, independent of input order.
        const auto scope = aaa_domain_mask(profile.required_domains);
        const auto domain = static_cast<unsigned>(spec.domain);
        if (!valid_profile_identity(profile) || !scope ||
            domain > static_cast<unsigned>(EngineDomain::Export) ||
            !(scope & (std::uint32_t{1} << domain)) ||
            !matches_registered_requirement(spec) ||
            claim.requirement != spec.id ||
            (claim.outcome != GateOutcome::Pass && claim.outcome != GateOutcome::Fail) ||
            !valid_evidence_identity(claim.evidence, profile) ||
            (claim.outcome == GateOutcome::Pass &&
             !satisfies_evidence_policy(spec, claim.evidence))) return false;
        ResolvedGateAssessment authoritative;
        try {
            if (!resolve(profile, *find_requirement(spec.id), authoritative)) return false;
        } catch (...) {
            return false;
        }
        if (authoritative.profile_id != profile.profile_id ||
            authoritative.target_id != profile.target_id ||
            authoritative.build_revision != profile.build_revision ||
            aaa_domain_mask(authoritative.required_domains) != scope) return false;
        const auto& actual = authoritative.assessment;
        if (actual.requirement != spec.id || actual.outcome != claim.outcome ||
            actual.evidence.size() != claim.evidence.size() ||
            !valid_evidence_identity(actual.evidence, profile)) return false;
        return std::is_permutation(claim.evidence.begin(), claim.evidence.end(),
            actual.evidence.begin(), actual.evidence.end(),
            [](const EvidenceRecord& a, const EvidenceRecord& b) {
                return a.kind == b.kind && a.reference == b.reference &&
                       a.target_id == b.target_id && a.build_revision == b.build_revision;
            });
    };
}

inline AaaReadinessReport evaluate_aaa_readiness(
    const AaaProfile& profile,
    const std::vector<GateAssessment>& assessments,
    const EvidenceVerifier& verifier = {}) {
    AaaReadinessReport report;
    if (!valid_profile_identity(profile) || profile.required_domains.empty()) {
        report.readiness = Readiness::InvalidProfile;
        return report;
    }

    const auto scope = aaa_domain_mask(profile.required_domains);
    if (!scope) return report;
    const auto selected = [scope](EngineDomain domain) {
        return (scope & (std::uint32_t{1} << static_cast<unsigned>(domain))) != 0;
    };

    bool any_failure = false;
    bool any_incomplete = false;
    bool any_invalid = false;
    // Extra records are rejected separately from the required-gate accounting.
    for (const auto& assessment : assessments) {
        const auto* spec = find_requirement(assessment.requirement);
        if (spec == nullptr ||
            !selected(spec->domain)) {
            ++report.rejected_assessments;
            any_invalid = true;
        }
    }
    for (const auto& spec : kRequirements) {
        if (!selected(spec.domain)) continue;
        ++report.required_gates;
        const GateAssessment* found = nullptr;
        bool duplicate = false;
        for (const auto& assessment : assessments) {
            if (assessment.requirement != spec.id) continue;
            if (found != nullptr) {
                duplicate = true;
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
        if (duplicate || static_cast<unsigned>(found->outcome) >
                         static_cast<unsigned>(GateOutcome::Inconclusive)) {
            ++report.invalid_evidence_gates;
            any_invalid = true;
            report.results.push_back({spec.id, spec.domain, GateOutcome::Inconclusive, false,
                duplicate ? "Duplicate assessments for required AAA gate."
                          : "Invalid outcome for required AAA gate."});
            continue;
        }
        if (!valid_evidence_identity(found->evidence, profile)) {
            ++report.invalid_evidence_gates;
            any_invalid = true;
            report.results.push_back({spec.id, spec.domain, GateOutcome::Inconclusive,
                false, "Evidence is missing or invalid for this target/build revision."});
            continue;
        }
        if (found->outcome == GateOutcome::Inconclusive ||
            (found->outcome == GateOutcome::Pass &&
             !satisfies_evidence_policy(spec, found->evidence))) {
            ++report.incomplete_gates;
            any_incomplete = true;
            report.results.push_back({spec.id, spec.domain, GateOutcome::Inconclusive,
                false, "Insufficient evidence for required AAA acceptance criterion."});
            continue;
        }
        if (!verifier) {
            ++report.incomplete_gates;
            any_incomplete = true;
            report.results.push_back({spec.id, spec.domain, GateOutcome::Inconclusive,
                false, "No trusted artifact verifier supplied; assessment is unverified."});
            continue;
        }
        bool verified = false;
        try {
            verified = verifier(profile, spec, *found);
        } catch (...) {
            // A verifier error must not turn a claimed pass into release evidence.
        }
        if (!verified) {
            ++report.invalid_evidence_gates;
            any_invalid = true;
            report.results.push_back({spec.id, spec.domain, GateOutcome::Inconclusive,
                false, "Trusted verifier rejected the assessment or failed to resolve evidence."});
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
        ++report.passed_gates;
        report.results.push_back({spec.id, spec.domain, GateOutcome::Pass, true,
            "Required AAA acceptance criterion has independently verified evidence."});
    }

    if (any_invalid) report.readiness = Readiness::InvalidEvidence;
    else if (any_failure) report.readiness = Readiness::NotReady;
    else if (any_incomplete || report.passed_gates != report.required_gates)
        report.readiness = Readiness::Incomplete;
    else report.readiness = Readiness::ReadyForRelease;
    return report;
}

} // namespace mtb::ai::v2::quality
