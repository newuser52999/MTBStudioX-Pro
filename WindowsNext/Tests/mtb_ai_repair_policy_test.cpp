#include "../Source/Core/mtb_ai_repair_policy.hpp"

int main() {
    using namespace mtb::ai::repair;
    RepairProposal p;
    p.proposal_id = "repair-001";
    p.branch = "codex/repair-001";
    p.target_paths = {"WindowsNext/Source/Core/local_ai_runtime.hpp",
                      "WindowsNext/Tests/local_ai_runtime_test.cpp"};
    p.patch_bytes = 4096;
    p.risk = RepairRisk::Medium;
    p.has_diagnosis = true;
    p.has_rollback_plan = true;
    p.has_regression_tests = true;

    auto d = evaluate(p);
    if (!d.structurally_safe || !d.eligible_for_isolated_validation ||
        d.eligible_for_production_integration || d.state != RepairState::Proposed) return 1;

    p.tests_passed = true;
    d = evaluate(p);
    if (d.state != RepairState::AwaitingApproval ||
        d.eligible_for_production_integration) return 2;

    p.independent_review_passed = true;
    d = evaluate(p);
    if (d.state != RepairState::AwaitingApproval ||
        d.eligible_for_production_integration) return 3;

    p.explicit_human_approval = true;
    d = evaluate(p);
    if (!d.eligible_for_production_integration || d.state != RepairState::Approved) return 4;

    p.target_paths = {"WindowsNext/Source/AppShell/main.cpp"};
    if (evaluate(p).structurally_safe) return 5;
    p.target_paths = {"CMakeLists.txt"};
    if (evaluate(p).structurally_safe) return 6;
    p.target_paths = {"WindowsNext/Source/Core/../../AppShell/main.cpp"};
    if (evaluate(p).structurally_safe) return 7;
    p.target_paths = {"WindowsNext/Source/Core/local_ai_runtime.hpp"};
    p.branch = "gemini-development";
    if (evaluate(p).structurally_safe) return 8;
    p.branch = "codex/repair-001";
    p.patch_bytes = 256u * 1024u + 1u;
    if (evaluate(p).structurally_safe) return 9;
    p.patch_bytes = 4096;
    p.risk = RepairRisk::Critical;
    if (evaluate(p).structurally_safe) return 10;
    return 0;
}
