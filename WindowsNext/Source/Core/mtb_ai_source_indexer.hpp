#pragma once
// MTBStudioX Pro — bounded include-index ingestion for repository scanners.
// C++17, header-only. The host supplies file paths and file contents from a
// trusted checkout snapshot; this component does not access the filesystem.
// It indexes quoted includes conservatively and reports unresolved references.
#include "mtb_ai_dependency_graph.hpp"
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace mtb::ai::architecture {

struct SourceFileInput {
    std::string relative_path;
    std::string contents;
    NodeKind kind = NodeKind::HeaderFile;
    std::string owner = "Unassigned";
};

struct SourceIndexOptions {
    std::size_t max_files = 8192;
    std::size_t max_file_bytes = 2u * 1024u * 1024u;
    std::size_t max_total_bytes = 64u * 1024u * 1024u;
    std::size_t max_includes_per_file = 512;
};

struct SourceIndexReport {
    GraphBuildReport graph;
    std::size_t files_seen = 0;
    std::size_t files_indexed = 0;
    std::size_t include_directives = 0;
    std::size_t resolved_includes = 0;
    std::size_t unresolved_includes = 0;
    std::size_t rejected_files = 0;
    std::size_t rejected_directives = 0;
    std::vector<std::string> unresolved;
    std::vector<std::string> warnings;
};

class SourceIndexer {
    struct PendingInclude { std::string from; std::string target; };
    DependencyGraph graph_;
    SourceIndexOptions options_;
    std::vector<PendingInclude> pending_;
    std::vector<std::string> paths_;
    std::size_t total_bytes_ = 0;
    SourceIndexReport report_;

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

    static std::string parent_path(const std::string& path) {
        const auto slash = path.find_last_of('/');
        return slash == std::string::npos ? std::string{} : path.substr(0, slash);
    }

    static std::string join_normalized(const std::string& parent, const std::string& include) {
        if (include.empty() || include.size() > 512 || include.front() == '/' ||
            include.find('\\') != std::string::npos || include.find(':') != std::string::npos)
            return {};
        std::vector<std::string> parts;
        auto append = [&](const std::string& p) {
            std::size_t start = 0;
            while (start <= p.size()) {
                const auto end = p.find('/', start);
                const auto part = p.substr(start, end == std::string::npos
                    ? std::string::npos : end - start);
                if (part.empty() || part == ".") {}
                else if (part == "..") {
                    if (parts.empty()) return false;
                    parts.pop_back();
                } else parts.push_back(part);
                if (end == std::string::npos) break;
                start = end + 1;
            }
            return true;
        };
        if (!append(parent) || !append(include)) return {};
        std::string result;
        for (const auto& part : parts) {
            if (!result.empty()) result += '/';
            result += part;
        }
        return result;
    }

    static bool parse_quoted_include(const std::string& line, std::string& target) {
        std::size_t i = 0;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        if (i >= line.size() || line[i++] != '#') return false;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        constexpr char keyword[] = "include";
        for (std::size_t k = 0; k < 7; ++k) {
            if (i >= line.size() || line[i++] != keyword[k]) return false;
        }
        if (i < line.size() && (line[i] == '_' ||
            (line[i] >= 'a' && line[i] <= 'z') ||
            (line[i] >= 'A' && line[i] <= 'Z'))) return false;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        if (i >= line.size() || line[i++] != '"') return false; // Ignore angle/system includes.
        const auto end = line.find('"', i);
        if (end == std::string::npos || end == i) return false;
        target = line.substr(i, end - i);
        return target.size() <= 512;
    }

public:
    explicit SourceIndexer(std::string revision, SourceIndexOptions options = {})
        : graph_(std::move(revision)), options_(options) {}

    bool add_file(const SourceFileInput& file) {
        ++report_.files_seen;
        if (paths_.size() >= options_.max_files ||
            file.contents.size() > options_.max_file_bytes ||
            file.contents.size() > options_.max_total_bytes -
                std::min(total_bytes_, options_.max_total_bytes) ||
            !safe_path(file.relative_path) || file.owner.empty() || file.owner.size() > 128 ||
            static_cast<unsigned>(file.kind) > static_cast<unsigned>(NodeKind::AssetPipeline)) {
            ++report_.rejected_files;
            return false;
        }
        if (std::find(paths_.begin(), paths_.end(), file.relative_path) != paths_.end()) {
            ++report_.rejected_files;
            return false;
        }
        DependencyNode node;
        node.id = "file:" + file.relative_path;
        node.kind = file.kind;
        node.path_or_name = file.relative_path;
        node.source_revision = graph_.source_revision();
        node.owner = file.owner;
        if (!graph_.add_node(node)) {
            ++report_.rejected_files;
            return false;
        }
        paths_.push_back(file.relative_path);
        total_bytes_ += file.contents.size();
        ++report_.files_indexed;

        std::size_t line_start = 0, includes_in_file = 0;
        while (line_start <= file.contents.size()) {
            const auto line_end = file.contents.find('\n', line_start);
            const auto line = file.contents.substr(line_start,
                line_end == std::string::npos ? std::string::npos : line_end - line_start);
            std::string include;
            if (parse_quoted_include(line, include)) {
                ++report_.include_directives;
                if (++includes_in_file > options_.max_includes_per_file) {
                    ++report_.rejected_directives;
                } else {
                    const auto resolved = join_normalized(parent_path(file.relative_path), include);
                    if (resolved.empty()) ++report_.rejected_directives;
                    else pending_.push_back({"file:" + file.relative_path, "file:" + resolved});
                }
            }
            if (line_end == std::string::npos) break;
            line_start = line_end + 1;
        }
        return true;
    }

    SourceIndexReport finalize() {
        for (const auto& include : pending_) {
            const auto target_path = include.target.substr(5);
            if (std::find(paths_.begin(), paths_.end(), target_path) == paths_.end()) {
                ++report_.unresolved_includes;
                if (report_.unresolved.size() < 1024)
                    report_.unresolved.push_back(include.from + " -> " + include.target);
                continue;
            }
            if (graph_.add_edge({include.from, include.target, EdgeKind::Includes}))
                ++report_.resolved_includes;
            else
                ++report_.rejected_directives;
        }
        report_.graph = graph_.validate();
        if (report_.unresolved_includes)
            report_.warnings.push_back("Some quoted includes were not present in the supplied file snapshot.");
        report_.warnings.push_back("System/angle includes, macro includes, generated files and compiler search paths are not resolved by this indexer.");
        return report_;
    }

    const DependencyGraph& graph() const noexcept { return graph_; }
};

} // namespace mtb::ai::architecture
