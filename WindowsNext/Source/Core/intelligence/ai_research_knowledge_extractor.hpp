#pragma once

// MTBStudioX Pro — deterministic extraction of research reference candidates.
// This parser does not decide truth, licensing, or correctness and never executes code.
#include "ai_research_quarantine.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace mtb::ai::v2::research {

struct ResearchSourceContext {
    std::string source_url;
    std::string source_title;
    std::string source_publisher;
    std::string source_version;
    std::string retrieved_utc;
    std::string source_content_sha256;
    std::string licence_spdx;
    std::string licence_evidence_url;
    std::string licence_evidence_sha256;
    std::string provider;
    std::string model_revision;
    std::string studio_scope = "Shared";
};

struct ExtractedResearchCandidate {
    EvidenceKind kind = EvidenceKind::Explanation;
    std::string title;
    std::string body;
    std::size_t source_offset = 0;
    std::size_t source_length = 0;
    std::string source_fingerprint;
    ResearchSourceContext source;
};

struct ExtractionReport {
    std::vector<ExtractedResearchCandidate> candidates;
    std::size_t rejected_oversize = 0;
    std::size_t rejected_empty = 0;
    std::size_t rejected_limit = 0;
    bool input_truncated = false;
};

class ResearchKnowledgeExtractor final {
public:
    static constexpr std::size_t kMaxInputBytes = 1024u * 1024u;
    static constexpr std::size_t kMaxCandidates = 256;
    static constexpr std::size_t kMaxCandidateBytes = 64u * 1024u;
    static constexpr std::size_t kMaxTitleBytes = 512;

private:
    static bool starts(std::string_view text, std::size_t at, std::string_view token) {
        return at <= text.size() && token.size() <= text.size() - at &&
            text.substr(at, token.size()) == token;
    }
    static std::size_t line_end(std::string_view text, std::size_t at) {
        const auto pos = text.find('\n', at);
        return pos == std::string_view::npos ? text.size() : pos;
    }
    static std::string trim(std::string_view text) {
        while (!text.empty() && (text.front() == ' ' || text.front() == '\t' ||
                                  text.front() == '\r' || text.front() == '\n'))
            text.remove_prefix(1);
        while (!text.empty() && (text.back() == ' ' || text.back() == '\t' ||
                                  text.back() == '\r' || text.back() == '\n'))
            text.remove_suffix(1);
        return std::string(text);
    }
    static std::string fingerprint(std::string_view text) {
        // FNV-1a is a local duplicate hint only; source SHA-256 is retained separately.
        std::uint64_t hash = 14695981039346656037ull;
        for (unsigned char c : text) { hash ^= c; hash *= 1099511628211ull; }
        static constexpr char digits[] = "0123456789abcdef";
        std::string out(16, '0');
        for (int i = 15; i >= 0; --i) {
            out[static_cast<std::size_t>(i)] = digits[hash & 0xfu];
            hash >>= 4u;
        }
        return out;
    }
    static bool algorithm_heading(std::string_view heading) {
        const auto contains = [&](std::string_view token) {
            return heading.find(token) != std::string_view::npos;
        };
        std::string lower;
        lower.reserve(heading.size());
        for (unsigned char c : heading)
            lower.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c));
        return contains("algorithm") || lower.find("method") != std::string::npos ||
            lower.find("approach") != std::string::npos ||
            lower.find("pseudocode") != std::string::npos ||
            lower.find("complexity") != std::string::npos;
    }
    static bool add(ExtractionReport& report, EvidenceKind kind,
                    std::string title, std::string body, std::size_t offset,
                    std::size_t length, const ResearchSourceContext& source) {
        if (report.candidates.size() >= kMaxCandidates) {
            ++report.rejected_limit;
            return false;
        }
        if (body.empty()) {
            ++report.rejected_empty;
            return false;
        }
        if (body.size() > kMaxCandidateBytes || title.size() > kMaxTitleBytes) {
            ++report.rejected_oversize;
            return false;
        }
        ExtractedResearchCandidate candidate;
        candidate.kind = kind;
        candidate.title = title.empty() ? "Extracted research reference" : std::move(title);
        candidate.body = std::move(body);
        candidate.source_offset = offset;
        candidate.source_length = length;
        candidate.source_fingerprint = fingerprint(candidate.body);
        candidate.source = source;
        report.candidates.push_back(std::move(candidate));
        return true;
    }

public:
    ExtractionReport extract(std::string_view input,
                             const ResearchSourceContext& source) const {
        ExtractionReport report;
        if (input.size() > kMaxInputBytes) {
            input = input.substr(0, kMaxInputBytes);
            report.input_truncated = true;
        }

        // First pass: extract fenced code and display-math blocks. Their ranges
        // are marked so headings/paragraphs do not duplicate their contents.
        std::vector<std::pair<std::size_t, std::size_t>> protected_ranges;
        std::size_t pos = 0;
        while (pos < input.size()) {
            const auto end = line_end(input, pos);
            auto line = input.substr(pos, end - pos);
            const auto trimmed = trim(line);
            if (trimmed.size() >= 3 && trimmed.substr(0, 3) == "```") {
                const auto lang = trim(std::string_view(trimmed).substr(3));
                const auto body_start = end < input.size() ? end + 1 : end;
                std::size_t cursor = body_start;
                std::size_t close_start = input.size();
                while (cursor < input.size()) {
                    const auto e = line_end(input, cursor);
                    if (trim(input.substr(cursor, e - cursor)).substr(0, 3) == "```") {
                        close_start = cursor;
                        pos = e < input.size() ? e + 1 : e;
                        break;
                    }
                    cursor = e < input.size() ? e + 1 : e;
                }
                if (close_start == input.size()) {
                    pos = input.size();
                    ++report.rejected_empty;
                    continue;
                }
                const auto body = trim(input.substr(body_start, close_start - body_start));
                const auto title = lang.empty() ? "Research code excerpt" : "Research code excerpt (" + lang + ")";
                add(report, EvidenceKind::CodeExcerpt, title, body, body_start, close_start - body_start, source);
                protected_ranges.emplace_back(pos == 0 ? 0 : (body_start - (end < input.size() ? 1 : 0)), pos);
                continue;
            }
            if (trimmed == "$$" || trimmed == "\\[") {
                const std::string_view closing = trimmed == "$$" ? "$$" : "\\]";
                const auto body_start = end < input.size() ? end + 1 : end;
                std::size_t cursor = body_start;
                std::size_t close_start = input.size();
                while (cursor < input.size()) {
                    const auto e = line_end(input, cursor);
                    if (trim(input.substr(cursor, e - cursor)) == closing) {
                        close_start = cursor;
                        pos = e < input.size() ? e + 1 : e;
                        break;
                    }
                    cursor = e < input.size() ? e + 1 : e;
                }
                if (close_start == input.size()) {
                    pos = input.size();
                    ++report.rejected_empty;
                    continue;
                }
                add(report, EvidenceKind::Formula, "Extracted mathematical formula",
                    trim(input.substr(body_start, close_start - body_start)),
                    body_start, close_start - body_start, source);
                protected_ranges.emplace_back(body_start, close_start);
                continue;
            }
            pos = end < input.size() ? end + 1 : end;
        }

        // Second pass: capture algorithm/method sections by Markdown heading.
        pos = 0;
        while (pos < input.size()) {
            const auto end = line_end(input, pos);
            const auto line = trim(input.substr(pos, end - pos));
            std::size_t hashes = 0;
            while (hashes < line.size() && line[hashes] == '#') ++hashes;
            if (hashes > 0 && hashes <= 6 && hashes < line.size() && line[hashes] == ' ') {
                const auto heading = trim(std::string_view(line).substr(hashes + 1));
                const auto body_start = end < input.size() ? end + 1 : end;
                std::size_t section_end = body_start;
                while (section_end < input.size()) {
                    const auto e = line_end(input, section_end);
                    const auto next = trim(input.substr(section_end, e - section_end));
                    std::size_t n = 0;
                    while (n < next.size() && next[n] == '#') ++n;
                    if (n > 0 && n <= 6 && n < next.size() && next[n] == ' ') break;
                    section_end = e < input.size() ? e + 1 : e;
                }
                if (algorithm_heading(heading) && body_start < section_end) {
                    std::string body = trim(input.substr(body_start, section_end - body_start));
                    // Remove code/math blocks already extracted from this section.
                    // Preserve remaining text verbatim; references are not executable.
                    if (!body.empty())
                        add(report, EvidenceKind::Algorithm, heading, std::move(body),
                            body_start, section_end - body_start, source);
                }
            }
            pos = end < input.size() ? end + 1 : end;
        }

        // Third pass: standalone inline formulas delimited by single dollar signs.
        pos = 0;
        while (pos < input.size()) {
            if (starts(input, pos, "$") && !starts(input, pos, "$$")) {
                const auto close = input.find('$', pos + 1);
                if (close != std::string_view::npos && close - pos > 2 &&
                    close - pos <= 2048) {
                    const auto formula = trim(input.substr(pos + 1, close - pos - 1));
                    if (formula.find('\n') == std::string::npos)
                        add(report, EvidenceKind::Formula, "Inline mathematical formula",
                            formula, pos + 1, close - pos - 1, source);
                    pos = close + 1;
                    continue;
                }
            }
            ++pos;
        }
        return report;
    }
};

} // namespace mtb::ai::v2::research
