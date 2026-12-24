#include "../Source/Core/mtb_ai_dependency_graph.hpp"
#include <algorithm>

int main() {
    using namespace mtb::ai::architecture;
    DependencyGraph graph("rev-abc");
    auto node = [](const char* id, NodeKind kind) {
        DependencyNode n;
        n.id = id;
        n.kind = kind;
        n.path_or_name = id;
        n.source_revision = "rev-abc";
        n.owner = "Core";
        return n;
    };
    const auto a = node("file:app.cpp", NodeKind::SourceFile);
    const auto b = node("file:engine.hpp", NodeKind::HeaderFile);
    const auto c = node("module:physics", NodeKind::Module);
    const auto d = node("test:physics", NodeKind::Test);
    if (!graph.add_node(a) || !graph.add_node(b) ||
        !graph.add_node(c) || !graph.add_node(d)) return 1;
    if (graph.add_node(a)) return 2;
    if (!graph.add_edge({"file:app.cpp", "file:engine.hpp", EdgeKind::Includes})) return 3;
    if (!graph.add_edge({"file:engine.hpp", "module:physics", EdgeKind::Consumes})) return 4;
    if (!graph.add_edge({"test:physics", "module:physics", EdgeKind::Tests})) return 5;
    if (graph.add_edge({"missing", "module:physics", EdgeKind::Includes})) return 6;
    if (graph.add_edge({"file:app.cpp", "file:app.cpp", EdgeKind::Calls})) return 7;
    if (graph.add_edge({"file:app.cpp", "file:engine.hpp", EdgeKind::Includes})) return 8;

    std::vector<std::string> order;
    if (!graph.topological_order(order) || order.size() != 4) return 9;
    const auto affected = graph.affected_by("module:physics");
    if (affected.size() != 3 ||
        !std::binary_search(affected.begin(), affected.end(), "file:app.cpp") ||
        !std::binary_search(affected.begin(), affected.end(), "file:engine.hpp") ||
        !std::binary_search(affected.begin(), affected.end(), "test:physics")) return 10;

    const auto report = graph.validate();
    if (report.status != GraphStatus::CompleteForInput ||
        report.accepted_nodes != 4 || report.accepted_edges != 3) return 11;

    DependencyGraph other_revision("rev-next");
    auto stale = a;
    if (other_revision.add_node(stale)) return 12;

    DependencyGraph cyclic("rev-abc");
    if (!cyclic.add_node(node("a", NodeKind::Module)) ||
        !cyclic.add_node(node("b", NodeKind::Module))) return 13;
    if (!cyclic.add_edge({"a", "b", EdgeKind::Consumes}) ||
        !cyclic.add_edge({"b", "a", EdgeKind::Consumes})) return 14;
    if (cyclic.topological_order(order) || !order.empty()) return 15;
    if (cyclic.validate().status != GraphStatus::CycleDetected) return 16;
    return 0;
}
