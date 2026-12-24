#pragma once
// Optional Clang LibTooling adapter. Build only in a target that explicitly
// links LLVM/Clang tooling libraries. No project-wide CMake changes implied.
#include "mtb_ai_semantic_index.hpp"
#include <clang/AST/ASTContext.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Index/USRGeneration.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/DeclCXX.h>
#include <filesystem>
#include <string>

namespace mtb::ai::architecture::clang_adapter {

class SemanticAstExtractor final
    : public clang::RecursiveASTVisitor<SemanticAstExtractor> {
    clang::ASTContext& context_;
    SemanticIndex& index_;
    std::string revision_;
    std::filesystem::path checkout_root_;
    std::size_t rejected_ = 0;

    std::string usr_for(const clang::Decl* decl) const {
        if (!decl) return {};
        llvm::SmallString<256> usr;
        if (clang::index::generateUSRForDecl(decl, usr)) return {};
        return std::string(usr.str().data(), usr.str().size());
    }

    std::string relative_file(clang::SourceLocation location) const {
        if (location.isInvalid()) return {};
        const auto& sm = context_.getSourceManager();
        const auto spelling = sm.getSpellingLoc(location);
        const auto filename = sm.getFilename(spelling);
        if (filename.empty()) return {};
        std::error_code ec;
        const auto absolute = std::filesystem::weakly_canonical(
            std::filesystem::path(filename.str()), ec);
        if (ec) return {};
        const auto relative = std::filesystem::relative(absolute, checkout_root_, ec);
        if (ec || relative.empty() || relative.is_absolute()) return {};
        for (const auto& part : relative)
            if (part == "..") return {};
        return relative.generic_string();
    }

    std::uint32_t line_for(clang::SourceLocation location) const {
        if (location.isInvalid()) return 0;
        const auto& sm = context_.getSourceManager();
        return sm.getSpellingLineNumber(sm.getSpellingLoc(location));
    }

    bool add_decl(const clang::NamedDecl* decl, SymbolKind kind,
                  const clang::FunctionDecl* function = nullptr) {
        if (!decl || decl->isImplicit()) return true;
        const auto file = relative_file(decl->getLocation());
        const auto line = line_for(decl->getLocation());
        const auto usr = usr_for(decl);
        if (file.empty() || line == 0 || usr.empty()) { ++rejected_; return true; }

        SemanticSymbol symbol;
        symbol.usr = usr;
        symbol.kind = kind;
        symbol.qualified_name = decl->getQualifiedNameAsString();
        symbol.file = file;
        symbol.source_revision = revision_;
        symbol.line = line;
        symbol.is_definition = function ? function->isThisDeclarationADefinition()
                                        : (llvm::isa<clang::TagDecl>(decl)
                                            ? llvm::cast<clang::TagDecl>(decl)->isThisDeclarationADefinition()
                                            : true);
        if (function) {
            symbol.signature = function->getType().getCanonicalType().getAsString();
            symbol.is_virtual = function->isVirtualAsWritten();
            symbol.is_template = function->getTemplatedKind() != clang::FunctionDecl::TK_NonTemplate;
        } else if (const auto* value = llvm::dyn_cast<clang::ValueDecl>(decl)) {
            symbol.signature = value->getType().getCanonicalType().getAsString();
        } else {
            symbol.signature = decl->getDeclKindName();
        }
        const auto status = index_.add_symbol(symbol);
        if (status == SemanticStatus::Invalid || status == SemanticStatus::CapacityReached)
            ++rejected_;
        return true;
    }

    const clang::FunctionDecl* enclosing_function(const clang::Stmt* stmt) const {
        if (!stmt) return nullptr;
        auto parents = context_.getParents(*stmt);
        for (unsigned depth = 0; depth < 64 && !parents.empty(); ++depth) {
            if (const auto* function = parents[0].get<clang::FunctionDecl>())
                return function;
            if (const auto* parent_stmt = parents[0].get<clang::Stmt>())
                parents = context_.getParents(*parent_stmt);
            else if (const auto* parent_decl = parents[0].get<clang::Decl>())
                parents = context_.getParents(*parent_decl);
            else break;
        }
        return nullptr;
    }

public:
    SemanticAstExtractor(clang::ASTContext& context, SemanticIndex& index,
                         std::string revision, std::filesystem::path checkout_root)
        : context_(context), index_(index), revision_(std::move(revision)),
          checkout_root_(std::filesystem::weakly_canonical(std::move(checkout_root))) {}

    std::size_t rejected_records() const noexcept { return rejected_; }

    bool VisitCXXRecordDecl(clang::CXXRecordDecl* decl) {
        if (!decl->isThisDeclarationADefinition())
            return add_decl(decl, decl->isStruct() ? SymbolKind::Struct : SymbolKind::Class);
        if (!add_decl(decl, decl->isStruct() ? SymbolKind::Struct : SymbolKind::Class))
            return false;
        const auto from = usr_for(decl);
        for (const auto& base : decl->bases()) {
            const auto* base_decl = base.getType()->getAsCXXRecordDecl();
            const auto to = usr_for(base_decl);
            const auto file = relative_file(decl->getLocation());
            const auto line = line_for(decl->getLocation());
            if (from.empty() || to.empty() || file.empty() || line == 0) {
                ++rejected_;
                continue;
            }
            SemanticEdge edge{from, to, SemanticEdgeKind::Inherits,
                revision_, file, line};
            const auto status = index_.add_edge(edge);
            if (status == SemanticStatus::Invalid || status == SemanticStatus::CapacityReached)
                ++rejected_;
        }
        return true;
    }

    bool VisitRecordDecl(clang::RecordDecl* decl) {
        if (llvm::isa<clang::CXXRecordDecl>(decl)) return true;
        return add_decl(decl, decl->isStruct() ? SymbolKind::Struct : SymbolKind::Class);
    }

    bool VisitEnumDecl(clang::EnumDecl* decl) {
        return add_decl(decl, SymbolKind::Enum);
    }

    bool VisitFunctionDecl(clang::FunctionDecl* decl) {
        const auto kind = llvm::isa<clang::CXXMethodDecl>(decl)
            ? SymbolKind::Method : SymbolKind::Function;
        return add_decl(decl, kind, decl);
    }

    bool VisitFieldDecl(clang::FieldDecl* decl) {
        return add_decl(decl, SymbolKind::Field);
    }

    bool VisitTypedefNameDecl(clang::TypedefNameDecl* decl) {
        return add_decl(decl, SymbolKind::Alias);
    }

    bool VisitCallExpr(clang::CallExpr* call) {
        const auto* caller = enclosing_function(call);
        const auto* callee = call->getDirectCallee();
        if (!caller || !callee) return true; // Indirect/virtual target unresolved by this pass.
        const auto from = usr_for(caller);
        const auto to = usr_for(callee);
        const auto file = relative_file(call->getExprLoc());
        const auto line = line_for(call->getExprLoc());
        if (from.empty() || to.empty() || file.empty() || line == 0) {
            ++rejected_;
            return true;
        }
        SemanticEdge edge{from, to, SemanticEdgeKind::Calls, revision_, file, line};
        const auto status = index_.add_edge(edge);
        if (status == SemanticStatus::Invalid || status == SemanticStatus::CapacityReached)
            ++rejected_;
        return true;
    }
};

} // namespace mtb::ai::architecture::clang_adapter
