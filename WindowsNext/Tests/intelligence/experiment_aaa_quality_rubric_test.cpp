#include "../../Source/Core/intelligence/experiment_aaa_quality_rubric.hpp"
#include <utility>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace mtb::ai::v2::quality;

namespace {
void check(bool condition, const char* message, int& failures) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
EvidenceRecord evidence(EvidenceKind kind) {
    return {kind, "evidence:run-001", "AMD-890M-32GB-Windows-DX12", "build:abc123"};
}
GateAssessment pass(RequirementId id, std::vector<EvidenceRecord> items) {
    return {id, GateOutcome::Pass, std::move(items), "Measured against the selected target profile."};
}
std::vector<GateAssessment> complete_profile() {
    std::vector<GateAssessment> out;
    for (const auto& spec : kRequirements) {
        std::vector<EvidenceRecord> items;
        switch (spec.evidence_policy) {
        case EvidencePolicy::AutomatedOrMeasured:
            items.push_back(evidence(EvidenceKind::AutomatedTest));
            break;
        case EvidencePolicy::AutomatedAndVisualReview:
            items.push_back(evidence(EvidenceKind::AutomatedTest));
            items.push_back(evidence(EvidenceKind::VisualReview));
            break;
        case EvidencePolicy::AutomatedAndAudioReview:
            items.push_back(evidence(EvidenceKind::AutomatedTest));
            items.push_back(evidence(EvidenceKind::AudioReview));
            break;
        case EvidencePolicy::AutomatedAndVisualAudioReview:
            items.push_back(evidence(EvidenceKind::AutomatedTest));
            items.push_back(evidence(EvidenceKind::VisualReview));
            items.push_back(evidence(EvidenceKind::AudioReview));
            break;
        case EvidencePolicy::ProvenanceAudit:
            items.push_back(evidence(EvidenceKind::ProvenanceAudit));
            break;
        }
        out.push_back(pass(spec.id, std::move(items)));
    }
    return out;
}
}

int main() {
    int failures = 0;
    AaaProfile profile{"aaa-full-suite", "AMD-890M-32GB-Windows-DX12",
                       "build:abc123",
                       {EngineDomain::Video, EngineDomain::Game, EngineDomain::MusicAudio,
                        EngineDomain::FilmCinema, EngineDomain::AnimeAnimation,
                        EngineDomain::Character, EngineDomain::StageWorld,
                        EngineDomain::AssetPipeline, EngineDomain::Rendering,
                        EngineDomain::Physics, EngineDomain::Simulation,
                        EngineDomain::HybridAI, EngineDomain::Export}};
    // Synthetic fixture verifier only: no real release evidence is asserted.
    const EvidenceVerifier fixture_verifier = [](const AaaProfile& p,
            const RequirementSpec& spec, const GateAssessment& a) {
        return a.requirement == spec.id && std::all_of(a.evidence.begin(), a.evidence.end(),
            [&](const EvidenceRecord& e) {
                return e.reference == "evidence:run-001" &&
                       e.target_id == p.target_id && e.build_revision == p.build_revision;
            });
    };
    const auto evaluate_fixture = [&](const AaaProfile& p,
                                      const std::vector<GateAssessment>& a) {
        return evaluate_aaa_readiness(p, a, fixture_verifier);
    };
    auto assessments = complete_profile();
    // Enforce the same resource ceiling at the evaluator and resolver boundary.
    auto oversized = assessments;
    oversized.front().evidence.resize(kMaxGateEvidenceRecords + 1, evidence(EvidenceKind::AutomatedTest));
    unsigned oversized_calls = 0;
    const EvidenceVerifier counting_verifier = [&](const AaaProfile&, const RequirementSpec& spec,
                                                   const GateAssessment&) {
        if (spec.id == oversized.front().requirement) ++oversized_calls;
        return true;
    };
    const auto oversized_result = evaluate_aaa_readiness(profile, oversized, counting_verifier);
    check(oversized_result.readiness == Readiness::InvalidEvidence &&
          oversized_result.invalid_evidence_gates == 1 && oversized_calls == 0,
          "Oversized evidence must not reach a custom verifier", failures);
    oversized.front().evidence.pop_back();
    check(evaluate_aaa_readiness(profile, oversized, counting_verifier).readiness == Readiness::ReadyForRelease &&
          oversized_calls == 1, "Exactly the evidence ceiling is allowed", failures);
    for (const auto* phrase : {"Is the whole build ready for release?", "Is the entire build production-ready?",
                               "Release-ready review of all 14 domains", "Are all domains ready for production?"}) {
        const auto context = build_aaa_review_context("shared", phrase);
        for (const auto& spec : kRequirements)
            check(context.find(spec.key) != std::string::npos, "Whole-product review includes every gate", failures);
    }
    check(build_aaa_review_context("MTBX", "Production-ready?").find("physics.determinism_stability") != std::string::npos,
          "MTBX review selects physics", failures);
    check(build_aaa_review_context("MTB LSR", "Ready for release?").find("render.image_stability") != std::string::npos,
          "MTB LSR review selects rendering", failures);
    // Independent immutable synthetic authority. It never receives the claim.
    const auto trusted_snapshot = assessments;
    const auto bound = make_bound_evidence_verifier(
        [&](const AaaProfile&, const RequirementSpec& spec, ResolvedGateAssessment& resolved) {
            const auto it = std::find_if(trusted_snapshot.begin(), trusted_snapshot.end(),
                [&](const GateAssessment& a) { return a.requirement == spec.id; });
            if (it == trusted_snapshot.end()) return false;
            resolved = {profile.profile_id, profile.target_id, profile.build_revision, *it, profile.required_domains};
            return true;
        });
    check(evaluate_aaa_readiness(profile, assessments, bound).readiness == Readiness::ReadyForRelease,
          "Independent bound synthetic snapshot matches the complete gate set", failures);
    auto changed_claim = assessments;
    changed_claim.front().outcome = GateOutcome::Fail;
    check(evaluate_aaa_readiness(profile, changed_claim, bound).readiness == Readiness::InvalidEvidence,
          "Cannot substitute another outcome for an independently verified outcome", failures);
    changed_claim = assessments;
    changed_claim.front().evidence.front().kind = EvidenceKind::MeasuredBenchmark;
    check(evaluate_aaa_readiness(profile, changed_claim, bound).readiness == Readiness::InvalidEvidence,
          "Cannot relabel an authentic test as a benchmark", failures);
    changed_claim = assessments;
    changed_claim.front().evidence.push_back(changed_claim.front().evidence.front());
    check(evaluate_aaa_readiness(profile, changed_claim, bound).readiness == Readiness::InvalidEvidence,
          "Cannot add evidence to a verified snapshot", failures);
    changed_claim = assessments;
    for (auto& a : changed_claim) std::reverse(a.evidence.begin(), a.evidence.end());
    check(evaluate_aaa_readiness(profile, changed_claim, bound).readiness == Readiness::ReadyForRelease,
          "Evidence order does not change snapshot identity", failures);
    auto replay_profile = profile;
    replay_profile.profile_id = "different-profile";
    check(evaluate_aaa_readiness(replay_profile, assessments, bound).readiness == Readiness::InvalidEvidence,
          "Cannot replay a verified gate across profile IDs", failures);
    // Same identity strings cannot authorize narrowing a full release to a
    // smaller gate set. Only the independently recorded scope can do that.
    auto narrowed = profile;
    narrowed.required_domains = {EngineDomain::Game};
    std::vector<GateAssessment> narrowed_claims;
    for (const auto& a : assessments) {
        const auto* spec = find_requirement(a.requirement);
        if (spec->domain == EngineDomain::Game || spec->domain == EngineDomain::SharedCore)
            narrowed_claims.push_back(a);
    }
    const auto narrowed_result = evaluate_aaa_readiness(narrowed, narrowed_claims, bound);
    check(narrowed_result.readiness == Readiness::InvalidEvidence &&
          narrowed_result.passed_gates == 0 &&
          narrowed_result.invalid_evidence_gates == narrowed_result.required_gates,
          "Same profile ID cannot replay a full-scope authority into a smaller profile", failures);
    auto reordered = profile;
    std::reverse(reordered.required_domains.begin(), reordered.required_domains.end());
    reordered.required_domains.push_back(EngineDomain::SharedCore);
    reordered.required_domains.push_back(EngineDomain::Game);
    check(evaluate_aaa_readiness(reordered, assessments, bound).readiness == Readiness::ReadyForRelease,
          "Canonical scope tolerates order, duplicates and explicit SharedCore", failures);
    const auto unscoped = make_bound_evidence_verifier(
        [&](const AaaProfile&, const RequirementSpec&, ResolvedGateAssessment& resolved) {
            resolved = {profile.profile_id, profile.target_id, profile.build_revision, assessments.front(), {}};
            return true;
        });
    check(!unscoped(profile, kRequirements[0], assessments.front()),
          "Authority omitting its scope is rejected", failures);
    auto invalid_scope = profile;
    invalid_scope.required_domains.push_back(static_cast<EngineDomain>(255));
    check(evaluate_aaa_readiness(invalid_scope, assessments, bound).readiness == Readiness::InvalidProfile,
          "Invalid profile domain fails closed before evaluation", failures);
    // Direct callers must not bypass canonical acceptance criteria or profile validation.
    auto altered_spec = kRequirements[0];
    altered_spec.acceptance = "Any test is sufficient";
    check(!bound(profile, altered_spec, assessments.front()),
          "Direct verifier rejects substituted acceptance text", failures);
    altered_spec = kRequirements[0];
    altered_spec.key = "core.other";
    check(!bound(profile, altered_spec, assessments.front()),
          "Direct verifier rejects substituted gate key", failures);
    altered_spec = kRequirements[0];
    altered_spec.domain = EngineDomain::Game;
    check(!bound(profile, altered_spec, assessments.front()),
          "Direct verifier rejects substituted domain", failures);
    altered_spec = kRequirements[0];
    altered_spec.evidence_policy = EvidencePolicy::ProvenanceAudit;
    check(!bound(profile, altered_spec, assessments.front()),
          "Direct verifier rejects substituted policy", failures);
    altered_spec = kRequirements[0];
    altered_spec.critical = false;
    check(!bound(profile, altered_spec, assessments.front()),
          "Direct verifier rejects substituted criticality", failures);
    altered_spec = kRequirements[0];
    altered_spec.acceptance = nullptr;
    check(!bound(profile, altered_spec, assessments.front()),
          "Direct verifier rejects null criterion", failures);
    altered_spec = kRequirements[0];
    check(bound(profile, altered_spec, assessments.front()),
          "Equivalent registered criterion copy remains valid", failures);
    int resolver_calls = 0;
    const auto echo_fixture = make_bound_evidence_verifier(
        [&](const AaaProfile& p, const RequirementSpec& spec, ResolvedGateAssessment& resolved) {
            ++resolver_calls;
            resolved = {p.profile_id, p.target_id, p.build_revision,
                        {spec.id, GateOutcome::Pass, {evidence(EvidenceKind::AutomatedTest)}, {}},
                        p.required_domains};
            return true;
        });
    auto invalid_identity = profile;
    invalid_identity.profile_id = " ";
    check(!echo_fixture(invalid_identity, kRequirements[0], assessments.front()) && resolver_calls == 0,
          "Blank profile cannot reach the resolver", failures);
    auto weak_review = pass(RequirementId::VideoColorExport, {evidence(EvidenceKind::AutomatedTest)});
    check(!echo_fixture(profile, *find_requirement(weak_review.requirement), weak_review) && resolver_calls == 0,
          "Direct pass without required human review cannot reach resolver", failures);
    auto inconclusive_claim = assessments.front();
    inconclusive_claim.outcome = GateOutcome::Inconclusive;
    check(!echo_fixture(profile, kRequirements[0], inconclusive_claim) && resolver_calls == 0,
          "Inconclusive claim cannot reach resolver", failures);
    inconclusive_claim.outcome = static_cast<GateOutcome>(255);
    check(!echo_fixture(profile, kRequirements[0], inconclusive_claim) && resolver_calls == 0,
          "Unknown outcome cannot reach resolver", failures);
    const auto throwing_resolver = make_bound_evidence_verifier(
        [](const AaaProfile&, const RequirementSpec&, ResolvedGateAssessment&) -> bool { throw 1; });
    bool direct_throw_rejected = false;
    try { direct_throw_rejected = !throwing_resolver(profile, kRequirements[0], assessments.front()); }
    catch (...) {}
    check(direct_throw_rejected, "Direct resolver exception fails closed", failures);
    check(!make_bound_evidence_verifier({}), "Missing resolver cannot confer trust", failures);
    auto unverified = evaluate_aaa_readiness(profile, assessments);
    check(unverified.readiness == Readiness::Incomplete &&
          unverified.passed_gates == 0 &&
          unverified.incomplete_gates == unverified.required_gates,
          "Matching IDs without trusted verifier cannot pass", failures);
    auto false_claim = assessments;
    false_claim.front().evidence.front().reference = "evidence:invented";
    auto rejected = evaluate_fixture(profile, false_claim);
    check(rejected.readiness == Readiness::InvalidEvidence &&
          rejected.invalid_evidence_gates == 1 &&
          rejected.passed_gates + 1 == rejected.required_gates &&
          !rejected.results.front().evidence_sufficient,
          "Unresolvable reference does not count as a pass", failures);
    auto denied = evaluate_aaa_readiness(profile, assessments,
        [](const AaaProfile&, const RequirementSpec&, const GateAssessment&) {
            return false;
        });
    check(denied.readiness == Readiness::InvalidEvidence &&
          denied.invalid_evidence_gates == denied.required_gates && denied.passed_gates == 0,
          "Verifier rejects all claimed passes", failures);
    auto throws = evaluate_aaa_readiness(profile, assessments,
        [](const AaaProfile&, const RequirementSpec&, const GateAssessment&) -> bool {
            throw 1;
        });
    check(throws.readiness == Readiness::InvalidEvidence &&
          throws.invalid_evidence_gates == throws.required_gates && throws.passed_gates == 0,
          "Verifier exception cannot certify a release", failures);
    auto wrong_gate = evaluate_aaa_readiness(profile, assessments,
        [&](const AaaProfile& p, const RequirementSpec& spec, const GateAssessment& a) {
            return spec.id != RequirementId::CrashRecovery && fixture_verifier(p, spec, a);
        });
    check(wrong_gate.invalid_evidence_gates == 1 &&
          wrong_gate.passed_gates + 1 == wrong_gate.required_gates,
          "Verifier can reject gate-specific evidence", failures);
    auto report = evaluate_fixture(profile, assessments);
    check(report.readiness == Readiness::ReadyForRelease, "Complete evidence set reaches ready state", failures);
    check(report.required_gates == report.passed_gates, "Every selected-domain gate is required and passed", failures);

    auto missing = assessments;
    missing.pop_back();
    report = evaluate_fixture(profile, missing);
    check(report.readiness == Readiness::Incomplete && report.incomplete_gates == 1,
          "Missing export gate blocks release readiness", failures);

    auto failed = assessments;
    failed.front().outcome = GateOutcome::Fail;
    report = evaluate_fixture(profile, failed);
    check(report.readiness == Readiness::NotReady && report.failed_gates == 1,
          "A failed critical gate blocks release", failures);

    auto stale = assessments;
    stale.front().evidence.front().build_revision = "build:old";
    report = evaluate_fixture(profile, stale);
    check(report.readiness == Readiness::InvalidEvidence,
          "Evidence from another build revision is rejected", failures);

    auto wrong_target = assessments;
    wrong_target.front().evidence.front().target_id = "different-hardware";
    report = evaluate_fixture(profile, wrong_target);
    check(report.readiness == Readiness::InvalidEvidence,
          "Evidence from another target is rejected", failures);

    auto weak_human = assessments;
    for (auto& item : weak_human) {
        const auto* spec = find_requirement(item.requirement);
        if (spec && (spec->evidence_policy == EvidencePolicy::AutomatedAndVisualReview ||
             spec->evidence_policy == EvidencePolicy::AutomatedAndAudioReview ||
             spec->evidence_policy == EvidencePolicy::AutomatedAndVisualAudioReview)) {
            item.evidence = {evidence(EvidenceKind::AutomatedTest)};
            break;
        }
    }
    report = evaluate_fixture(profile, weak_human);
    check(report.readiness == Readiness::Incomplete,
          "Visual/audio gates require both automation and human review", failures);

    auto wrong_video_review = assessments;
    for (auto& item : wrong_video_review) {
        if (item.requirement == RequirementId::VideoAudioSync) {
            item.evidence = {evidence(EvidenceKind::AutomatedTest),
                             evidence(EvidenceKind::AudioReview)};
            break;
        }
    }
    report = evaluate_fixture(profile, wrong_video_review);
    check(report.readiness == Readiness::Incomplete,
          "A/V synchronization requires both visual and audio review", failures);

    auto wrong_audio_review = assessments;
    for (auto& item : wrong_audio_review) {
        if (item.requirement == RequirementId::AudioMixSpatial) {
            item.evidence = {evidence(EvidenceKind::AutomatedTest),
                             evidence(EvidenceKind::VisualReview)};
            break;
        }
    }
    report = evaluate_fixture(profile, wrong_audio_review);
    check(report.readiness == Readiness::Incomplete,
          "Audio mix quality requires audio listening review", failures);

    auto duplicate = assessments;
    duplicate.push_back(duplicate.front());
    report = evaluate_fixture(profile, duplicate);
    check(report.readiness == Readiness::InvalidEvidence,
          "Duplicate gate assessments are rejected", failures);
    check(report.invalid_evidence_gates == 1 && report.passed_gates + 1 == report.required_gates &&
          !report.results.front().evidence_sufficient &&
          report.results.front().outcome == GateOutcome::Inconclusive,
          "Duplicate assessments cannot count as passed or sufficient", failures);
    std::reverse(duplicate.begin(), duplicate.end());
    report = evaluate_fixture(profile, duplicate);
    check(report.invalid_evidence_gates == 1 && report.passed_gates + 1 == report.required_gates,
          "Duplicate assessment rejection is order-independent", failures);

    auto unknown_requirement = assessments;
    unknown_requirement.push_back({static_cast<RequirementId>(65535),
                                    GateOutcome::Pass,
                                    {evidence(EvidenceKind::AutomatedTest)}, "unknown"});
    report = evaluate_fixture(profile, unknown_requirement);
    check(report.readiness == Readiness::InvalidEvidence,
          "Unknown requirement identifiers are rejected", failures);
    check(report.rejected_assessments == 1 && report.invalid_evidence_gates == 0 &&
          report.passed_gates == report.required_gates,
          "Unknown extras do not corrupt required gate counts", failures);

    auto unknown_outcome = assessments;
    unknown_outcome.front().outcome = static_cast<GateOutcome>(255);
    report = evaluate_fixture(profile, unknown_outcome);
    check(report.readiness == Readiness::InvalidEvidence,
          "Unknown gate outcomes are rejected", failures);
    check(report.invalid_evidence_gates == 1 && report.passed_gates + 1 == report.required_gates &&
          report.results.front().outcome == GateOutcome::Inconclusive &&
          !report.results.front().evidence_sufficient,
          "Invalid enum outcomes cannot count as passed or sufficient", failures);

    auto no_provenance = assessments;
    for (auto& item : no_provenance) {
        const auto* spec = find_requirement(item.requirement);
        if (spec && spec->evidence_policy == EvidencePolicy::ProvenanceAudit) {
            item.evidence = {evidence(EvidenceKind::AutomatedTest)};
            break;
        }
    }
    report = evaluate_fixture(profile, no_provenance);
    check(report.readiness == Readiness::Incomplete,
          "Provenance gates require a licence/source audit", failures);

    AaaProfile invalid_profile = profile;
    invalid_profile.target_id.clear();
    report = evaluate_fixture(invalid_profile, assessments);
    check(report.readiness == Readiness::InvalidProfile,
          "Profile without target identity is invalid", failures);

    AaaProfile game_only{"game-aaa", "AMD-890M-32GB-Windows-DX12", "build:abc123",
                         {EngineDomain::Game}};
    std::vector<GateAssessment> game_assessments;
    for (const auto& item : assessments) {
        const auto* spec = find_requirement(item.requirement);
        if (spec && (spec->domain == EngineDomain::Game || spec->domain == EngineDomain::SharedCore))
            game_assessments.push_back(item);
    }
    report = evaluate_fixture(game_only, game_assessments);
    check(report.readiness == Readiness::ReadyForRelease,
          "Single-engine profile only requires shared core and selected engine gates", failures);

    auto out_of_profile = game_assessments;
    out_of_profile.push_back(pass(RequirementId::VideoFrameIntegrity,
        {evidence(EvidenceKind::AutomatedTest)}));
    report = evaluate_fixture(game_only, out_of_profile);
    check(report.readiness == Readiness::InvalidEvidence,
          "One unselected engine gate is rejected in an otherwise valid profile", failures);
    check(report.rejected_assessments == 1 && report.passed_gates == report.required_gates &&
          report.invalid_evidence_gates == 0,
          "Out-of-profile records are counted separately", failures);

    auto blank_reference = assessments;
    blank_reference.front().evidence.front().reference = " \t\r\n";
    check(evaluate_fixture(profile, blank_reference).readiness == Readiness::InvalidEvidence,
          "Whitespace-only reference cannot prove a gate", failures);
    auto blank_profile = profile;
    blank_profile.profile_id = " \t";
    check(evaluate_fixture(blank_profile, assessments).readiness == Readiness::InvalidProfile,
          "Whitespace-only profile identifier is invalid", failures);
    blank_profile = profile;
    blank_profile.target_id = "\n ";
    check(evaluate_fixture(blank_profile, assessments).readiness == Readiness::InvalidProfile,
          "Whitespace-only target is invalid", failures);
    blank_profile = profile;
    blank_profile.build_revision = "\r ";
    check(evaluate_fixture(blank_profile, assessments).readiness == Readiness::InvalidProfile,
          "Whitespace-only revision is invalid", failures);

    const auto game_context = build_aaa_review_context("game", "AAA readiness review");
    check(game_context.find("game.frame_pacing") != std::string::npos &&
          game_context.find("core.crash_recovery") != std::string::npos &&
          game_context.find("audio.clipping_noise") == std::string::npos,
          "AI prompt context includes selected engine and shared core only", failures);
    const auto inferred_game = build_aaa_review_context("", "Is the game engine AAA-ready?");
    check(inferred_game.find("game.frame_pacing") != std::string::npos &&
          inferred_game.find("audio.clipping_noise") == std::string::npos,
          "An omitted task domain uses the requested engine", failures);
    const auto multi_context = build_aaa_review_context("shared", "AAA readiness of video and music");
    check(multi_context.find("video.frame_integrity") != std::string::npos &&
          multi_context.find("audio.clipping_noise") != std::string::npos &&
          multi_context.find("game.frame_pacing") == std::string::npos,
          "Shared or ambiguous routing includes all explicitly requested domains", failures);
    const auto ambiguous = build_aaa_review_context("detail", "AAA readiness review");
    check(ambiguous.find("ai.knowledge_provenance") == std::string::npos &&
          ambiguous.find("scope is unspecified") != std::string::npos,
          "Unrecognized scope is explicit rather than mistaken for AI", failures);
    const auto explicit_domain = build_aaa_review_context("game", "AAA readiness and audio latency");
    check(explicit_domain.find("game.frame_pacing") != std::string::npos &&
          explicit_domain.find("audio.clipping_noise") == std::string::npos,
          "Explicit engine routing has precedence over prompt keywords", failures);
    check(build_aaa_review_context("game", "Read ID xAAA123 and open a project").empty(),
          "Embedded AAA substring is not a review request", failures);
    const auto animation_context = build_aaa_review_context("animation", "AAA readiness");
    check(animation_context.find("anime.motion_continuity") != std::string::npos,
          "Animation alias selects anime/animation", failures);
    check(build_aaa_review_context("MusicAudio", "AAA readiness").find("audio.clipping_noise") != std::string::npos &&
          build_aaa_review_context("AssetPipeline", "AAA readiness").find("asset.import_roundtrip") != std::string::npos &&
          build_aaa_review_context("HybridAI", "AAA readiness").find("ai.knowledge_provenance") != std::string::npos,
          "Canonical compound engine identifiers remain recognized", failures);
    check(build_aaa_review_context("all engines", "AAA readiness").find("export.package_reopen") != std::string::npos,
          "Explicit all-engine routing is respected", failures);
    const auto all_context = build_aaa_review_context("shared", "AAA readiness for all engines");
    check(all_context.find("game.frame_pacing") != std::string::npos &&
          all_context.find("anime.motion_continuity") != std::string::npos &&
          all_context.find("audio.clipping_noise") != std::string::npos &&
          all_context.find("export.package_reopen") != std::string::npos,
          "All-engine AI prompt context includes every creative domain", failures);
    check(build_aaa_review_context("game", "How do I open a project?").empty(),
          "Ordinary prompts do not receive unnecessary AAA context", failures);

    std::cout << "AAA quality rubric tests: " << (failures == 0 ? "PASS" : "FAIL") << '\n';
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
