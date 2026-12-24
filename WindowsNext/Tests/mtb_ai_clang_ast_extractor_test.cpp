#include "../Source/Core/mtb_ai_clang_ast_extractor.hpp"
#include <clang/Tooling/Tooling.h>
#include <filesystem>
#include <string>

int main() {
    using namespace mtb::ai::architecture;
    const std::string code = R"cpp(
        namespace sample {
        struct Base { virtual void tick() {} };
        struct Player : Base { void tick() override {} };
        int helper(int x) { return x + 1; }
        int run() { return helper(41); }
        }
    )cpp";

    auto ast = clang::tooling::buildASTFromCodeWithArgs(
        code, {"-std=c++20"}, "fixture.cpp");
    if (!ast) return 1;

    SemanticIndex index("clang-fixture-rev");
    const auto root = std::filesystem::current_path();
    clang_adapter::SemanticAstExtractor extractor(
        ast->getASTContext(), index, "clang-fixture-rev", root);
    if (!extractor.TraverseDecl(ast->getASTContext().getTranslationUnitDecl()))
        return 2;

    const auto report = index.validate();
    if (report.symbols < 5 || report.definitions < 4 || report.edges < 2)
        return 3;

    bool found_player = false, found_helper = false, found_call = false;
    for (const auto& symbol : index.symbols()) {
        if (symbol.qualified_name == "sample::Player") found_player = true;
        if (symbol.qualified_name == "sample::helper") found_helper = true;
    }
    for (const auto& edge : index.edges())
        if (edge.kind == SemanticEdgeKind::Calls) found_call = true;
    if (!found_player || !found_helper || !found_call) return 4;
    if (extractor.rejected_records() != 0) return 5;
    return 0;
}
