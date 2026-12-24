#pragma once
// MTBStudioX Pro — permission-aware creative research and source evidence registry.
// C++17, header-only. Records research evidence; it does not access the network,
// download code/assets, grant licences, or approve production integration.
#include "mtb_ai_creative_generation_contract.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::creative {

enum class ResearchAccess : std::uint8_t { OfflineOnly, ApprovedWebResearch };
enum class ResearchSourceKind : std::uint8_t {
    Paper, OfficialDocumentation, SourceRepository, Benchmark,
    Dataset, AssetLibrary, TechnicalArticle
};
enum class LicenceStatus : std::uint8_t {
    Unknown, OpenSourcePermissive, OpenSourceCopyleft,
    CreativeCommons, Proprietary, PublicDomain, NotApplicable
};
enum class EvidenceAssessment : std::uint8_t {
    Unreviewed, Relevant, PartiallyRelevant, Irrelevant, Rejected
};
enum class ResearchTaskState : std::uint8_t {
    Draft, Ready, Researching, EvidenceCollected, Reviewed, Closed
};

struct CreativeResearchTask {
    std::string task_id;
    std::string question;
    std::string target_component;
    std::string target_revision;
    Studio studio = Studio::Shared;
    OutputKind output = OutputKind::Mesh;
    ResearchAccess access = ResearchAccess::OfflineOnly;
    std::vector<std::string> search_topics;
    std::vector<std::string> permitted_domains;
    std::size_t max_sources = 20;
    bool code_download_permitted = false;
    bool asset_download_permitted = false;
    bool external_ai_permitted = false;
    ResearchTaskState state = ResearchTaskState::Draft;
};

struct ResearchSourceRecord {
    std::string source_id;
    std::string task_id;
    ResearchSourceKind kind = ResearchSourceKind::TechnicalArticle;
    std::string title;
    std::string canonical_url;
    std::string publisher;
    std::string publication_date;
    std::string retrieved_date;
    std::string content_hash;
    std::string version_or_commit;
    LicenceStatus licence = LicenceStatus::Unknown;
    std::string licence_reference;
    EvidenceAssessment assessment = EvidenceAssessment::Unreviewed;
    std::string relevance_note;
    std::string limitations;
    bool primary_source = false;
    bool independently_verified = false;
};

struct ResearchReport {
    bool valid = false;
    std::size_t tasks = 0;
    std::size_t sources = 0;
    std::size_t reviewed = 0;
    std::size_t licence_unknown = 0;
    std::vector<std::string> warnings;
};

class CreativeResearchRegistry {
    static constexpr std::size_t kMaxTasks = 4096;
    static constexpr std::size_t kMaxSources = 65536;
    static constexpr std::size_t kMaxText = 4096;
    std::vector<CreativeResearchTask> tasks_;
    std::vector<ResearchSourceRecord> sources_;

    static bool bounded(const std::string& s, std::size_t max, bool required = true) {
        return (!required || !s.empty()) && s.size() <= max;
    }
    static bool safe_source_locator(const std::string& url, bool allow_web) {
        if (url.empty() || url.size() > 2048 ||
            url.find_first_of(" \t\r\n") != std::string::npos) return false;
        if (url.compare(0, 8, "https://") == 0) {
            if (!allow_web) return false;
            const auto host_end = url.find_first_of("/:?#", 8);
            const auto host = url.substr(8, host_end == std::string::npos
                ? std::string::npos : host_end - 8);
            return !host.empty() && host.find('@') == std::string::npos;
        }
        if (url.compare(0, 8, "local://") == 0) {
            const auto path = url.substr(8);
            return !path.empty() && path.find("..") == std::string::npos &&
                path.front() != '/' && path.find('\\') == std::string::npos;
        }
        return false;
    }
    std::size_t task_index(const std::string& id) const {
        for (std::size_t i = 0; i < tasks_.size(); ++i)
            if (tasks_[i].task_id == id) return i;
        return tasks_.size();
    }
    std::size_t source_index(const std::string& id) const {
        for (std::size_t i = 0; i < sources_.size(); ++i)
            if (sources_[i].source_id == id) return i;
        return sources_.size();
    }

public:
    const std::vector<CreativeResearchTask>& tasks() const noexcept { return tasks_; }
    const std::vector<ResearchSourceRecord>& sources() const noexcept { return sources_; }

    bool add_task(const CreativeResearchTask& task) {
        if (!bounded(task.task_id, 128) || !bounded(task.question, kMaxText) ||
            !bounded(task.target_component, 256) || !bounded(task.target_revision, 128) ||
            static_cast<unsigned>(task.studio) > static_cast<unsigned>(Studio::Shared) ||
            static_cast<unsigned>(task.output) > static_cast<unsigned>(OutputKind::GameplaySystem) ||
            static_cast<unsigned>(task.access) > static_cast<unsigned>(ResearchAccess::ApprovedWebResearch) ||
            task.max_sources == 0 || task.max_sources > 256 ||
            task.search_topics.empty() || task.search_topics.size() > 32 ||
            task.permitted_domains.size() > 64 || task.state != ResearchTaskState::Draft ||
            task_index(task.task_id) != tasks_.size() || tasks_.size() >= kMaxTasks)
            return false;
        if (task.access == ResearchAccess::OfflineOnly &&
            (!task.permitted_domains.empty() || task.code_download_permitted ||
             task.asset_download_permitted || task.external_ai_permitted)) return false;
        for (const auto& topic : task.search_topics)
            if (!bounded(topic, 256)) return false;
        for (const auto& domain : task.permitted_domains)
            if (!bounded(domain, 253) || domain.find_first_of("/:@ \t") != std::string::npos)
                return false;
        tasks_.push_back(task);
        return true;
    }

    bool transition_task(const std::string& task_id, ResearchTaskState next) {
        const auto i = task_index(task_id);
        if (i == tasks_.size()) return false;
        auto& task = tasks_[i];
        bool allowed = false;
        switch (task.state) {
        case ResearchTaskState::Draft: allowed = next == ResearchTaskState::Ready; break;
        case ResearchTaskState::Ready: allowed = next == ResearchTaskState::Researching ||
            next == ResearchTaskState::Closed; break;
        case ResearchTaskState::Researching: allowed = next == ResearchTaskState::EvidenceCollected ||
            next == ResearchTaskState::Closed; break;
        case ResearchTaskState::EvidenceCollected: allowed = next == ResearchTaskState::Reviewed ||
            next == ResearchTaskState::Researching || next == ResearchTaskState::Closed; break;
        case ResearchTaskState::Reviewed: allowed = next == ResearchTaskState::Closed; break;
        case ResearchTaskState::Closed: allowed = false; break;
        }
        if (!allowed) return false;
        if (next == ResearchTaskState::EvidenceCollected) {
            std::size_t count = 0;
            for (const auto& source : sources_) if (source.task_id == task_id) ++count;
            if (count == 0) return false;
        }
        task.state = next;
        return true;
    }

    bool add_source(const ResearchSourceRecord& source) {
        const auto i = task_index(source.task_id);
        if (i == tasks_.size() || !bounded(source.source_id, 128) ||
            !bounded(source.title, 512) || !safe_source_locator(source.canonical_url,\n                tasks_[i].access == ResearchAccess::ApprovedWebResearch) ||
            !bounded(source.publisher, 256, false) ||
            !bounded(source.publication_date, 64, false) ||
            !bounded(source.retrieved_date, 64) ||
            !bounded(source.content_hash, 256) ||
            !bounded(source.version_or_commit, 256, false) ||
            !bounded(source.licence_reference, 1024, false) ||
            !bounded(source.relevance_note, kMaxText, false) ||
            !bounded(source.limitations, kMaxText, false) ||
            static_cast<unsigned>(source.kind) > static_cast<unsigned>(ResearchSourceKind::TechnicalArticle) ||
            static_cast<unsigned>(source.licence) > static_cast<unsigned>(LicenceStatus::NotApplicable) ||
            static_cast<unsigned>(source.assessment) > static_cast<unsigned>(EvidenceAssessment::Rejected) ||
            source_index(source.source_id) != sources_.size() || sources_.size() >= kMaxSources)
            return false;
        const auto& task = tasks_[i];
        if (task.state != ResearchTaskState::Researching) return false;
        if (task.access == ResearchAccess::OfflineOnly &&\n            source.canonical_url.compare(0, 8, "local://") != 0) return false;\n        if (task.access == ResearchAccess::ApprovedWebResearch &&\n            source.canonical_url.compare(0, 8, "https://") != 0) return false;
        if (sources_.size() > 0) {
            std::size_t count = 0;
            for (const auto& old : sources_) if (old.task_id == source.task_id) ++count;
            if (count >= task.max_sources) return false;
        }
        if (source.canonical_url.compare(0, 8, "https://") == 0 &&\n            !task.permitted_domains.empty()) {
            bool allowed = false;
            for (const auto& domain : task.permitted_domains) {
                if (source.canonical_url.find("https://" + domain) == 0) {
                    const auto after = 8 + domain.size();
                    if (source.canonical_url.size() == after ||
                        source.canonical_url[after] == '/' || source.canonical_url[after] == '?' ||
                        source.canonical_url[after] == '#') allowed = true;
                }
            }
            if (!allowed) return false;
        }
        if (source.licence == LicenceStatus::Unknown &&
            source.assessment == EvidenceAssessment::Relevant) return false;
        if (source.independently_verified &&
            (source.content_hash.empty() || source.assessment == EvidenceAssessment::Unreviewed))
            return false;
        sources_.push_back(source);
        return true;
    }

    ResearchReport audit() const {
        ResearchReport report;
        report.tasks = tasks_.size();
        report.sources = sources_.size();
        for (const auto& source : sources_) {
            if (source.assessment != EvidenceAssessment::Unreviewed) ++report.reviewed;
            if (source.licence == LicenceStatus::Unknown) ++report.licence_unknown;
            if (source.assessment == EvidenceAssessment::Relevant &&
                (source.licence == LicenceStatus::Unknown ||
                 source.licence == LicenceStatus::Proprietary))
                report.warnings.push_back("Source " + source.source_id +
                    " needs licence/legal review before implementation reuse.");
            if (!source.primary_source)
                report.warnings.push_back("Source " + source.source_id +
                    " is secondary evidence; seek primary documentation or code.");
        }
        report.valid = true;
        for (const auto& task : tasks_) {
            if (task.state == ResearchTaskState::Reviewed) {
                for (const auto& source : sources_)
                    if (source.task_id == task.task_id &&
                        source.assessment == EvidenceAssessment::Unreviewed) {
                        report.valid = false;
                        report.warnings.push_back("Reviewed task contains unreviewed evidence.");
                    }
            }
        }
        return report;
    }
};

} // namespace mtb::ai::creative
