#pragma once
// MTBStudioX Pro — bounded semantic-index ingestion for Clang AST adapters.
// C++17, header-only. Records must come from a trusted compiler/AST frontend;
// this component does not pretend that regex/token scanning is C++ parsing.
#include "mtb_ai_dependency_graph.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::architecture {

enum class SymbolKind : std::uint8_t { Class, Struct, Enum, Function, Method, Field, Alias };
enum class SemanticEdgeKind : std::uint8_t { Calls, Inherits, UsesType, DeclaresIn };
enum class SemanticStatus : std::uint8_t { Accepted, Invalid, CapacityReached, Duplicate };

struct SemanticSymbol {
    std::string usr;              // Stable Clang USR or equivalent frontend identity.
    SymbolKind kind = SymbolKind::Function;
    std::string qualified_name;
    std::string signature;        // Canonical frontend type/signature spelling.
    std::string file;
    std::string source_revision;
    std::uint32_t line = 0;
    bool is_definition = false;
    bool is_virtual = false;
    bool is_template = false;
};

struct SemanticEdge {
    std::string from_usr;
    std::string to_usr;
    SemanticEdgeKind kind = SemanticEdgeKind::Calls;
    std::string source_revision;
    std::string callsite_file;
    std::uint32_t callsite_line = 0;
};

struct SemanticIndexReport {
    std::size_t symbols = 0;
    std::size_t definitions = 0;
    std::size_t declarations_only = 0;
    std::size_t edges = 0;
    std::size_t unresolved_targets = 0;
    std::size_t rejected_records = 0;
    std::vector<std::string> unresolved;
    std::vector<std::string> warnings;
};

class SemanticIndex {
    static constexpr std::size_t kMaxSymbols = 100000;
    static constexpr std::size_t kMaxEdges = 500000;
    static constexpr std::size_t kMaxString = 2048;
    std::string revision_;
    std::vector<SemanticSymbol> symbols_;
    std::vector<SemanticEdge> edges_;

    std::size_t find_symbol(const std::string& usr) const {
        for (std::size_t i = 0; i < symbols_.size(); ++i)
            if (symbols_[i].usr == usr) return i;
        return symbols_.size();
    }
    static bool valid_symbol(const SemanticSymbol& s) {
        return !s.usr.empty() && s.usr.size() <= kMaxString &&
            !s.qualified_name.empty() && s.qualified_name.size() <= kMaxString &&
            s.signature.size() <= kMaxString && !s.file.empty() && s.file.size() <= 512 &&
            s.line > 0 && static_cast<unsigned>(s.kind) <= static_cast<unsigned>(SymbolKind::Alias);
    }

public:
    explicit SemanticIndex(std::string revision) : revision_(std::move(revision)) {}
    const std::string& source_revision() const noexcept { return revision_; }
    const std::vector<SemanticSymbol>& symbols() const noexcept { return symbols_; }
    const std::vector<SemanticEdge>& edges() const noexcept { return edges_; }

    SemanticStatus add_symbol(const SemanticSymbol& symbol) {
        if (revision_.empty() || revision_.size() > 128 || !valid_symbol(symbol) ||
            symbol.source_revision != revision_) return SemanticStatus::Invalid;
        const auto index = find_symbol(symbol.usr);
        if (index == symbols_.size()) {
            if (symbols_.size() >= kMaxSymbols) return SemanticStatus::CapacityReached;
            symbols_.push_back(symbol);
            return SemanticStatus::Accepted;
        }
        auto& existing = symbols_[index];
        if (existing.kind != symbol.kind || existing.qualified_name != symbol.qualified_name ||
            existing.signature != symbol.signature)
            return SemanticStatus::Invalid;
        // Merge forward declaration and definition for the same compiler USR.
        if (symbol.is_definition && !existing.is_definition) existing = symbol;
        return SemanticStatus::Duplicate;
    }

    SemanticStatus add_edge(const SemanticEdge& edge) {
        if (edge.from_usr.empty() || edge.to_usr.empty() ||
            edge.from_usr.size() > kMaxString || edge.to_usr.size() > kMaxString ||
            edge.source_revision != revision_ || edge.callsite_file.empty() ||
            edge.callsite_file.size() > 512 || edge.callsite_line == 0 ||
            static_cast<unsigned>(edge.kind) > static_cast<unsigned>(SemanticEdgeKind::DeclaresIn))
            return SemanticStatus::Invalid;
        if (find_symbol(edge.from_usr) == symbols_.size())
            return SemanticStatus::Invalid;
        if (edges_.size() >= kMaxEdges) return SemanticStatus::CapacityReached;
        const auto duplicate = std::find_if(edges_.begin(), edges_.end(),
            [&](const SemanticEdge& e) {
                return e.from_usr == edge.from_usr && e.to_usr == edge.to_usr &&
                    e.kind == edge.kind && e.callsite_file == edge.callsite_file &&
                    e.callsite_line == edge.callsite_line;
            });
        if (duplicate != edges_.end()) return SemanticStatus::Duplicate;
        edges_.push_back(edge);
        return SemanticStatus::Accepted;
    }

    std::vector<std::string> callers_of(const std::string& target_usr) const {
        std::vector<std::string> result;
        for (const auto& edge : edges_) {
            if (edge.kind == SemanticEdgeKind::Calls && edge.to_usr == target_usr &&
                std::find(result.begin(), result.end(), edge.from_usr) == result.end())
                result.push_back(edge.from_usr);
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    std::vector<std::string> callees_of(const std::string& source_usr) const {
        std::vector<std::string> result;
        for (const auto& edge : edges_) {
            if (edge.kind == SemanticEdgeKind::Calls && edge.from_usr == source_usr &&
                std::find(result.begin(), result.end(), edge.to_usr) == result.end())
                result.push_back(edge.to_usr);
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    SemanticIndexReport validate() const {
        SemanticIndexReport report;
        report.symbols = symbols_.size();
        for (const auto& symbol : symbols_) {
            if (symbol.is_definition) ++report.definitions;
            else ++report.declarations_only;
        }
        report.edges = edges_.size();
        for (const auto& edge : edges_) {
            if (find_symbol(edge.to_usr) == symbols_.size()) {
                ++report.unresolved_targets;
                if (report.unresolved.size() < 2048)
                    report.unresolved.push_back(edge.from_usr + " -> " + edge.to_usr +
                        " at " + edge.callsite_file + ":" + std::to_string(edge.callsite_line));
            }
        }
        if (report.unresolved_targets)
            report.warnings.push_back("Some semantic edge targets are not indexed in this source snapshot.");
        report.warnings.push_back("Coverage depends on compiler frontend records; macros, generated code, templates and conditional builds may require separate compilation configurations.");
        return report;
    }
};

} // namespace mtb::ai::architecture
