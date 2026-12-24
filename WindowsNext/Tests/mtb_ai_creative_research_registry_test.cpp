#include "../Source/Core/mtb_ai_creative_research_registry.hpp"

static mtb::ai::creative::CreativeResearchTask web_task() {
    using namespace mtb::ai::creative;
    CreativeResearchTask t;
    t.task_id = "research-001";
    t.question = "Compare procedural character topology algorithms.";
    t.target_component = "CharacterGenerator";
    t.target_revision = "rev-research";
    t.studio = Studio::Asset3D;
    t.output = OutputKind::Character;
    t.access = ResearchAccess::ApprovedWebResearch;
    t.search_topics = {"quad remeshing", "character topology"};
    t.permitted_domains = {"github.com", "arxiv.org"};
    t.max_sources = 2;
    return t;
}
static mtb::ai::creative::ResearchSourceRecord source(
    const char* id, const char* url) {
    using namespace mtb::ai::creative;
    ResearchSourceRecord s;
    s.source_id = id;
    s.task_id = "research-001";
    s.kind = ResearchSourceKind::Paper;
    s.title = "Topology research";
    s.canonical_url = url;
    s.publisher = "Research Publisher";
    s.retrieved_date = "2026-12-24";
    s.content_hash = "sha256:source-content";
    s.licence = LicenceStatus::OpenSourcePermissive;
    s.licence_reference = "https://github.com/example/project/blob/main/LICENSE";
    s.assessment = EvidenceAssessment::Relevant;
    s.relevance_note = "Relevant to mesh topology.";
    s.primary_source = true;
    s.independently_verified = true;
    return s;
}

int main() {
    using namespace mtb::ai::creative;
    CreativeResearchRegistry registry;
    auto task = web_task();
    if (!registry.add_task(task)) return 1;
    if (registry.transition_task(task.task_id, ResearchTaskState::Researching)) return 2;
    if (!registry.transition_task(task.task_id, ResearchTaskState::Ready)) return 3;
    if (!registry.transition_task(task.task_id, ResearchTaskState::Researching)) return 4;

    auto blocked_domain = source("blocked", "https://example.com/paper");
    if (registry.add_source(blocked_domain)) return 5;
    auto bad_scheme = source("bad-scheme", "http://github.com/example");
    if (registry.add_source(bad_scheme)) return 6;
    auto unknown_licence = source("unknown-license", "https://github.com/example/paper");
    unknown_licence.licence = LicenceStatus::Unknown;
    if (registry.add_source(unknown_licence)) return 7;

    auto first = source("paper-1", "https://arxiv.org/abs/1234");
    if (!registry.add_source(first)) return 8;
    auto duplicate = first;
    if (registry.add_source(duplicate)) return 9;
    auto second = source("repo-1", "https://github.com/example/algorithm");
    second.kind = ResearchSourceKind::SourceRepository;
    if (!registry.add_source(second)) return 10;
    auto over_limit = source("paper-2", "https://github.com/example/extra");
    if (registry.add_source(over_limit)) return 11;

    if (!registry.transition_task(task.task_id, ResearchTaskState::EvidenceCollected)) return 12;
    if (!registry.transition_task(task.task_id, ResearchTaskState::Reviewed)) return 13;
    if (registry.transition_task(task.task_id, ResearchTaskState::Researching)) return 14;
    const auto audit = registry.audit();
    if (!audit.valid || audit.tasks != 1 || audit.sources != 2 || audit.reviewed != 2) return 15;

    CreativeResearchRegistry offline;
    CreativeResearchTask local;
    local.task_id = "offline-1";
    local.question = "Review existing local implementation.";
    local.target_component = "MeshGenerator";
    local.target_revision = "rev-local";
    local.studio = Studio::Asset3D;
    local.output = OutputKind::Mesh;
    local.access = ResearchAccess::OfflineOnly;
    local.search_topics = {"existing code"};
    if (!offline.add_task(local)) return 16;
    if (!offline.transition_task(local.task_id, ResearchTaskState::Ready) ||
        !offline.transition_task(local.task_id, ResearchTaskState::Researching)) return 17;
    auto local_source = source("local-record", "local://WindowsNext/Source/MeshGenerator.hpp");
    local_source.task_id = "offline-1";
    local_source.kind = ResearchSourceKind::SourceRepository;
    local_source.licence = LicenceStatus::NotApplicable;
    local_source.licence_reference.clear();
    if (!offline.add_source(local_source)) return 18;
    auto online_source = source("online-blocked", "https://github.com/example/code");
    online_source.task_id = "offline-1";
    if (offline.add_source(online_source)) return 19;

    CreativeResearchRegistry invalid;
    auto bad_task = web_task();
    bad_task.task_id = "bad-offline";
    bad_task.access = ResearchAccess::OfflineOnly;
    bad_task.permitted_domains = {"github.com"};
    if (invalid.add_task(bad_task)) return 20;

    CreativeResearchRegistry unreviewed;
    auto unreviewed_task = web_task();
    unreviewed_task.task_id = "unreviewed";
    if (!unreviewed.add_task(unreviewed_task) ||
        !unreviewed.transition_task("unreviewed", ResearchTaskState::Ready) ||
        !unreviewed.transition_task("unreviewed", ResearchTaskState::Researching)) return 21;
    auto unreviewed_source = source("unreviewed-source", "https://github.com/example/source");
    unreviewed_source.task_id = "unreviewed";
    unreviewed_source.assessment = EvidenceAssessment::Unreviewed;
    unreviewed_source.independently_verified = false;
    unreviewed_source.licence = LicenceStatus::Unknown;
    if (!unreviewed.add_source(unreviewed_source)) return 22;
    if (!unreviewed.transition_task("unreviewed", ResearchTaskState::EvidenceCollected)) return 23;
    if (!unreviewed.transition_task("unreviewed", ResearchTaskState::Reviewed)) return 24;
    if (unreviewed.audit().valid) return 25;
    return 0;
}
