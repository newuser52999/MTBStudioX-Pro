#include "../Source/Core/mtb_ai_semantic_index.hpp"
#include <algorithm>

int main() {
    using namespace mtb::ai::architecture;
    SemanticIndex index("rev-sem");
    auto symbol = [](const char* usr, SymbolKind kind, const char* name,
                     const char* signature, const char* file, unsigned line,
                     bool definition) {
        SemanticSymbol s;
        s.usr = usr;
        s.kind = kind;
        s.qualified_name = name;
        s.signature = signature;
        s.file = file;
        s.source_revision = "rev-sem";
        s.line = line;
        s.is_definition = definition;
        return s;
    };

    auto base = symbol("c:@S@Base", SymbolKind::Class, "mtb::Base",
        "class mtb::Base", "include/base.hpp", 10, true);
    auto derived = symbol("c:@S@Derived", SymbolKind::Class, "mtb::Derived",
        "class mtb::Derived : public mtb::Base", "include/derived.hpp", 12, true);
    auto update_decl = symbol("c:@N@mtb@F@update", SymbolKind::Function,
        "mtb::update", "void (int)", "include/update.hpp", 5, false);
    auto update_def = symbol("c:@N@mtb@F@update", SymbolKind::Function,
        "mtb::update", "void (int)", "src/update.cpp", 20, true);
    auto caller = symbol("c:@F@tick", SymbolKind::Method, "Game::tick",
        "void ()", "src/game.cpp", 40, true);

    if (index.add_symbol(base) != SemanticStatus::Accepted) return 1;
    if (index.add_symbol(derived) != SemanticStatus::Accepted) return 2;
    if (index.add_symbol(update_decl) != SemanticStatus::Accepted) return 3;
    if (index.add_symbol(update_def) != SemanticStatus::Duplicate) return 4;
    if (index.add_symbol(caller) != SemanticStatus::Accepted) return 5;
    if (!index.symbols()[2].is_definition ||
        index.symbols()[2].file != "src/update.cpp") return 6;

    SemanticEdge inheritance{"c:@S@Derived", "c:@S@Base",
        SemanticEdgeKind::Inherits, "rev-sem", "include/derived.hpp", 12};
    SemanticEdge call{"c:@F@tick", "c:@N@mtb@F@update",
        SemanticEdgeKind::Calls, "rev-sem", "src/game.cpp", 44};
    SemanticEdge unresolved{"c:@F@tick", "c:@F@missing",
        SemanticEdgeKind::Calls, "rev-sem", "src/game.cpp", 45};
    if (index.add_edge(inheritance) != SemanticStatus::Accepted) return 7;
    if (index.add_edge(call) != SemanticStatus::Accepted) return 8;
    if (index.add_edge(call) != SemanticStatus::Duplicate) return 9;
    if (index.add_edge(unresolved) != SemanticStatus::Accepted) return 10;

    const auto callers = index.callers_of("c:@N@mtb@F@update");
    if (callers.size() != 1 || callers[0] != "c:@F@tick") return 11;
    const auto callees = index.callees_of("c:@F@tick");
    if (callees.size() != 2 ||
        !std::binary_search(callees.begin(), callees.end(), "c:@F@missing")) return 12;

    const auto report = index.validate();
    if (report.symbols != 4 || report.definitions != 4 ||
        report.declarations_only != 0 || report.edges != 3 ||
        report.unresolved_targets != 1 || report.unresolved.size() != 1) return 13;

    auto wrong_revision = caller;
    wrong_revision.usr = "stale";
    wrong_revision.source_revision = "rev-old";
    if (index.add_symbol(wrong_revision) != SemanticStatus::Invalid) return 14;
    auto invalid_edge = call;
    invalid_edge.callsite_line = 0;
    if (index.add_edge(invalid_edge) != SemanticStatus::Invalid) return 15;
    auto inconsistent = caller;
    inconsistent.qualified_name = "Game::different";
    if (index.add_symbol(inconsistent) != SemanticStatus::Invalid) return 16;
    return 0;
}
