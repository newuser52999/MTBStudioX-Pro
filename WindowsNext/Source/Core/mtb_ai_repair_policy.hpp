#pragma once
// MTBStudioX Pro — guarded AI code-repair proposal policy.
// C++17, header-only. This policy validates proposals; it never writes files,
// executes generated code, commits, or merges changes.
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace mtb::ai::repair {

enum class RepairRisk { Low, Medium, High, Critical };
enum class RepairState { Proposed, Rejected, TestsPassed, AwaitingApproval, Approved };

struct RepairProposal {
    std::string proposal_id;
    std::string branch;
    std::vector<std::string> target_paths;
    std::size_t patch_bytes = 0;
    RepairRisk risk = RepairRisk::High;
    bool has_diagnosis = false;
    bool has_rollback_plan = false;
    bool has_regression_tests = false;
    bool tests_passed = false;
    bool independent_review_passed = false;
    bool explicit_human_approval = false;
};

struct RepairGateDecision {
    bool structurally_safe = false;
    bool eligible_for_isolated_validation = false;
    bool eligible_for_production_integration = false;
    RepairState state = RepairState::Rejected;
    std::vector<std::string> reasons;
};

inline bool safe_relative_path(const std::string& path) {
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
    const auto lower = [&]() {
        std::string s = path;
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
        return s;
    }();
    // Keep ownership boundaries explicit; never let generated patches touch
    // GUI shell, root build orchestration, or CI ownership.
    if (lower == "cmakelists.txt" || lower.rfind(".github/workflows/", 0) == 0 ||
        lower.rfind("windowsnext/source/appshell/", 0) == 0 ||
        lower.rfind("windowsnext/source/editor/", 0) == 0)
        return false;
    // This initial repair lane is intentionally limited to source and tests.
    return lower.rfind("windowsnext/source/core/", 0) == 0 ||
           lower.rfind("integrations/", 0) == 0 ||
           lower.rfind("windowsnext/tests/", 0) == 0 ||
           lower.rfind("tests/", 0) == 0;
}

inline bool isolated_repair_branch(const std::string& branch) {
    return branch.rfind("codex/repair-", 0) == 0 ||
           branch.rfind("gemini/repair-", 0) == 0;
}

inline RepairGateDecision evaluate(const RepairProposal& p) {
    RepairGateDecision d;
    auto reject = [&](const std::string& why) { d.reasons.push_back(why); };
    if (p.proposal_id.empty() || p.proposal_id.size() > 128)
        reject("A bounded, non-empty proposal ID is required.");
    if (!isolated_repair_branch(p.branch))
        reject("Repairs must use a dedicated codex/repair-* or gemini/repair-* branch.");
    if (p.target_paths.empty() || p.target_paths.size() > 64)
        reject("A proposal must name between 1 and 64 target paths.");
    for (const auto& path : p.target_paths)
        if (!safe_relative_path(path)) reject("Unsafe or protected target path: " + path);
    if (p.patch_bytes == 0 || p.patch_bytes > 256u * 1024u)
        reject("Patch size must be between 1 byte and 256 KiB per proposal.");
    if (!p.has_diagnosis) reject("A reproducible defect diagnosis is required.");
    if (!p.has_rollback_plan) reject("A rollback plan is required.");
    if (!p.has_regression_tests) reject("Regression tests are required.");
    if (p.risk == RepairRisk::Critical)
        reject("Critical-risk repairs require a separate manually managed process.");
    d.structurally_safe = d.reasons.empty();
    d.eligible_for_isolated_validation = d.structurally_safe;
    if (!d.structurally_safe) {
        d.state = RepairState::Rejected;
        return d;
    }
    if (!p.tests_passed) {
        d.state = RepairState::Proposed;
        d.reasons.push_back("Run the regression suite in the isolated branch before review.");
        return d;
    }
    d.state = RepairState::TestsPassed;
    if (!p.independent_review_passed) {
        d.state = RepairState::AwaitingApproval;
        d.reasons.push_back("Independent review is required before production integration.");
        return d;
    }
    if (!p.explicit_human_approval) {
        d.state = RepairState::AwaitingApproval;
        d.reasons.push_back("Explicit human approval is required; passing tests do not authorize integration.");
        return d;
    }
    d.eligible_for_production_integration = true;
    d.state = RepairState::Approved;
    return d;
}

} // namespace mtb::ai::repair
