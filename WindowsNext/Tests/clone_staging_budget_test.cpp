#include "../Source/Core/clone_staging_budget.hpp"
#include <array>
using namespace mtb::clone;
int main() {
    const auto plan = CloneSourceImporter::plan({{"a.bin", 2, true, false}});
    const std::array<std::byte, 2> bytes{};
    const auto sink = [](std::span<const std::byte>) { return true; };
    StagingBudget ok(plan);
    if (ok.begin("a.bin") != StageError::None ||
        ok.write(bytes, sink) != StageError::None ||
        ok.end() != StageError::None || ok.finish() != StageError::None) return 1;
    StagingBudget oversized(plan);
    if (oversized.begin("a.bin") != StageError::None ||
        oversized.write(bytes, sink) != StageError::None ||
        oversized.write(bytes, sink) != StageError::SizeExceeded) return 2;
    StagingBudget short_entry(plan);
    if (short_entry.begin("a.bin") != StageError::None ||
        short_entry.end() != StageError::SizeMismatch) return 3;
    StagingBudget wrong(plan);
    if (wrong.begin("../a.bin") != StageError::InvalidEntry) return 4;
    StagingBudget failed(plan);
    if (failed.begin("a.bin") != StageError::None ||
        failed.write(bytes, [](auto) { return false; }) != StageError::SinkFailed)
        return 5;
    StagingBudget incomplete(plan);
    if (incomplete.finish() != StageError::Incomplete) return 6;
    return 0;
}
