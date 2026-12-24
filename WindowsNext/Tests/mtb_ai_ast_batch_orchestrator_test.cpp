#include "../Source/Core/mtb_ai_ast_batch_orchestrator.hpp"

class FakeFrontend final : public mtb::ai::architecture::AstTranslationUnitFrontend {
public:
    std::size_t calls = 0;
    bool fail_release = false;

    bool run(const mtb::ai::architecture::CompileCommandInput& command,
             const std::string&, mtb::ai::architecture::SemanticIndex& index,
             std::string& diagnostic) override {
        ++calls;
        if (fail_release && command.configuration == "Release") {
            diagnostic = "fixture parse failure";
            return false;
        }
        mtb::ai::architecture::SemanticSymbol symbol;
        symbol.usr = "usr:" + command.file + ":" + command.configuration;
        symbol.kind = mtb::ai::architecture::SymbolKind::Function;
        symbol.qualified_name = command.file + "::entry";
        symbol.signature = "void ()";
        symbol.file = command.file;
        symbol.source_revision = command.source_revision;
        symbol.line = 1;
        symbol.is_definition = true;
        const auto status = index.add_symbol(symbol);
        if (status != mtb::ai::architecture::SemanticStatus::Accepted &&
            status != mtb::ai::architecture::SemanticStatus::Duplicate) {
            diagnostic = "semantic index rejected fixture symbol";
            return false;
        }
        return true;
    }
};

static mtb::ai::architecture::CompileCommandInput command(
    const char* file, const char* config) {
    mtb::ai::architecture::CompileCommandInput c;
    c.directory = "build";
    c.file = file;
    c.compiler = "clang++.exe";
    c.arguments = {"clang++.exe", "-std=c++20", file};
    c.source_revision = "rev-batch";
    c.configuration = config;
    return c;
}

int main() {
    using namespace mtb::ai::architecture;
    CompileDatabase db("rev-batch");
    if (!db.add(command("src/game.cpp", "Debug"))) return 1;
    if (!db.add(command("src/game.cpp", "Release"))) return 2;
    if (!db.add(command("src/physics.cpp", "Debug"))) return 3;

    SemanticIndex index("rev-batch");
    FakeFrontend frontend;
    AstBatchOrchestrator orchestrator(db, index, frontend, "C:/checkout");
    const auto report = orchestrator.run();
    if (!report.complete_for_input || report.units_seen != 3 ||
        report.units_run != 3 || report.units_passed != 3 ||
        report.units_failed != 0 || report.units_skipped != 0) return 4;
    if (frontend.calls != 3 || index.symbols().size() != 3 ||
        report.units.size() != 3) return 5;

    SemanticIndex failed_index("rev-batch");
    FakeFrontend failing;
    failing.fail_release = true;
    AstBatchOrchestrator failing_orchestrator(db, failed_index, failing, "C:/checkout");
    const auto failed = failing_orchestrator.run();
    if (failed.complete_for_input || failed.units_failed != 1 ||
        failed.units_passed != 2 || failed.units_run != 3 ||
        failed.units[1].diagnostic != "fixture parse failure") return 6;

    SemanticIndex wrong_revision("rev-old");
    FakeFrontend unused;
    AstBatchOrchestrator mismatch(db, wrong_revision, unused, "C:/checkout");
    const auto rejected = mismatch.run();
    if (rejected.units_run != 0 || rejected.units_skipped != 3 ||
        rejected.complete_for_input) return 7;

    AstBatchOptions stop;
    stop.stop_on_first_failure = true;
    SemanticIndex stopped_index("rev-batch");
    FakeFrontend stop_frontend;
    stop_frontend.fail_release = true;
    AstBatchOrchestrator stopped(db, stopped_index, stop_frontend, "C:/checkout", stop);
    const auto stopped_report = stopped.run();
    if (stopped_report.units_run != 2 || stopped_report.units_failed != 1 ||
        stopped_report.units_skipped != 1 || stop_frontend.calls != 2) return 8;

    AstBatchOptions limited;
    limited.max_units = 1;
    SemanticIndex limited_index("rev-batch");
    FakeFrontend limited_frontend;
    AstBatchOrchestrator limited_run(db, limited_index, limited_frontend, "C:/checkout", limited);
    const auto limited_report = limited_run.run();
    if (limited_report.units_run != 0 || limited_report.units_skipped != 3 ||
        limited_frontend.calls != 0) return 9;
    return 0;
}
