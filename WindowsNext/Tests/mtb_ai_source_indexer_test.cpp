#include "../Source/Core/mtb_ai_source_indexer.hpp"
#include <algorithm>

int main() {
    using namespace mtb::ai::architecture;
    SourceIndexOptions options;
    options.max_files = 8;
    options.max_file_bytes = 1024;
    options.max_total_bytes = 4096;
    options.max_includes_per_file = 4;
    SourceIndexer indexer("rev-idx", options);

    SourceFileInput app;
    app.relative_path = "src/app.cpp";
    app.kind = NodeKind::SourceFile;
    app.owner = "Game";
    app.contents = "#include \"../include/engine.hpp\"\n#include <vector>\n";
    if (!indexer.add_file(app)) return 1;

    SourceFileInput engine;
    engine.relative_path = "include/engine.hpp";
    engine.kind = NodeKind::HeaderFile;
    engine.owner = "Shared";
    engine.contents = "#pragma once\n#include \"detail/math.hpp\"\n";
    if (!indexer.add_file(engine)) return 2;

    SourceFileInput math;
    math.relative_path = "include/detail/math.hpp";
    math.kind = NodeKind::HeaderFile;
    math.owner = "MTBX";
    math.contents = "#pragma once\n";
    if (!indexer.add_file(math)) return 3;

    SourceFileInput missing;
    missing.relative_path = "src/missing.cpp";
    missing.kind = NodeKind::SourceFile;
    missing.owner = "Animation";
    missing.contents = "#include \"not_here.hpp\"\n";
    if (!indexer.add_file(missing)) return 4;

    SourceFileInput traversal = app;
    traversal.relative_path = "../escape.cpp";
    if (indexer.add_file(traversal)) return 5;
    if (indexer.add_file(app)) return 6;

    const auto report = indexer.finalize();
    if (report.files_seen != 6 || report.files_indexed != 4 ||
        report.rejected_files != 2) return 7;
    if (report.include_directives != 3 || report.resolved_includes != 2 ||
        report.unresolved_includes != 1) return 8;
    if (report.graph.accepted_nodes != 4 || report.graph.accepted_edges != 2) return 9;
    if (report.unresolved.size() != 1 ||
        report.unresolved[0].find("not_here.hpp") == std::string::npos) return 10;

    const auto affected = indexer.graph().affected_by("file:include/detail/math.hpp");
    if (affected.size() != 2 ||
        !std::binary_search(affected.begin(), affected.end(), "file:include/engine.hpp") ||
        !std::binary_search(affected.begin(), affected.end(), "file:src/app.cpp")) return 11;

    SourceIndexOptions tiny;
    tiny.max_files = 1;
    tiny.max_file_bytes = 2;
    tiny.max_total_bytes = 2;
    tiny.max_includes_per_file = 1;
    SourceIndexer bounded("rev-bound", tiny);
    SourceFileInput large;
    large.relative_path = "a.cpp";
    large.owner = "Core";
    large.contents = "123";
    if (bounded.add_file(large)) return 12;
    return 0;
}
