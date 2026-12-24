#include "../Source/Core/mtb_ai_compile_database.hpp"

int main() {
    using namespace mtb::ai::architecture;
    CompileDatabaseOptions options;
    options.max_entries = 4;
    options.max_arguments_per_entry = 8;
    options.max_argument_bytes = 128;
    options.max_total_argument_bytes = 512;
    CompileDatabase db("rev-cdb", options);

    CompileCommandInput entry;
    entry.directory = "build";
    entry.file = "src/game.cpp";
    entry.compiler = "clang++.exe";
    entry.arguments = {"clang++.exe", "-std=c++20", "-Iinclude", "src/game.cpp"};
    entry.output = "build/game.obj";
    entry.source_revision = "rev-cdb";
    entry.configuration = "Win64-Debug";
    std::string reason;
    if (!db.add(entry, &reason) || !reason.empty()) return 1;
    if (db.entries().size() != 1) return 2;
    if (db.add(entry, &reason) || reason.empty()) return 3;

    auto other_config = entry;
    other_config.configuration = "Win64-Release";
    other_config.arguments.push_back("-O2");
    if (!db.add(other_config)) return 4;

    auto bad = entry;
    bad.file = "../outside.cpp";
    bad.arguments.back() = bad.file;
    if (db.add(bad)) return 5;
    bad = entry;
    bad.compiler = "powershell.exe";
    if (db.add(bad)) return 6;
    bad = entry;
    bad.source_revision = "old-revision";
    if (db.add(bad)) return 7;
    bad = entry;
    bad.arguments = {"clang++.exe", "-std=c++20"};
    if (db.add(bad)) return 8;
    bad = entry;
    bad.arguments.back() = std::string(129, 'x');
    if (db.add(bad)) return 9;
    bad = entry;
    bad.output = "../escape.obj";
    if (db.add(bad)) return 10;
    bad = entry;
    bad.arguments[1] = std::string("bad\nargument");
    if (db.add(bad)) return 11;

    const auto report = db.validate();
    if (report.entries_seen != 2 || report.entries_accepted != 2 ||
        report.total_argument_bytes == 0 || report.warnings.empty()) return 12;

    CompileDatabaseOptions tiny;
    tiny.max_entries = 1;
    tiny.max_arguments_per_entry = 4;
    tiny.max_argument_bytes = 64;
    tiny.max_total_argument_bytes = 8;
    CompileDatabase bounded("rev-tiny", tiny);
    auto oversized_total = entry;
    oversized_total.source_revision = "rev-tiny";
    oversized_total.arguments = {"clang++.exe", "src/game.cpp", "-std=c++20"};
    if (bounded.add(oversized_total)) return 13;
    return 0;
}
