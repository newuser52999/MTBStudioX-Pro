#pragma once

// Licence notice extraction, retention verification, and NOTICE bundle synthesis
// for Universal Clone Mode. Preserves third-party attributions across cloned outputs.
// C++20, header-only, local-first.

#include "clone_source_importer.hpp"
#include "clone_workspace.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mtb::clone {

enum class LicenceStatus : std::uint8_t {
    NoneRequired,
    NoticesPreserved,
    MissingRequiredNotice,
    EmptyNoticeText,
    UnverifiedAttribution
};

struct LicenceNoticeInput {
    std::string source_id{};
    std::string source_path{};
    std::string spdx_identifier{};
    std::string copyright_holder{};
    std::string notice_text{};
    bool attribution_required = true;
};

struct PreservedLicenceNotice {
    std::string source_id{};
    std::string source_path{};
    std::string spdx_identifier{};
    std::string copyright_holder{};
    std::string notice_text{};
};

struct LicenceAuditReport {
    LicenceStatus status = LicenceStatus::NoneRequired;
    bool required_by_sources = false;
    bool notices_preserved = true;
    std::size_t detected_notice_files = 0U;
    std::size_t retained_notice_count = 0U;
    std::vector<PreservedLicenceNotice> preserved_notices{};
    std::vector<std::string> missing_sources{};
    std::string compiled_notice_bundle{};

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return notices_preserved &&
            status != LicenceStatus::MissingRequiredNotice &&
            status != LicenceStatus::EmptyNoticeText;
    }
};

class CloneLicenceNotices final {
public:
    static constexpr std::size_t max_notice_bytes_per_entry = 64U * 1024U;
    static constexpr std::size_t max_retained_notices = 256U;

    [[nodiscard]] static bool is_licence_document_path(
        const std::string_view relative_path)
    {
        const auto slash = relative_path.find_last_of("/\\");
        const std::string_view file =
            slash == std::string_view::npos
                ? relative_path
                : relative_path.substr(slash + 1U);
        std::string upper;
        upper.reserve(file.size());
        for (const char ch : file) {
            upper.push_back(static_cast<char>(
                std::toupper(static_cast<unsigned char>(ch))));
        }
        return upper == "LICENSE" ||
            upper == "LICENSE.TXT" ||
            upper == "LICENSE.MD" ||
            upper == "LICENCE" ||
            upper == "LICENCE.TXT" ||
            upper == "LICENCE.MD" ||
            upper == "NOTICE" ||
            upper == "NOTICE.TXT" ||
            upper == "NOTICE.MD" ||
            upper == "COPYING" ||
            upper == "COPYING.TXT" ||
            upper == "THIRD_PARTY_NOTICES.TXT" ||
            upper == "ATTRIBUTION.MD" ||
            upper.starts_with("LICENSE-") ||
            upper.starts_with("LICENCE-") ||
            upper.starts_with("NOTICE-");
    }

    [[nodiscard]] static std::vector<std::string> detect_notice_paths(
        const ImportPlan& plan)
    {
        std::vector<std::string> paths;
        for (const auto& file : plan.files) {
            if (is_licence_document_path(file.relative_path)) {
                paths.push_back(file.relative_path);
            }
        }
        return paths;
    }

    [[nodiscard]] static LicenceAuditReport compile_and_verify(
        const std::span<const SourceItem> sources,
        const ImportPlan& import_plan,
        const std::span<const LicenceNoticeInput> supplied_notices)
    {
        LicenceAuditReport report;
        const auto detected_paths = detect_notice_paths(import_plan);
        report.detected_notice_files = detected_paths.size();

        bool any_source_requires_notice = !detected_paths.empty();
        std::set<std::string> required_source_ids;
        for (const auto& src : sources) {
            if (src.has_required_licence_notices) {
                any_source_requires_notice = true;
                if (!src.source_id.empty()) {
                    required_source_ids.insert(src.source_id);
                }
            }
        }
        report.required_by_sources = any_source_requires_notice;

        std::unordered_set<std::string> dedup_keys;
        std::set<std::string> covered_source_ids;

        for (const auto& input : supplied_notices) {
            if (report.preserved_notices.size() >= max_retained_notices) {
                report.missing_sources.push_back(input.source_path);
                continue;
            }
            if (input.notice_text.size() > max_notice_bytes_per_entry) {
                report.missing_sources.push_back(input.source_path);
                continue;
            }
            // Whitespace alone is not a notice.
            const std::string trimmed_text =
                trim_and_bound(input.notice_text, max_notice_bytes_per_entry);
            if (trimmed_text.empty()) {
                if (input.attribution_required) {
                    report.status = LicenceStatus::EmptyNoticeText;
                    report.notices_preserved = false;
                    report.missing_sources.push_back(
                        input.source_id.empty()
                            ? input.source_path
                            : input.source_id);
                }
                continue;
            }
            const std::string dedup_key = input.source_id + "|" + input.source_path + "|" +
                input.spdx_identifier + "|" + trimmed_text;
            if (!dedup_keys.insert(dedup_key).second) {
                continue;
            }
            if (!input.source_id.empty()) {
                covered_source_ids.insert(input.source_id);
            }
            report.preserved_notices.push_back(PreservedLicenceNotice{
                input.source_id,
                input.source_path,
                input.spdx_identifier,
                input.copyright_holder,
                trimmed_text
            });
        }

        for (const auto& req_id : required_source_ids) {
            if (covered_source_ids.find(req_id) == covered_source_ids.end()) {
                report.missing_sources.push_back(req_id);
            }
        }

        for (const auto& path : detected_paths) {
            const bool path_covered = std::any_of(
                report.preserved_notices.begin(),
                report.preserved_notices.end(),
                [&path](const PreservedLicenceNotice& n) {
                    return same_relative_path(n.source_path, path);
                });
            if (!path_covered) {
                report.missing_sources.push_back(path);
            }
        }

        report.retained_notice_count = report.preserved_notices.size();

        if (!report.missing_sources.empty()) {
            report.notices_preserved = false;
            if (report.status != LicenceStatus::EmptyNoticeText) {
                report.status = LicenceStatus::MissingRequiredNotice;
            }
            return report;
        }

        if (!any_source_requires_notice && report.preserved_notices.empty()) {
            report.status = LicenceStatus::NoneRequired;
            report.notices_preserved = true;
            return report;
        }

        report.status = LicenceStatus::NoticesPreserved;
        report.notices_preserved = true;
        report.compiled_notice_bundle = format_bundle(report.preserved_notices);
        return report;
    }

    static void apply_to_metadata(
        const LicenceAuditReport& audit,
        CloneProjectMetadata& metadata) noexcept
    {
        metadata.contains_required_third_party_notices =
            audit.notices_preserved &&
            audit.retained_notice_count > 0U;
    }

    [[nodiscard]] static std::string format_bundle(
        const std::span<const PreservedLicenceNotice> notices)
    {
        std::ostringstream oss;
        oss << "MTBStudioX Pro — Third-Party Licence & Attribution Notices\n"
            << "==========================================================\n\n";
        for (std::size_t i = 0U; i < notices.size(); ++i) {
            const auto& n = notices[i];
            oss << "[" << (i + 1U) << "] ";
            if (!n.source_path.empty()) {
                oss << n.source_path;
            } else if (!n.source_id.empty()) {
                oss << n.source_id;
            } else {
                oss << "Declared Source";
            }
            if (!n.spdx_identifier.empty()) {
                oss << " (SPDX: " << n.spdx_identifier << ')';
            }
            if (!n.copyright_holder.empty()) {
                oss << " | Copyright: " << n.copyright_holder;
            }
            oss << "\n" << n.notice_text << "\n\n";
        }
        return oss.str();
    }

private:
    // The importer treats paths without case and with either separator as one
    // file (CloneSourceImporter::comparison_key); match notices the same way.
    [[nodiscard]] static bool same_relative_path(
        const std::string_view a, const std::string_view b) noexcept
    {
        if (a.size() != b.size()) {
            return false;
        }
        for (std::size_t i = 0U; i < a.size(); ++i) {
            const char x = a[i] == '\\' ? '/' : a[i];
            const char y = b[i] == '\\' ? '/' : b[i];
            if (std::tolower(static_cast<unsigned char>(x)) !=
                std::tolower(static_cast<unsigned char>(y))) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] static std::string trim_and_bound(
        const std::string_view input,
        const std::size_t max_bytes)
    {
        std::size_t start = 0U;
        std::size_t end = input.size();
        while (start < end &&
               std::isspace(static_cast<unsigned char>(input[start])) != 0)
        {
            ++start;
        }
        while (end > start &&
               std::isspace(static_cast<unsigned char>(input[end - 1U])) != 0)
        {
            --end;
        }
        const std::size_t len = (std::min)(end - start, max_bytes);
        return std::string(input.substr(start, len));
    }
};

} // namespace mtb::clone